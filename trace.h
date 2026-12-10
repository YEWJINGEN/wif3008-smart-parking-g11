// Tan Wei Qi. Prints one log line: t_ms,task,id,event
// Events: REL (released), START, FIN (finished)
#pragma once
#include <Arduino.h>

void trace_init();
void trace_log(const char* task, uint32_t id, const char* event);
