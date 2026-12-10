// trace.h - Tan Wei Qi
// Shared job tracing interface. Call trace_init() before starting tasks.
#pragma once
#include <Arduino.h>

// Initialise the mutex once, after Serial.begin().
void trace_init();

// Record an event using the current board clock (millis()).
void trace_log(const char* task, uint32_t id, const char* event);

// Record an event using a supplied timestamp on the same millis() time base.
// Use for scheduled periodic releases or previously captured event times.
// Both logging functions must be called from task context, not an ISR.
void trace_log_at(const char* task, uint32_t id, const char* event, uint32_t t_ms);
