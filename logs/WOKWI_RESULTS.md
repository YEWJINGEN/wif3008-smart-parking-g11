# Smart Parking Control · Wokwi timing results

**19 December 2026 · Group 11 · Tan Wei Qi**

The LCD update met the 100 ms FULL deadline in all 12 observations. Each
update took 37 ms from detection to completion, leaving 63 ms of margin.
Doubling the workload caused all 150 measured LOAD jobs to miss their
200 ms deadlines. No other task with a defined deadline missed one.

## Test settings

The two runs used separate Edge browser sessions without signing in to the
[group Wokwi project](https://wokwi.com/projects/482996120238069761).
The 12 Wokwi source, circuit and library files matched the prepared
[GitHub revision](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/tree/0bc3765af7eb32adc5b92c77cc65baf280c2022d)
after normalising line endings and trimming surrounding whitespace. Only
`LOAD_ITERATIONS` changed for stress. Both sessions used the ESP32-C3,
1000 Hz tick, FIFO policy, four initially free bays and the same five deadlines.

Browser automation operated the four on-screen switches according to the
[test plan](../tools/TEST_PLAN.md). The clicks followed SENSOR timestamps.
The sensor detected changes 40–90 ms after the target switch times. The files
[normal switches](normal_switches.json) and [stress switches](stress_switches.json)
record each target, the sensor timestamp before the click and the resulting release.

## Measurement

Both captures ended after the SENSOR timestamp of 35,040 ms. The last recorded
timestamps were 35,041 ms and 35,054 ms respectively. The analyser matched
events by task and job ID and included releases from 2,000 ms up to but
excluding 32,000 ms. It retained later completions of those jobs.

Start delay is START minus REL. Response is FIN minus REL. A response equal
to the deadline counts as met. For FULL, REL is detection of zero free bays
and FIN follows the LCD and LED update. Time waiting for the sensor to detect
a switch change precedes REL. A dash indicates no assigned deadline.

Each run had 827 valid measured jobs, all completed, with zero unknown
outcomes and zero reported dropped events. The final stress LOAD job in
the window finished at 34,411 ms. Twelve stress LOAD jobs finished at or
after 32,000 ms, so keeping the additional capture time mattered.

## Normal · 200,000 iterations

| Task | Deadline (ms) | Jobs observed | Max start delay (ms) | Max response (ms) | Misses |
|---|---:|---:|---:|---:|---:|
| FULL | 100 | 6 | 0 | 37 | 0 |
| SENSOR | 50 | 600 | 0 | 38 | 0 |
| REPORT | 500 | 60 | 37 | 38 | 0 |
| LOAD | 200 | 150 | 0 | 145 | 0 |
| AVAIL | — | 8 | 0 | 38 | — |
| URGENT | 30 | 1 | 26 | 26 | 0 |
| ROUTINE | — | 2 | 18 | 18 | — |

[Raw log](normal.txt) · [Configuration](normal_config.h) · [Jobs](normal_jobs.csv) · [Analysis](normal_report.txt) · [LCD screenshot](normal_full.png)

## Stress · 400,000 iterations

| Task | Deadline (ms) | Jobs observed | Max start delay (ms) | Max response (ms) | Misses |
|---|---:|---:|---:|---:|---:|
| FULL | 100 | 6 | 0 | 37 | 0 |
| SENSOR | 50 | 600 | 1 | 38 | 0 |
| REPORT | 500 | 60 | 37 | 38 | 0 |
| LOAD | 200 | 150 | 2401 | 2611 | 150 |
| AVAIL | — | 8 | 0 | 38 | — |
| URGENT | 30 | 1 | 26 | 26 | 0 |
| ROUTINE | — | 2 | 18 | 18 | — |

[Raw log](stress.txt) · [Configuration](stress_config.h) · [Jobs](stress_jobs.csv) · [Analysis](stress_report.txt) · [LCD screenshot](stress_full.png)

## Interpretation

Under stress, even the shortest LOAD interval from START to FIN took 210 ms,
longer than the 200 ms release period. The next release arrived before the
previous job finished, so LOAD fell further behind schedule. For LOAD job
152, REL was 31,800 ms, START was 34,201 ms and FIN was 34,411 ms.
The 2,611 ms response includes 2,401 ms of waiting and 210 ms from START to FIN.

FULL started in the same recorded millisecond as detection in both runs.
For example, stress LOAD job 30 was unfinished from 7,857 to 8,107 ms.
FULL job 1 started at 8,040 ms and finished at 8,077 ms. The timing is
consistent with priority 4 FULL preempting priority 1 LOAD. Overlap alone
cannot establish why a task stopped running. These two runs support the
prediction in Section 1.4 for the tested inputs. They do not establish a
worst-case bound for every schedule.
