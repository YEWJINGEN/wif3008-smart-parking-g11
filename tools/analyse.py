#!/usr/bin/env python3
"""analyse.py - Tan Wei Qi

WHAT IT DOES
  Reads a Serial Monitor log made by trace_log() (lines "t_ms,task,id,event"),
  matches the REL, START and FIN lines of each job by (task, id), and works out:
    start delay   = START - REL
    response time = FIN   - REL
    deadline      = MET if FIN <= REL + D, MISS if FIN is later or the job is
                    still unfinished at REL + D, UNKNOWN if the observation ends first.
  Invalid or duplicate job records are flagged and excluded from timing statistics.
  Boot messages, display messages and the CSV header are skipped.
  Use --end-ms only for a confirmed observation end with all output captured.
  Lines do not need to be in time order.

HOW TO USE  (Python 3.8+, no extra packages)
  python tools/analyse.py logs/normal.txt
  python tools/analyse.py logs/stress.txt --deadline SENSOR=50 --csv logs/stress_jobs.csv
  python tools/analyse.py logs/fifo_combined.txt --order URGENT,ROUTINE      # Part 3 delivery order
  python tools/analyse.py logs/normal.txt --overlaps                # possible scheduling overlap
  python tools/analyse.py logs/normal.txt --window 2000,32000       # fixed measurement window

  Deadlines (ms) are read from config.h: every "#define <TASK>_DEADLINE_MS <n>"
  becomes a deadline for task name <TASK> (FULL_DEADLINE_MS -> FULL, etc.).
  The script looks for config.h in the folder above tools/; use --config to
  point elsewhere. Add or override any with --deadline TASK=MS. Tasks without
  a deadline still get start delay and response time, but no MET/MISS.
"""

import argparse
import csv
import os
import re
import sys
from collections import OrderedDict

# Used only if config.h cannot be found. Same values as config.h.
DEFAULT_DEADLINES = {"FULL": 100, "URGENT": 30}
DEFAULT_CONFIG = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, "config.h")
DEADLINE_DEFINE_RE = re.compile(r"^\s*#define\s+([A-Za-z0-9_]+)_DEADLINE_MS\s+(\d+)")


def read_config_deadlines(path):
    """Return {task: ms} from '#define TASK_DEADLINE_MS n' lines, or None if no file."""
    if not os.path.isfile(path):
        return None
    found = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = DEADLINE_DEFINE_RE.match(line)
            if m:
                found[m.group(1)] = int(m.group(2))
    return found

EVENTS = ("REL", "START", "FIN")
LINE_RE = re.compile(r"^\s*(\d+)\s*,\s*([A-Za-z0-9_\-]+)\s*,\s*(\d+)\s*,\s*(REL|START|FIN)\s*$")


def parse_log(lines):
    """Return (jobs, info).

    jobs: OrderedDict (task, id) -> {"REL": t, "START": t, "FIN": t} (missing events absent)
    info: counts and warnings found while reading.
    """
    jobs = OrderedDict()
    info = {"trace_lines": 0, "skipped": 0, "last_t": None, "warnings": [], "trace_errors": 0}
    for lineno, raw in enumerate(lines, start=1):
        m = LINE_RE.match(raw)
        if not m:
            if raw.strip():
                info["skipped"] += 1
                if raw.lstrip().startswith("[trace] ERROR") or re.match(r"^\s*\d+\s*,", raw):
                    info["trace_errors"] += 1
                    info["warnings"].append("line %d: possible damaged trace: %s" % (lineno, raw.strip()))
            continue
        t, task, job_id, event = int(m.group(1)), m.group(2), int(m.group(3)), m.group(4)
        info["trace_lines"] += 1
        if info["last_t"] is None or t > info["last_t"]:
            info["last_t"] = t
        job = jobs.setdefault((task, job_id), {})
        if event in job:
            info["warnings"].append(
                "line %d: %s %s:%d logged again (kept first time %d, ignored %d)"
                % (lineno, event, task, job_id, job[event], t))
            job["duplicate"] = True
            continue
        job[event] = t
    return jobs, info


