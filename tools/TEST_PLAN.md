# Smart Parking Control · Week 10 test plan

**Tan Wei Qi · 19 December 2026 · Part 2.3–2.5**

Can the entrance display show FULL within 100 ms of detection when the
background task has twice as much work? Compare one normal run with one
stress run on the combined Wokwi project.

## Week 10 checklist

- [x] Record the normal configuration and identify the combined firmware.
- [x] Change only `LOAD_ITERATIONS` for stress.
- [x] Keep all five deadlines, priorities, periods and simulator settings fixed.
- [x] Fix the duration, measurement window and bay inputs for both runs.
- [x] Specify how to check the raw traces and compare the results.

**Firmware baseline** [`0bc3765af7eb32adc5b92c77cc65baf280c2022d`](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/tree/0bc3765af7eb32adc5b92c77cc65baf280c2022d)
Use this revision for both Wokwi runs. For analysis, use the version of
`tools/analyse.py` supplied with this plan, which supports `--window`.

The group report defines the 100 ms requirement in §1.1 and predicts the
schedule in §1.4. The experiment tests that prediction. Week 11 measurements
and team review are still separate from this planning checklist.

## 1. Normal and stress settings

| Setting | Normal | Stress |
|---|---:|---:|
| **LOAD_ITERATIONS in config.h** | **200000UL** | **400000UL** |
| LOAD period | 200 ms | 200 ms |
| Simulation duration from boot | 35 s | 35 s |
| Warm-up | 0–2 s | 0–2 s |
| Measured releases | 2 s ≤ REL < 32 s | 2 s ≤ REL < 32 s |
| Time to capture late completions | 32–35 s | 32–35 s |
| FULL transitions | 6 | 6 |

