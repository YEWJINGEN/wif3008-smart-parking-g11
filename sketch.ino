// WIF3008 Smart Parking Control - Group 11 (ESP32-C3, FreeRTOS)
#include <Arduino.h>
#include "config.h"
#include "trace.h"
#include "parking.h"
#include "load.h"
#include "comm.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("t_ms,task,id,event");

  trace_init();     // Member 4
  parking_start();  // Member 3
  load_start();     // Member 2
  comm_start();     // Member 5
}

void loop() {
  vTaskDelay(portMAX_DELAY);  // all work runs in FreeRTOS tasks
}
