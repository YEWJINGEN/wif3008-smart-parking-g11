// load.cpp - Shino (Scheduling)
//
// WHAT IT DOES
//   Starts one low-priority periodic task, LOAD (priority PRIO_LOAD), that
//   creates real CPU demand. Every LOAD_PERIOD_MS it releases a job that runs
//   a busy computation of LOAD_ITERATIONS steps. The work is computation, not
//   vTaskDelay(): a delayed task is blocked and gives the CPU away, so it
//   cannot be preempted. While a LOAD job is running, any higher-priority job
//   that becomes ready (sensor scan, FULL handler, ...) preempts it, and the
//   trace shows that job starting while LOAD is still unfinished.
//
//   Releases are aligned to multiples of LOAD_PERIOD_MS on the millis() clock
//   (0, 200, 400, ... ms with the default period), so the release times are
//   known in advance and can be drawn in the scheduling prediction.
//
// TRACE (via trace_log, same format as everyone else)
//   t_ms,LOAD,<id>,REL     scheduled release time (logged with trace_log_at)
//   t_ms,LOAD,<id>,START   job begins computing
//   t_ms,LOAD,<id>,FIN     job finished computing
//   Job IDs start at 1. LOAD has no deadline; it is background work.
//
// HOW TO USE
//   load_start();          // in setup(), after trace_init()
//   Settings come from config.h: PRIO_LOAD, LOAD_PERIOD_MS, LOAD_ITERATIONS.
//   For the stress test change only LOAD_ITERATIONS (computation per job).
//
// SELF-TEST (test the load task alone)
//   Set LOAD_SELFTEST to 1 below. A small high-priority PROBE task (priority
//   PRIO_FULL) is then released PROBE_OFFSET_MS after each LOAD release and
//   does a short computation. Run it and check that PROBE START/FIN appear
//   between LOAD START and LOAD FIN of the same period, for example with:
//     python tools/analyse.py logs/load_selftest.txt --overlaps
//   Set LOAD_SELFTEST back to 0 before handing the file over.
//
// OVERRUN
//   If a job finishes after its next release time, the next job starts at
//   once (its release time stays the scheduled one, so its start delay shows
//   the overrun). No release is skipped, so job IDs stay continuous. The task
//   still blocks for one tick before each such job so the idle task is never
//   starved (avoids the task watchdog).

#include <Arduino.h>
#include "config.h"
#include "trace.h"
#include "load.h"

#ifndef LOAD_SELFTEST
#define LOAD_SELFTEST 0              // 1 = also start the PROBE test task
#endif

#define PROBE_OFFSET_MS   2          // PROBE release, ms after each LOAD release
#define PROBE_ITERATIONS  (LOAD_ITERATIONS / 50UL)

// Result of the computation is stored here so the compiler cannot remove it.
static volatile uint32_t load_sink;

// Busy computation: xorshift32 steps. Each step depends on the previous one,
// so the loop cannot be skipped or folded away.
static uint32_t do_work(uint32_t iterations) {
  uint32_t x = 2463534242UL;
  for (uint32_t i = 0; i < iterations; i++) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
  }
  return x;
}

// Block (not busy-wait) until millis() reaches target_ms.
// If target_ms has already passed, still block for one tick.
static void wait_until_ms(uint32_t target_ms) {
  int32_t remaining = (int32_t)(target_ms - millis());
  if (remaining <= 0) {
    vTaskDelay(1);
    return;
  }
  while (remaining > 0) {
    TickType_t ticks = pdMS_TO_TICKS((uint32_t)remaining);
    vTaskDelay(ticks > 0 ? ticks : 1);
    remaining = (int32_t)(target_ms - millis());
  }
}

// First release time: the next multiple of period on the millis() clock.
static uint32_t first_release(uint32_t period_ms) {
  uint32_t now = millis();
  return (now / period_ms + 1) * period_ms;
}

static void load_task(void* arg) {
  (void)arg;
  const uint32_t first = first_release(LOAD_PERIOD_MS);

  for (uint32_t id = 1;; id++) {
    const uint32_t release = first + (id - 1) * LOAD_PERIOD_MS;
    wait_until_ms(release);

    trace_log_at("LOAD", id, "REL", release);
    trace_log("LOAD", id, "START");
    load_sink = do_work(LOAD_ITERATIONS);
    trace_log("LOAD", id, "FIN");
  }
}

#if LOAD_SELFTEST
// High-priority test task: released PROBE_OFFSET_MS into every LOAD period,
// so it becomes ready while a LOAD job is computing and should preempt it.
static void probe_task(void* arg) {
  (void)arg;
  const uint32_t first = first_release(LOAD_PERIOD_MS) + PROBE_OFFSET_MS;

  for (uint32_t id = 1;; id++) {
    const uint32_t release = first + (id - 1) * LOAD_PERIOD_MS;
    wait_until_ms(release);

    trace_log_at("PROBE", id, "REL", release);
    trace_log("PROBE", id, "START");
    load_sink = do_work(PROBE_ITERATIONS);
    trace_log("PROBE", id, "FIN");
  }
}
#endif

void load_start() {
  Serial.printf("[load] period=%u ms iterations=%lu priority=%u\n",
                (unsigned)LOAD_PERIOD_MS, (unsigned long)LOAD_ITERATIONS,
                (unsigned)PRIO_LOAD);

  if (xTaskCreate(load_task, "load", TASK_STACK, NULL, PRIO_LOAD, NULL) != pdPASS) {
    Serial.println("[load] ERROR: could not create load task");
  }

#if LOAD_SELFTEST
  Serial.printf("[load] SELFTEST on: PROBE priority=%u offset=%u ms\n",
                (unsigned)PRIO_FULL, (unsigned)PROBE_OFFSET_MS);
  if (xTaskCreate(probe_task, "probe", TASK_STACK, NULL, PRIO_FULL, NULL) != pdPASS) {
    Serial.println("[load] ERROR: could not create probe task");
  }
#endif
}