def analyse(jobs, deadlines, log_end, confirmed_end=False):
    """Turn raw events into one result row per job, plus warnings."""
    rows, warnings = [], []
    for (task, job_id), ev in jobs.items():
        rel, start, fin = ev.get("REL"), ev.get("START"), ev.get("FIN")
        d = deadlines.get(task)
        row = {
            "task": task, "id": job_id, "rel": rel, "start": start, "fin": fin,
            "start_delay": None, "response": None, "deadline_ms": d,
            "abs_deadline": None, "result": "-",
        }
        if rel is not None and d is not None:
            row["abs_deadline"] = rel + d

        # Reject inconsistent records before calculating any statistics.
        reason = None
        if rel is None:
            row["result"] = "NO_REL"
            reason = "has no REL line"
        elif ev.get("duplicate"):
            reason = "has duplicate events (job ID may have been reused)"
        elif start is not None and start < rel:
            reason = "START is before REL"
        elif fin is not None and fin < rel:
            reason = "FIN is before REL"
        elif fin is not None and start is None:
            reason = "has FIN but no START"
        elif fin is not None and fin < start:
            reason = "FIN is before START"
        if reason is not None:
            if row["result"] != "NO_REL":
                row["result"] = "INVALID"
            warnings.append("%s:%d %s; excluded from timing statistics" % (task, job_id, reason))
            rows.append(row)
            continue

        if start is not None:
            row["start_delay"] = start - rel
        if fin is not None:
            row["response"] = fin - rel

        if d is not None:
            due = rel + d
            if fin is not None:
                row["result"] = "MET" if fin <= due else "MISS"
            elif log_end is not None and (log_end > due or (confirmed_end and log_end == due)):
                row["result"] = "MISS"
            else:
                # At the last recorded millisecond another FIN could still occur.
                # Equality is conclusive only with a confirmed observation end.
                row["result"] = "UNKNOWN"
        rows.append(row)
    return rows, warnings


def summarise(rows):
    """Per task: jobs observed, completed, max/mean response, misses, unknown."""
    out = OrderedDict()
    for r in rows:
        s = out.setdefault(r["task"], {"jobs": 0, "completed": 0, "responses": [],
                                       "delays": [], "met": 0, "miss": 0, "unknown": 0,
                                       "deadline_ms": r["deadline_ms"], "invalid": 0})
        if r["rel"] is not None:
            s["jobs"] += 1
        if r["result"] in ("INVALID", "NO_REL"):
            s["invalid"] += 1
            continue
        if r["response"] is not None:
            s["completed"] += 1
            s["responses"].append(r["response"])
        if r["start_delay"] is not None:
            s["delays"].append(r["start_delay"])
        if r["result"] == "MET":
            s["met"] += 1
        elif r["result"] == "MISS":
            s["miss"] += 1
        elif r["result"] == "UNKNOWN":
            s["unknown"] += 1
    return out


def find_overlaps(rows):
    """Jobs that START while another job has started but not finished.

    Overlap alone cannot distinguish preemption from blocking.
    """
    valid = [r for r in rows if r["result"] not in ("INVALID", "NO_REL") and r["start"] is not None]
    timed = [r for r in valid if r["fin"] is not None]
    found = []
    for outer in timed:
        for inner in valid:
            if inner is outer:
                continue
            if outer["start"] < inner["start"] < outer["fin"]:
                found.append((inner, outer))
    found.sort(key=lambda p: p[0]["start"])
    return found


def fmt(v):
    return "-" if v is None else str(v)


