"""Validate opt-in BS_LOAD v1 records; never count a truncated load as complete."""
import argparse
import json
import re
from pathlib import Path

RECORD = re.compile(
    r"BS_LOAD v=1 event=(begin|phase|end) cycle=(\d+) phase=(\d+) "
    r"duration_us=(\d+) elapsed_us=(\d+)\s*$"
)


def parse_lines(lines):
    completed, problems = [], []
    records_seen = 0
    active = None
    for line_number, line in enumerate(lines, 1):
        marker = line.find("BS_LOAD ")
        if marker < 0:
            continue
        records_seen += 1
        match = RECORD.fullmatch(line[marker:])
        if not match:
            problems.append(f"line {line_number}: invalid or unsupported BS_LOAD record")
            if active is not None:
                active["invalid"] = True
            continue
        kind = match[1]
        cycle, phase, duration, elapsed = map(int, match.groups()[1:])
        if kind == "begin":
            if active is not None:
                problems.append(f"line {line_number}: cycle {active['cycle']} missing end")
            active = {"cycle": cycle, "phases": [], "invalid": False}
            if phase != 0 or duration != 0 or elapsed != 0:
                active["invalid"] = True
                problems.append(f"line {line_number}: nonzero begin fields")
            continue
        if active is None or cycle != active["cycle"]:
            problems.append(f"line {line_number}: {kind} without matching begin")
            if active is not None:
                active["invalid"] = True
            continue
        phases = active["phases"]
        previous = phases[-1]["elapsed_us"] if phases else 0
        valid = phase == len(phases)
        if kind == "phase":
            valid = valid and elapsed == previous + duration
            phases.append({"phase": phase, "duration_us": duration, "elapsed_us": elapsed})
        else:
            valid = valid and bool(phases) and elapsed == previous and duration == elapsed
        if not valid:
            active["invalid"] = True
            problems.append(f"line {line_number}: inconsistent {kind} sequence or timing")
        if kind == "end":
            if not active["invalid"]:
                completed.append({"cycle": cycle, "duration_us": duration, "phases": phases})
            active = None
    if active is not None:
        problems.append(f"cycle {active['cycle']}: incomplete at end of file")
    if records_seen == 0:
        problems.append("no BS_LOAD records: enable -bs_load_profile and capture a load cycle")
    return {"schema": "black-signal-load-report-v1", "records_seen": records_seen,
            "completed_cycles": completed, "problems": problems}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--output", type=Path, help="Write JSON to this file (otherwise stdout)")
    args = parser.parse_args()
    if args.output and (args.output.resolve() == args.log.resolve() or
                        (args.output.exists() and args.log.exists() and args.output.samefile(args.log))):
        parser.error("--output must not refer to the input log; original log was not changed")
    with args.log.open(encoding="utf-8-sig", errors="replace") as stream:
        result = parse_lines(stream)
    result["source"] = str(args.log.resolve())
    output = json.dumps(result, indent=2, ensure_ascii=False) + "\n"
    if args.output:
        args.output.write_text(output, encoding="utf-8")
    else:
        print(output, end="")
    return 1 if result["problems"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
