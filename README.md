# WIF3008 Smart Parking Control (Group 11)

An ESP32-C3 runs FreeRTOS in Wokwi. The entrance display must show FULL within
100 ms of the sensor detecting that all four parking bays are occupied.

- **Runnable project:** [Wokwi link](https://wokwi.com/projects/482996120238069761)
- **Submitted version:** tag [`v1.0-submission`](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/tree/v1.0-submission).
  The report logs were captured with
  [firmware revision `0bc3765`](https://github.com/YEWJINGEN/wif3008-smart-parking-g11/tree/0bc3765af7eb32adc5b92c77cc65baf280c2022d).
  The code has not changed since.

## Source files

| File | Purpose |
|---|---|
| `sketch.ino` | Starts all tasks |
| `config.h` | Priorities, periods, deadlines, `LOAD_ITERATIONS` and `POLICY` |
| `parking.cpp` | SensorScan, FullHandler and Reporter tasks; LCD and LEDs |
| `load.cpp` | Background CPU load task |
| `comm.cpp` | Part 3 Sender, Link and Receiver tasks |
| `trace.cpp` | `REL`/`START`/`FIN` trace output |
| `diagram.json`, `libraries.txt` | Wokwi circuit and LiquidCrystal I2C library |
| `tools/analyse.py` | Matches trace lines and checks deadlines (Python 3.8+, no extra packages) |

## Raw logs and test inputs

| Report section | Files in `logs/` | Settings |
|---|---|---|
| 1.2 Task set (Load execution time) | `load_selftest.txt` | 200,000 iterations, `LOAD_SELFTEST` 1 |
| 2.2 Schedule verification | `preemption.txt` | 200,000 iterations, FIFO |
| 2.4 Normal test | `normal.txt`, `normal_config.h`, `normal_switches.json` | 200,000 iterations, FIFO |
| 2.4 Stress test | `stress.txt`, `stress_config.h`, `stress_switches.json` | 400,000 iterations, FIFO |
| 2.4 FULL without Load | `parking_alone.txt` | Parking tasks only |
| 3.3 Policy comparison | `fifo_combined.txt`, `urgent_first_combined.txt` | 200,000 iterations, FIFO / urgent-first |

The `*_switches.json` files are the switch times used as test inputs.

## How to reproduce the results

Run every command from the folder containing this README. Save new Serial
Monitor output (115200 baud) in a `repeat/` folder. To check the report without
running Wokwi, use the same commands on the files in `logs/`.

### Part 2: normal and stress tests

1. In `config.h`, set `LOAD_ITERATIONS` to `200000UL` (normal) or `400000UL`
   (stress). This is the only change between the two runs. Save the header as
   `repeat/normal_config.h` or `repeat/stress_config.h`.
2. Start with all four switches OFF. Use the board time in the SENSOR lines
   (in ms) to follow this schedule:

   | Board time | Action |
   |---|---|
   | 4, 5, 6 s | Turn bays 1, 2 and 3 ON and leave them ON |
   | 8 s | Turn bay 4 ON. The LCD shows FULL. |
   | 10 to 28 s | Toggle bay 4 every 2 s, ending ON at 28 s |
   | 28 to 35 s | Leave all bays ON |

3. Stop after a SENSOR `FIN` line reaches 35,000 ms. Save the output as
   `repeat/normal.txt` or `repeat/stress.txt`.
4. Analyse jobs released from 2 s to 32 s:

```powershell
python tools/analyse.py repeat/normal.txt --config repeat/normal_config.h --window 2000,32000
python tools/analyse.py repeat/stress.txt --config repeat/stress_config.h --window 2000,32000
```

Expected results (from the report):

| Run | Completed jobs | FULL max | FULL misses | LOAD max | LOAD misses |
|---|---:|---:|---:|---:|---:|
| Normal | 827 | 37 ms | 0 of 6 | 145 ms | 0 of 150 |
| Stress | 827 | 37 ms | 0 of 6 | 2,611 ms | 150 of 150 |

Clicking switches by hand may shift the maximum response times by a few ms.

### Part 2.2: preemption trace

1. Use the normal settings (`200000UL`, `POLICY_FIFO`) and start with all
   switches OFF.
2. After about 3 s, turn bays 1 to 4 ON one at a time, 1 to 2 s apart. Record
   for about 5 s after FULL appears and save as `repeat/preemption.txt`.
3. Run the analyser and look for the `FULL:1 started at` line:

```powershell
python tools/analyse.py repeat/preemption.txt --overlaps
```

The report's run prints
`FULL:1 started at 9840 while LOAD:42 was unfinished (9800-9944)`, with FULL
taking 37 ms. If the line is missing, the last bay was detected between two
LOAD jobs. Restart and try again.

### Part 3: FIFO vs urgent-first

The sender creates ROUTINE 1, ROUTINE 2 and URGENT 1 at 0, 2 and 4 ms, about
2.8 s after startup. No switch clicks are needed.

1. In `config.h`, set `POLICY` to `POLICY_FIFO` or `POLICY_URGENT_FIRST`.
   Check that the startup line shows `[comm] policy: FIFO` or
   `[comm] policy: URGENT_FIRST`.
2. Record at least 5 s and save as `repeat/fifo.txt` or
   `repeat/urgent_first.txt`.
3. Show the order in which the messages arrived:

```powershell
python tools/analyse.py repeat/fifo.txt --order URGENT,ROUTINE
python tools/analyse.py repeat/urgent_first.txt --order URGENT,ROUTINE
```

Expected results (response time = `FIN − REL`):

| Policy | Order | ROUTINE 1 | ROUTINE 2 | URGENT 1 (deadline 30 ms) |
|---|---|---:|---:|---:|
| FIFO | R1, R2, U1 | 10 ms | 18 ms | 26 ms, met |
| Urgent-first | R1, U1, R2 | 10 ms | 28 ms | 16 ms, met |