def print_report(rows, summary, info, log_end, warnings, order_tasks, show_overlaps, out,
                 deadlines=None, deadline_source=""):
    w = out.write
    w("Trace lines: %d   other lines skipped: %d   log ends at: %s ms\n"
      % (info["trace_lines"], info["skipped"], fmt(log_end)))
    if deadlines is not None:
        w("Deadlines (ms): %s   [%s]\n"
          % (", ".join("%s=%d" % kv for kv in sorted(deadlines.items())) or "none",
             deadline_source))
    w("\n")

    w("Per job (ms)\n")
    hdr = ("task", "id", "REL", "START", "FIN", "delay", "resp", "D", "result")
    widths = (10, 5, 8, 8, 8, 6, 6, 5, 7)
    w("  ".join(h.ljust(n) for h, n in zip(hdr, widths)).rstrip() + "\n")
    for r in sorted(rows, key=lambda r: (r["rel"] is None, r["rel"] or 0, r["task"], r["id"])):
        vals = (r["task"], r["id"], r["rel"], r["start"], r["fin"], r["start_delay"],
                r["response"], r["deadline_ms"], r["result"])
        w("  ".join(fmt(v).ljust(n) for v, n in zip(vals, widths)).rstrip() + "\n")

    w("\nSummary per task (ms)\n")
    w("jobs = observed releases; done = valid completions; invalid = rejected records/jobs\n")
    hdr = ("task", "jobs", "done", "max_delay", "max_resp", "mean_resp", "D", "met", "miss", "unknown", "invalid")
    widths = (10, 5, 5, 9, 8, 9, 5, 4, 4, 7, 7)
    w("  ".join(h.ljust(n) for h, n in zip(hdr, widths)).rstrip() + "\n")
    for task, s in summary.items():
        resp = s["responses"]
        has_d = s["deadline_ms"] is not None
        vals = (task, s["jobs"], s["completed"],
                max(s["delays"]) if s["delays"] else None,
                max(resp) if resp else None,
                round(sum(resp) / len(resp), 1) if resp else None,
                s["deadline_ms"],
                s["met"] if has_d else None,
                s["miss"] if has_d else None,
                s["unknown"] if has_d else None, s["invalid"])
        w("  ".join(fmt(v).ljust(n) for v, n in zip(vals, widths)).rstrip() + "\n")

    if order_tasks:
        done = [r for r in rows if r["response"] is not None and r["task"] in order_tasks]
        done.sort(key=lambda r: (r["fin"], r["rel"] if r["rel"] is not None else 0))
        w("\nCompletion order (FIN time) for %s\n" % ",".join(order_tasks))
        for i, r in enumerate(done, start=1):
            w("  %d. %s:%d  REL %s  FIN %d  resp %s  %s\n"
              % (i, r["task"], r["id"], fmt(r["rel"]), r["fin"], fmt(r["response"]), r["result"]))

    if show_overlaps:
        pairs = find_overlaps(rows)
        w("\nOverlap is not proof of preemption; check task blocking and priorities.\n")
        w("\nJobs that started while another job was unfinished (%d)\n" % len(pairs))
        for inner, outer in pairs:
            w("  %s:%d started at %d while %s:%d was unfinished (%d-%d)\n"
              % (inner["task"], inner["id"], inner["start"],
                 outer["task"], outer["id"], outer["start"], outer["fin"]))

    all_warnings = info["warnings"] + warnings
    if all_warnings:
        w("\nWarnings (%d)\n" % len(all_warnings))
        for msg in all_warnings:
            w("  " + msg + "\n")


