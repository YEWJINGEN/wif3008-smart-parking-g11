/*
 * parking.cpp — Smart parking: bay sensing, FULL handler, occupancy reporter.
 * Owner: Tan Wei Ru
 *
 * HOW TO USE
 *   setup(): Serial.begin(115200); trace_init(); parking_start();
 *   display_show("text") writes the LCD top row (thread-safe, used by comm.cpp).
 *   Libraries (Wokwi libraries.txt): LiquidCrystal I2C
 *
 * TASKS (priorities/periods from config.h)
 *   SensorScan  periodic, SENSOR_PERIOD_MS, PRIO_SENSOR
 *               Reads the bay switches. When the free count changes it releases a
 *               display job: "FULL" job when free == 0, "AVAIL" job otherwise, and
 *               sends it to FullHandler through a FreeRTOS queue.
 *   FullHandler event-driven (blocks on the queue), PRIO_FULL (highest)
 *               Writes FULL / FREE n/N to the LCD bottom row and sets the LEDs.
 *               Deadline for FULL jobs: FULL_DEADLINE_MS after REL.
 *   Reporter    periodic, REPORT_PERIOD_MS, PRIO_REPORT
 *               Prints the free bay count as a '#' comment line.
 *
 * TRACE: every job logs REL / START / FIN via trace_log(task, id, event).
 *   Task labels: SENSOR, FULL, AVAIL, REPORT.
 *   FULL/AVAIL REL is logged by SensorScan at the moment it detects the change
 *   (event generation time), immediately before xQueueSend().
 *   Periodic REL is the scheduled release (t0 + k*period) via trace_log_at().
 *   Requires trace_init() to be called before parking_start().
 */
#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "config.h"
#include "trace.h"
#include "parking.h"

// ---- All timing/priority settings come from config.h (no local fallbacks,
// so a renamed setting fails the build instead of silently using a default).
#ifndef TRACE_SENSOR_EVERY_JOB
#define TRACE_SENSOR_EVERY_JOB 1   // 0 = log only SENSOR jobs that detect a change
#endif

// ---- Pins (ESP32-C3 DevKitM-1). GPIO 8/9 = I2C, 20/21 = UART0 (Serial).
static const uint8_t BAY_PINS[] = {0, 1, 3, 4};
static const uint8_t PIN_LED_RED   = 5;
static const uint8_t PIN_LED_GREEN = 6;
static const uint8_t PIN_SDA = 8;
static const uint8_t PIN_SCL = 9;
#define BAY_OCCUPIED_LEVEL HIGH     // switch at rest = GND (free); slid over = pulled up (car present)

static_assert(NUM_BAYS <= sizeof(BAY_PINS), "Add pins to BAY_PINS for more bays");

// ---- Message from SensorScan to FullHandler
enum : uint8_t { EVT_FULL = 0, EVT_AVAIL = 1 };
typedef struct {
  uint32_t id;      // job ID, matches the REL line in the trace
  uint8_t  type;    // EVT_FULL or EVT_AVAIL
  uint8_t  freeBays;
} ParkEvent;

static LiquidCrystal_I2C lcd(0x27, 16, 2);
static SemaphoreHandle_t lcdMutex;   // mutex (priority inheritance) guarding I2C/LCD
static QueueHandle_t     evtQueue;   // SensorScan -> FullHandler

static volatile uint8_t g_freeBays = NUM_BAYS;   // written by SensorScan only
static volatile uint32_t g_dropped = 0;

// ---- helpers -------------------------------------------------------------

// Log the scheduled release of a periodic job on the millis() clock.
// The tick wake-up and millis() can be out of phase by <1 ms, so the computed
// release may land 1 ms after the actual wake; clamp so REL never exceeds START
// (analyse.py rejects START < REL as INVALID).
static inline void traceRel(const char* task, uint32_t id, uint32_t relMs) {
  const uint32_t now = millis();
  if ((int32_t)(relMs - now) > 0) relMs = now;
  trace_log_at(task, id, "REL", relMs);
}

static uint8_t readFreeBays() {
  uint8_t freeCount = 0;
  for (uint8_t i = 0; i < NUM_BAYS; i++) {
    if (digitalRead(BAY_PINS[i]) != BAY_OCCUPIED_LEVEL) freeCount++;
  }
  return freeCount;
}

// Write one full 16-char row. Uses setCursor + print (no lcd.clear(), which
// calls delay() and would block the task). Caller must hold lcdMutex.
static void lcdWriteRow(uint8_t row, const char* text) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16.16s", text);
  lcd.setCursor(0, row);
  lcd.print(buf);
}

