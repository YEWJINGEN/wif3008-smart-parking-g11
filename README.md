# WIF3008 Smart Parking Control (Group 11)

The ESP32-C3 runs FreeRTOS in Wokwi. The entrance display must show FULL within
100 ms of the sensor detecting that all four parking bays are occupied.

## Part 2. Repeat the normal and stress tests

### 1. Prepare the two runs

1. Open the [combined Wokwi project](https://wokwi.com/projects/482996120238069761)
   in a fresh browser session for each run. Work in a test copy so the shared
   project stays unchanged.
2. Check the files against [firmware revision `0bc3765`](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/tree/0bc3765af7eb32adc5b92c77cc65baf280c2022d).
   If a module still prints `placeholder` or the project has changed, use the
   sketch, source and header files, `diagram.json` and `libraries.txt` from that
   revision in an ESP32-C3 Arduino project. The LCD uses LiquidCrystal I2C.
3. In `config.h`, set `LOAD_ITERATIONS` as shown below. This is the only change
   between runs. Keep the 200 ms LOAD period, FIFO policy, priorities and deadlines
   fixed. Leave `LOAD_SELFTEST` at 0 in `load.cpp` and `TRACE_SENSOR_EVERY_JOB`
   at 1 in `parking.cpp`.
4. Create a fresh `repeat` folder beside this README. Save each run's actual
   `config.h` under the name below. Keep the original report data in `logs/`.

| Run | LOAD_ITERATIONS | Header to save | Serial Monitor output |
|---|---|---|---|
| Normal | `200000UL` | `repeat/normal_config.h` | `repeat/normal.txt` |
| Stress | `400000UL` | `repeat/stress_config.h` | `repeat/stress.txt` |

### 2. Run the same switch sequence twice

1. Start the normal simulation with all four switches OFF (free). Bay 1 is the
   leftmost switch and bay 4 the rightmost. Click a switch to flip it. The free
   count on the LCD drops by one when a bay turns ON.
2. In the Serial Monitor (115200 baud), check for `free=4/4`, `tick=1000Hz`,
   `deadline_full=100ms`, `policy: FIFO` and `iterations=200000`.
3. Follow the schedule below. Use the first number in each SENSOR line as
   the board time in milliseconds. For example, 4000 means 4 seconds.
   The simulator may run slower than a stopwatch.

   | Board time from startup | Action |
   |---|---|
   | 4, 5 and 6 s | Turn bays 1, 2 and 3 ON in order. Leave them ON. |
   | 8 s | Turn bay 4 ON. Check that the LCD shows FULL and the red LED lights up. |
   | 10 to 28 s | Toggle bay 4 every 2 s. Turn it OFF at 10 s, ON at 12 s and continue alternating until it is ON at 28 s. |
   | 28 to 35 s | Leave all four bays occupied. Keep recording so late jobs can finish. |

4. Once a SENSOR `FIN` line reaches 35,000 ms or later, pause the simulation.
   If the last line is incomplete, resume briefly and pause again. Select all
   the Serial Monitor text from startup to the last line, copy it into a text
   editor and save it as UTF-8 in `repeat/normal.txt`.
5. Start the stress copy from reset with all four switches OFF. Confirm
   `iterations=400000` and the same remaining startup settings. Repeat steps
   3 and 4, saving the new output in `repeat/stress.txt`.

### 3. Analyse the logs

Open PowerShell in the folder containing this README. Use Python 3.8 or later.
The [timing analyser](tools/analyse.py) needs no extra packages. Use the
[version with `--window`](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/blob/c59680ce63d1e5c4448131c8c1b340bd8c872e93/tools/analyse.py)
if you downloaded the older firmware revision.

Run these commands for **new captures**. Each prints a summary and saves a CSV.

```powershell
python tools/analyse.py repeat/normal.txt --config repeat/normal_config.h --window 2000,32000 --csv repeat/normal_jobs.csv
python tools/analyse.py repeat/stress.txt --config repeat/stress_config.h --window 2000,32000 --csv repeat/stress_jobs.csv
```

To **verify the report** without running Wokwi, use the saved logs instead.

```powershell
python tools/analyse.py logs/normal.txt --config logs/normal_config.h --window 2000,32000
python tools/analyse.py logs/stress.txt --config logs/stress_config.h --window 2000,32000
```

### 4. Check the results

The analyser matches each job by task and ID. It includes releases from
2,000 ms up to but excluding 32,000 ms and keeps later finishes.
Start delay is `START − REL`. Response time is `FIN − REL`.
A job that finishes exactly at its deadline is on time.

Check that the output lists the five deadlines from the saved header in ms
(FULL 100, SENSOR 50, REPORT 500, LOAD 200 and URGENT 30). If the analyser
uses built-in defaults, correct the `--config` path and run it again.
In **Summary per task (ms)**, compare `jobs`, `max_resp` and `miss` with the
[report results](logs/WOKWI_RESULTS.md). Check for warnings, missing jobs and
dropped events before interpreting the numbers.

| Report run | Completed jobs | FULL max | FULL misses | LOAD max | LOAD misses |
|---|---:|---:|---:|---:|---:|
| Normal | 827 | 37 ms | 0 of 6 | 145 ms | 0 of 150 |
| Stress | 827 | 37 ms | 0 of 6 | 2,611 ms | 150 of 150 |

Switch timing can vary between runs. The job counts and misses should match
the report, and the FULL and LOAD maxima matched in repeat runs with scripted
switching. Clicking by hand may shift them by a few ms. The REPORT maximum can
read 0 or 38 ms, and AVAIL 37 or 38 ms, depending on whether a display update
coincides with another job. Expect 600 SENSOR, 60 REPORT, 150 LOAD,
6 FULL, 8 AVAIL, 1 URGENT and 2 ROUTINE jobs. Check that LOAD releases run
from 2,000 to 31,800 ms in 200 ms steps. If the log ends before every measured job's
outcome is known, keep the attempt and repeat both runs with a longer capture.
See the [test plan](tools/TEST_PLAN.md) for the full checklist.

## Files

| File | Owner |
|---|---|
| sketch.ino, config.h | Yew Jing En (Leader) |
| load.cpp | Shino |
| parking.cpp, diagram.json | Tan Wei Ru |
| trace.cpp, tools/ | Tan Wei Qi |
| comm.cpp | Cynthia Ong Ka |

Only edit your own files, on your own branch.
