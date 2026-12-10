// Placeholder. Tan Wei Qi: add a mutex so lines from different tasks don't mix.
#include "trace.h"

void trace_init() {
}

void trace_log(const char* task, uint32_t id, const char* event) {
  Serial.printf("%lu,%s,%lu,%s\n", (unsigned long)millis(), task, (unsigned long)id, event);
}