static void showStatus(uint8_t freeBays) {
  char line[17];
  if (freeBays == 0) snprintf(line, sizeof(line), "      FULL");
  else               snprintf(line, sizeof(line), "FREE %u/%u", freeBays, NUM_BAYS);

  xSemaphoreTake(lcdMutex, portMAX_DELAY);
  lcdWriteRow(1, line);
  xSemaphoreGive(lcdMutex);

  digitalWrite(PIN_LED_RED,   freeBays == 0 ? HIGH : LOW);
  digitalWrite(PIN_LED_GREEN, freeBays == 0 ? LOW  : HIGH);
}

// ---- public --------------------------------------------------------------

void display_show(const char* text) {
  xSemaphoreTake(lcdMutex, portMAX_DELAY);
  lcdWriteRow(0, text);
  xSemaphoreGive(lcdMutex);
}

// ---- tasks ---------------------------------------------------------------

static void sensorTask(void*) {
  uint8_t prevFree = g_freeBays;
  uint32_t jobId = 0, fullId = 0, availId = 0;
  TickType_t lastWake = xTaskGetTickCount();
  const uint32_t t0 = millis();               // release k = t0 + k * period (board clock)

  for (uint32_t k = 0;; k++) {
    const uint32_t id = ++jobId;
    if (TRACE_SENSOR_EVERY_JOB) {
      traceRel("SENSOR", id, t0 + k * SENSOR_PERIOD_MS);
      trace_log("SENSOR", id, "START");
    }

    const uint8_t freeNow = readFreeBays();
    if (freeNow != prevFree) {
      if (!TRACE_SENSOR_EVERY_JOB) {          // still log this job if it found an event
        traceRel("SENSOR", id, t0 + k * SENSOR_PERIOD_MS);
        trace_log("SENSOR", id, "START");
      }
      ParkEvent ev;
      ev.freeBays = freeNow;
      if (freeNow == 0) { ev.type = EVT_FULL;  ev.id = ++fullId;  trace_log("FULL",  ev.id, "REL"); }
      else              { ev.type = EVT_AVAIL; ev.id = ++availId; trace_log("AVAIL", ev.id, "REL"); }
      g_freeBays = freeNow;
      prevFree = freeNow;
      // FullHandler has higher priority: it preempts SensorScan inside this call.
      if (xQueueSend(evtQueue, &ev, 0) != pdPASS) g_dropped++;
      if (!TRACE_SENSOR_EVERY_JOB) trace_log("SENSOR", id, "FIN");
    }

    if (TRACE_SENSOR_EVERY_JOB) trace_log("SENSOR", id, "FIN");
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
  }
}

static void fullHandlerTask(void*) {
  ParkEvent ev;
  for (;;) {
    xQueueReceive(evtQueue, &ev, portMAX_DELAY);   // blocked until an event arrives
    const char* label = (ev.type == EVT_FULL) ? "FULL" : "AVAIL";
    trace_log(label, ev.id, "START");
    showStatus(ev.freeBays);
    trace_log(label, ev.id, "FIN");
  }
}

static void reporterTask(void*) {
  uint32_t jobId = 0;
  TickType_t lastWake = xTaskGetTickCount();
  const uint32_t t0 = millis();

  for (uint32_t k = 0;; k++) {
    const uint32_t id = ++jobId;
    traceRel("REPORT", id, t0 + k * REPORT_PERIOD_MS);
    trace_log("REPORT", id, "START");
    // One printf call = one atomic UART write, so it won't split a trace line.
    Serial.printf("# REPORT id=%lu free=%u/%u dropped=%lu\n",
                  (unsigned long)id, g_freeBays, NUM_BAYS, (unsigned long)g_dropped);
    trace_log("REPORT", id, "FIN");
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(REPORT_PERIOD_MS));
  }
}

// ---- start ---------------------------------------------------------------

void parking_start() {
  for (uint8_t i = 0; i < NUM_BAYS; i++) pinMode(BAY_PINS[i], INPUT_PULLUP);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  lcd.init();
  lcd.backlight();

  lcdMutex = xSemaphoreCreateMutex();
  evtQueue = xQueueCreate(4, sizeof(ParkEvent));

  g_freeBays = readFreeBays();
  display_show("SMART PARKING");
  showStatus(g_freeBays);

  Serial.printf("# PARKING bays=%u sensor=%ums report=%ums deadline_full=%ums tick=%luHz\n",
                NUM_BAYS, SENSOR_PERIOD_MS, REPORT_PERIOD_MS, FULL_DEADLINE_MS,
                (unsigned long)configTICK_RATE_HZ);

  xTaskCreate(fullHandlerTask, "FullHandler", TASK_STACK, nullptr, PRIO_FULL,   nullptr);
  xTaskCreate(sensorTask,      "SensorScan",  TASK_STACK, nullptr, PRIO_SENSOR, nullptr);
  xTaskCreate(reporterTask,    "Reporter",    TASK_STACK, nullptr, PRIO_REPORT, nullptr);
}
