// comm.cpp - Cynthia Ong Ka (Part 3: communication policy comparison)
// Path: sender -> queue(s) -> link (TX_DELAY_MS per message) -> receiver.
// Use: call trace_init(), then comm_start(). Set POLICY in config.h.
// Log labels: ROUTINE 1 (R1), ROUTINE 2 (R2), URGENT 1 (U1).
// REL = message created, START = receiver got it, FIN = action done.
// The receiver does not use the LCD, to keep URGENT within its deadline.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "config.h"
#include "trace.h"
#include "comm.h"

// Wait before the workload so that start-up output has finished.
#define COMM_START_DELAY_MS 1250

enum MsgType { MSG_ROUTINE, MSG_URGENT };

struct Message {
  uint32_t id;
  MsgType type;
  uint32_t created_ms;
};

static QueueHandle_t normalQueue;  // FIFO: all messages. Urgent-first: routine only.
static QueueHandle_t urgentQueue;  // Used only by urgent-first.
static QueueHandle_t rxQueue;      // Link to receiver.
static SemaphoreHandle_t pending;  // Counts messages waiting for the link.

static const char* label(MsgType type) {
  return type == MSG_URGENT ? "URGENT" : "ROUTINE";
}

static void sendMessage(uint32_t id, MsgType type) {
  Message m = { id, type, (uint32_t)millis() };
  trace_log_at(label(type), id, "REL", m.created_ms);

  QueueHandle_t q = normalQueue;
  if (POLICY == POLICY_URGENT_FIRST && type == MSG_URGENT) {
    q = urgentQueue;
  }
  xQueueSend(q, &m, portMAX_DELAY);
  xSemaphoreGive(pending);
}

static void senderTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(COMM_START_DELAY_MS));
  TickType_t wake = xTaskGetTickCount();

  sendMessage(1, MSG_ROUTINE);               // R1 at 0 ms
  vTaskDelayUntil(&wake, pdMS_TO_TICKS(2));
  sendMessage(2, MSG_ROUTINE);               // R2 at 2 ms
  vTaskDelayUntil(&wake, pdMS_TO_TICKS(2));
  sendMessage(1, MSG_URGENT);                // U1 at 4 ms

  vTaskDelete(NULL);
}

static void linkTask(void*) {
  Message m;
  for (;;) {
    xSemaphoreTake(pending, portMAX_DELAY);

    // Choose only when the link is free; a transmission is never interrupted.
    // urgentQueue is always empty under FIFO.
    if (xQueueReceive(urgentQueue, &m, 0) != pdTRUE) {
      xQueueReceive(normalQueue, &m, 0);
    }

    vTaskDelay(pdMS_TO_TICKS(TX_DELAY_MS));  // simulated transmission
    xQueueSend(rxQueue, &m, portMAX_DELAY);
  }
}

static void receiverTask(void*) {
  Message m;
  static volatile uint32_t urgentHandled = 0;
  static volatile uint32_t routineHandled = 0;

  for (;;) {
    xQueueReceive(rxQueue, &m, portMAX_DELAY);
    trace_log(label(m.type), m.id, "START");

    // Simulated action: record that the command was handled.
    if (m.type == MSG_URGENT) {
      urgentHandled++;
    } else {
      routineHandled++;
    }

    trace_log(label(m.type), m.id, "FIN");
  }
}

void comm_start() {
  normalQueue = xQueueCreate(8, sizeof(Message));
  urgentQueue = xQueueCreate(8, sizeof(Message));
  rxQueue     = xQueueCreate(8, sizeof(Message));
  pending     = xSemaphoreCreateCounting(16, 0);

  if (!normalQueue || !urgentQueue || !rxQueue || !pending) {
    Serial.println("[comm] ERROR: queue or semaphore creation failed");
    return;
  }

  Serial.println(POLICY == POLICY_URGENT_FIRST ? "[comm] policy: URGENT_FIRST"
                                               : "[comm] policy: FIFO");

  // Receiver and link first, so they are waiting before anything is sent.
  xTaskCreate(receiverTask, "recv", TASK_STACK, NULL, PRIO_RECV, NULL);
  xTaskCreate(linkTask,     "link", TASK_STACK, NULL, PRIO_LINK, NULL);
  xTaskCreate(senderTask,   "send", TASK_STACK, NULL, PRIO_SEND, NULL);
}