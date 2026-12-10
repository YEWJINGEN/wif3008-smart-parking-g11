// trace.cpp - Tan Wei Qi
// Thread-safe job tracing: t_ms,task,id,event (REL, START, FIN).
// Call trace_init() once after Serial.begin(), before starting tasks.
// Use the same task name and unique job ID for all events of a job.
// For scheduled periodic releases, pass the scheduled time to trace_log_at()
// on the millis() time base, not an unaligned FreeRTOS tick timestamp.
// For event-driven releases, capture the event time at its source.
// Do not call the logger from an ISR. All timestamps are in milliseconds.
// The mutex protects logger calls, not unrelated direct Serial writes.

#include "trace.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>

static SemaphoreHandle_t trace_mutex = NULL;

void trace_init() {
  if (trace_mutex == NULL) {
    // FreeRTOS mutexes support priority inheritance.
    trace_mutex = xSemaphoreCreateMutex();

    if (trace_mutex == NULL) {
      Serial.println("[trace] ERROR: Mutex creation failed; trace disabled");
    }
  }
}

void trace_log_at(const char* task, uint32_t id,
                  const char* event, uint32_t t_ms) {
  // Never attempt to take a mutex from an ISR or use an absent mutex.
  if (xPortInIsrContext() || trace_mutex == NULL) {
    return;
  }

  // Prepare the whole record outside the lock to reduce contention.
  char line[80];

  int n = snprintf(line, sizeof(line), "%lu,%s,%lu,%s\n",
                   (unsigned long)t_ms,
                   task,
                   (unsigned long)id,
                   event);

  if (xSemaphoreTake(trace_mutex, portMAX_DELAY) != pdTRUE) {
    return;
  }

  // Do not emit a truncated CSV record. Flag errors in the raw log.
  if (n < 0 || n >= (int)sizeof(line)) {
    Serial.println("[trace] ERROR: Invalid or oversized trace record");
  } else if (Serial.write((const uint8_t*)line, (size_t)n) != (size_t)n) {
    Serial.println("\n[trace] ERROR: Incomplete Serial write");
  }

  xSemaphoreGive(trace_mutex);
}

void trace_log(const char* task, uint32_t id, const char* event) {
  // Capture event time before waiting for the mutex.
  trace_log_at(task, id, event, (uint32_t)millis());
}
