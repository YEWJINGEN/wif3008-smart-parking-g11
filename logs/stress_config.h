// Shared settings. Do not change without telling the group.
#pragma once

// Priorities (higher = more urgent)
#define PRIO_FULL     4
#define PRIO_SENSOR   3
#define PRIO_LINK     3
#define PRIO_RECV     3
#define PRIO_SEND     2
#define PRIO_REPORT   2
#define PRIO_LOAD     1

// Periods (ms)
#define SENSOR_PERIOD_MS  50
#define REPORT_PERIOD_MS  500
#define LOAD_PERIOD_MS    200

// Deadlines (ms)
#define FULL_DEADLINE_MS    100
#define URGENT_DEADLINE_MS  30
#define SENSOR_DEADLINE_MS  50    // = SENSOR_PERIOD_MS
#define REPORT_DEADLINE_MS  500   // = REPORT_PERIOD_MS
#define LOAD_DEADLINE_MS    200   // = LOAD_PERIOD_MS

// Workload (stress test: change only one value)
#define LOAD_ITERATIONS  400000UL

// Parking
#define NUM_BAYS  4

// Part 3
#define TX_DELAY_MS          10
#define POLICY_FIFO          0
#define POLICY_URGENT_FIRST  1
#define POLICY               POLICY_FIFO

#define TASK_STACK  4096