def write_csv(rows, path):
    cols = ["task", "id", "rel", "start", "fin", "start_delay", "response",
            "deadline_ms", "abs_deadline", "result"]
    with open(path, "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=cols)
        wr.writeheader()
        for r in rows:
            wr.writerow({c: ("" if r[c] is None else r[c]) for c in cols})


def parse_deadline(text):
    task, sep, ms = text.partition("=")
    if not sep or not re.fullmatch(r"[A-Za-z0-9_-]+", task.strip()) or not ms.strip().isdigit():
        raise argparse.ArgumentTypeError("use TASK=MS, for example FULL=100")
    return task.strip(), int(ms)


def main(argv=None):
    p = argparse.ArgumentParser(description="Match REL/START/FIN trace lines and check deadlines.")
    p.add_argument("log", help="Serial Monitor log file (use - for stdin)")
    p.add_argument("--deadline", action="append", type=parse_deadline, default=[],
                   metavar="TASK=MS", help="relative deadline for a task; repeat for more tasks")
    p.add_argument("--end-ms", type=int, default=None,
                   help="confirmed end of observation (ms), after capturing all trace output")
    p.add_argument("--order", default="", metavar="TASK,TASK",
                   help="list completion order for these tasks (Part 3 delivery order)")
    p.add_argument("--overlaps", action="store_true",
                   help="list jobs that started while another job was unfinished")
    p.add_argument("--window", metavar="FROM,TO",
                   help="measure only jobs released at FROM <= REL < TO (ms); "
                        "the log must run at least the longest deadline past TO")
    p.add_argument("--csv", metavar="FILE", help="also write the per-job table to a CSV file")
    p.add_argument("--config", default=DEFAULT_CONFIG, metavar="FILE",
                   help="config.h to read *_DEADLINE_MS from (default: ../config.h)")
    args = p.parse_args(argv)

    from_config = read_config_deadlines(args.config)
    if from_config is None:
        deadlines = dict(DEFAULT_DEADLINES)
        source = "config.h not found, built-in defaults"
    else:
        deadlines = from_config
        source = "from " + os.path.normpath(args.config)
    if args.deadline:
        deadlines.update(dict(args.deadline))
        source += " + --deadline"

    if args.log == "-":
        lines = sys.stdin.read().splitlines()
    else:
        with open(args.log, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()

    jobs, info = parse_log(lines)
    if not jobs:
        print("No trace lines found. Expected lines like 120,FULL,3,REL", file=sys.stderr)
        return 1
    log_end = info["last_t"]
    if args.end_ms is not None:
        if args.end_ms < log_end:
            p.error("--end-ms cannot be earlier than the latest trace timestamp")
        log_end = args.end_ms

    window = None
    if args.window:
        m = re.fullmatch(r"\s*(\d+)\s*,\s*(\d+)\s*", args.window)
        if not m or int(m.group(1)) >= int(m.group(2)):
            p.error("--window must be FROM,TO in ms with FROM < TO, for example 2000,32000")
        window = (int(m.group(1)), int(m.group(2)))
        # Keep jobs released inside the window; jobs with no REL stay so they are flagged.
        jobs = OrderedDict((k, ev) for k, ev in jobs.items()
                           if ev.get("REL") is None or window[0] <= ev["REL"] < window[1])
        if not jobs:
            print("No jobs released inside --window %d,%d" % window, file=sys.stderr)
            return 1

    rows, warnings = analyse(jobs, deadlines, log_end, args.end_ms is not None)
    if window is not None:
        longest = max((r["deadline_ms"] for r in rows if r["deadline_ms"] is not None), default=0)
        print("Window: jobs released %d <= REL < %d ms" % window)
        if log_end < window[1] + longest:
            warnings.append("log ends at %d ms, before window end + longest deadline (%d ms); "
                            "run longer so every measured job has a known outcome"
                            % (log_end, window[1] + longest))
    summary = summarise(rows)
    order_tasks = [t.strip() for t in args.order.split(",") if t.strip()]
    print_report(rows, summary, info, log_end, warnings, order_tasks, args.overlaps, sys.stdout,
                 deadlines, source)
    if args.csv:
        write_csv(rows, args.csv)
        print("\nPer-job table written to " + args.csv)
    # Do not treat damaged traces as successful test evidence.
    if info["trace_errors"] or any(r["result"] in ("INVALID", "NO_REL") for r in rows):
        print("Trace integrity check failed; do not use these results as final evidence.", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
