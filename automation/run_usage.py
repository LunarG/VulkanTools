#!/usr/bin/env python3
# Copyright (c) 2026 Valve Corporation
# Copyright (c) 2026 LunarG, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Time and token usage of a manual test plan run by Claude Code.

Mark the start and end of each case while running the plan:

    python run_usage.py --marks marks.csv mark A1 start
    python run_usage.py --marks marks.csv mark A1 end

Then report the duration and the tokens of each case, read from the Claude Code
session transcript:

    python run_usage.py --marks marks.csv report

The transcript is the most recently modified session file in the Claude Code
projects folder, which is the running session. Pass --transcript to use another.
Transcripts of subagents, in the folder named after the session, are included.
"""

import argparse
import csv
import datetime
import json
import os
import sys
from pathlib import Path

TOKEN_KEYS = ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens")


def utc_now() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def parse_time(text: str) -> datetime.datetime:
    return datetime.datetime.fromisoformat(text.replace("Z", "+00:00"))


def projects_dir() -> Path:
    config_dir = os.environ.get("CLAUDE_CONFIG_DIR")
    return (Path(config_dir) if config_dir else Path.home() / ".claude") / "projects"


def find_transcript() -> Path:
    transcripts = list(projects_dir().glob("*/*.jsonl"))
    if not transcripts:
        sys.exit(f"No session transcript in {projects_dir()}: pass --transcript")
    return max(transcripts, key=lambda path: path.stat().st_mtime)


def session_files(transcript: Path) -> list:
    # Subagent transcripts are stored in the folder named after the session
    return [transcript] + sorted(transcript.with_suffix("").rglob("*.jsonl"))


def read_requests(files: list) -> list:
    """One entry per API request: a response is written as several lines with the same usage."""
    requests = {}
    for path in files:
        with open(path, encoding="utf-8") as file:
            for line in file:
                try:
                    entry = json.loads(line)
                except json.JSONDecodeError:
                    continue  # The running session may be writing its last line
                message = entry.get("message")
                if entry.get("type") != "assistant" or not isinstance(message, dict) or "usage" not in message:
                    continue
                key = (path, entry.get("requestId") or message.get("id") or entry.get("uuid"))
                if key not in requests:
                    usage = message["usage"]
                    requests[key] = (parse_time(entry["timestamp"]), {k: usage.get(k) or 0 for k in TOKEN_KEYS})
    return sorted(requests.values(), key=lambda request: request[0])


def read_marks(marks_path: Path) -> list:
    """Return (case, start, end) in the order the cases started."""
    starts, ends, order = {}, {}, []
    with open(marks_path, newline="", encoding="utf-8") as file:
        for case, event, time in csv.reader(file):
            if event == "start":
                if case not in starts:
                    order.append(case)
                starts[case] = parse_time(time)  # A case run again keeps its last run
            else:
                ends[case] = parse_time(time)
    missing = [case for case in order if case not in ends or ends[case] < starts[case]]
    if missing:
        sys.exit(f"No end mark after the start mark of: {', '.join(missing)}")
    return [(case, starts[case], ends[case]) for case in order]


def total(requests: list, start: datetime.datetime, end: datetime.datetime) -> tuple:
    selected = [usage for time, usage in requests if start <= time <= end]
    return len(selected), {k: sum(usage[k] for usage in selected) for k in TOKEN_KEYS}


def duration(seconds: float) -> str:
    minutes, seconds = divmod(round(seconds), 60)
    hours, minutes = divmod(minutes, 60)
    return f"{hours}:{minutes:02d}:{seconds:02d}"


def row(name: str, start: datetime.datetime, end: datetime.datetime, requests: list) -> str:
    count, tokens = total(requests, start, end)
    cells = [name, duration((end - start).total_seconds()), str(count)] + [f"{tokens[k]:,}" for k in TOKEN_KEYS]
    return "| " + " | ".join(cells) + " |"


def report(marks_path: Path, transcript: Path) -> None:
    cases = read_marks(marks_path)
    if not cases:
        sys.exit(f"No case in {marks_path}")
    requests = read_requests(session_files(transcript))

    print(f"Transcript: {transcript}\n")
    print("| Case | Duration | Requests | Input | Cache write | Cache read | Output |")
    print("|---|---|---|---|---|---|---|")
    for case, start, end in cases:
        print(row(case, start, end, requests))

    # The whole run includes the preflight, the restore and the time between cases
    run_start = min(start for _, start, _ in cases)
    run_end = max(end for _, _, end in cases)
    print(row("**Whole run**", run_start, run_end, requests))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--marks", type=Path, required=True, help="CSV file of the case marks")
    subparsers = parser.add_subparsers(dest="command", required=True)
    mark_parser = subparsers.add_parser("mark", help="record the start or the end of a case, at the current time")
    mark_parser.add_argument("case")
    mark_parser.add_argument("event", choices=("start", "end"))
    report_parser = subparsers.add_parser("report", help="print the duration and the tokens of each case")
    report_parser.add_argument("--transcript", type=Path, help="session transcript (.jsonl)")
    args = parser.parse_args()

    if args.command == "mark":
        with open(args.marks, "a", newline="", encoding="utf-8") as file:
            csv.writer(file).writerow([args.case, args.event, utc_now()])
    else:
        report(args.marks, args.transcript or find_transcript())


if __name__ == "__main__":
    main()