Use [Wokwi](https://wokwi.com/projects/482996120238069761) with the combined
ESP32-C3 DevKitM-1 project, single-core FreeRTOS, 1000 Hz tick, board
`millis()` clock and 115200 baud Serial Monitor. Use four bays, FIFO,
10 ms transmission delay, `LOAD_SELFTEST=0` and `TRACE_SENSOR_EVERY_JOB=1`.
Keep the circuit, libraries, firmware and input order identical except for
the iteration count. Use two test copies so the shared normal setting stays intact.

### Task settings in both tests

| Task or message | Priority | Release | Relative deadline |
|---|---|---|---:|
| FULL | 4 | Sensor detects zero free bays | 100 ms |
| AVAIL | 4 | Free count changes to a positive value | — |
| SENSOR | 3 | Every 50 ms | 50 ms |
| REPORT | 2 | Every 500 ms | 500 ms |
| LOAD | 1 | Every 200 ms | 200 ms |
| URGENT | Sender 2, link 3, receiver 3 | One startup burst | 30 ms |
| ROUTINE | Sender 2, link 3, receiver 3 | Two messages in the same burst | — |

Read the five explicit `*_DEADLINE_MS` values from the combined
[config.h](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/blob/0bc3765af7eb32adc5b92c77cc65baf280c2022d/config.h).
A dash means no deadline. The existing FIFO combined log places the burst
at 2805–2809 ms after boot. Include messages according to their actual REL.

### Prediction before testing

The group's LOAD self-test suggests roughly 105 ms per normal job. If
computation scales linearly, doubling the iterations would take about
210 ms per job, more than its 200 ms period. LOAD may accumulate start
delay and miss deadlines. FULL has the highest priority and should still
meet 100 ms. Compare its measured maximum with the report's 37.5 ms example.
These are predictions. Report any misses, including unexpected ones.

## 2. Procedure for both runs

1. Prepare the combined firmware from the selected revision, including
   parking, load, communication, tracing, circuit and libraries. Verify
   the Wokwi files against the revision. A placeholder module invalidates
   the setup. Save each run's actual header as `logs/normal_config.h` or
   `logs/stress_config.h`. Compare the headers before running.
2. Start each run from reset with all four switches free. Capture the entire
   Serial Monitor output. Verify `free=4/4`, `tick=1000Hz`, `deadline_full=100ms`,
   the correct LOAD iterations, period 200 ms, priority 1 and FIFO policy.
3. Follow the table using **board time** from the latest SENSOR timestamps.
   ON means occupied. Record actual release times to account for manual timing.

| Board time from boot | Action | Expected trace |
|---|---|---|
| 0 s | Start with all bays free | Startup lines |
| 4, 5, 6 s | Turn bays 1, 2, 3 ON in order | AVAIL 1–3 |
| 8, 10 s | Bay 4 ON, then OFF | FULL 1, AVAIL 4 |
| 12, 14 s | Bay 4 ON, then OFF | FULL 2, AVAIL 5 |
| 16, 18 s | Bay 4 ON, then OFF | FULL 3, AVAIL 6 |
| 20, 22 s | Bay 4 ON, then OFF | FULL 4, AVAIL 7 |
| 24, 26 s | Bay 4 ON, then OFF | FULL 5, AVAIL 8 |
| 28 s | Bay 4 ON and leave it occupied | FULL 6 |
| 32 s | Close the release window and leave switches alone | Capture late finishes |
| 35 s | Stop at the first SENSOR timestamp at or after 35000 ms | Preserve all output |

Save the unedited logs as `logs/normal.txt` and `logs/stress.txt`. Record the
actual last timestamp. The 30-second window uses release times, so keep FIN
events after 32000 ms for jobs released inside the window.

## 3. Measurement and checks

Use the local `tools/analyse.py` with `--window`. The analyser at the
firmware baseline lacks this option. Run from the project root in PowerShell.

```powershell
python tools/analyse.py logs/normal.txt --config logs/normal_config.h --window 2000,32000 --csv logs/normal_jobs.csv --overlaps > logs/normal_report.txt
python tools/analyse.py logs/stress.txt --config logs/stress_config.h --window 2000,32000 --csv logs/stress_jobs.csv --overlaps > logs/stress_report.txt
```

Match REL, START and FIN by task and ID. Start delay is START − REL.
Response is FIN − REL. For FULL, REL is when the sensor detects the last
occupied bay and FIN follows the display update. The wait for the next
sensor scan precedes REL. Exactly 100 ms meets the FULL deadline.

- Check each command's `$LASTEXITCODE` immediately. A nonzero value requires
  investigation. Verify the report used the saved header with all five
  deadlines. Reject a fallback configuration or damaged trace.
- Check the 35000 ms capture, ID continuity, boot errors, trace warnings and
  `dropped` count. Expect 600 SENSOR, 60 REPORT, 150 LOAD, 6 FULL and 8 AVAIL
  releases in the window. Check URGENT and ROUTINE against the startup burst.
- LOAD prints its scheduled REL only when it eventually starts. Verify the
  150 distinct LOAD releases from 2000 through 31800 ms in 200 ms steps.
  A 35-second capture alone cannot guarantee this. Record missing jobs,
  dropped events and incomplete observations explicitly. If the capture
  is too short, retain the attempt, revise the duration for **both** runs
  and repeat the pair before drawing a complete comparison.
- Report valid late finishes as misses. An unfinished job with a known
  elapsed deadline also counts as a miss if the trace is intact. Keep UNKNOWN
  separate. Compute maxima from valid completions only. Never discard a run
  merely because it contains a deadline miss.
- Compare FULL response and misses first, then LOAD start delay and misses.
  Check SENSOR and REPORT for changes. Overlap alone cannot prove preemption.

## 4. Week 11 record

| Evidence | Normal | Stress |
|---|---|---|
| Date, tester and firmware revision | | |
| Wokwi test copy | | |
| Iterations | 200000 | 400000 |
| First and last timestamps (ms) | | |
| Raw log | logs/normal.txt | logs/stress.txt |
| FULL count and dropped events | | |
| Trace warnings and deviations | | |

Copy this table once per run for §2.5. Leave unmeasured values blank.

| Task | Deadline (ms) | Jobs observed | Completed | Max response (ms) | Misses | Unknown |
|---|---:|---:|---:|---:|---:|---:|
| FULL | 100 | | | | | |
| SENSOR | 50 | | | | | |
| REPORT | 500 | | | | | |
| LOAD | 200 | | | | | |
| AVAIL | — | | | | — | — |
| URGENT | 30 | | | | | |
| ROUTINE | — | | | | — | — |
