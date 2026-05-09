from __future__ import annotations

import argparse
import csv
import datetime as dt
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

from dotenv import load_dotenv
from pymongo import MongoClient
from pymongo.collection import Collection

load_dotenv()

FINAL_STAT_KEYS = [
    "V",
    "E",
    "lower_bound",
    "upper_bound",
    "result",
    "span",
    "variables",
    "clauses",
    "encoding_time",
    "total_solving_time",
    "time_used",
    "backbone",
    "chronological",
    "conflicts",
    "congruence",
    "decisions",
    "eliminated",
    "equivs", "factored",
    "fixed",
    "inc-decay",
    "learned",
    "learned_lits",
    "lucky",
    "minimized",
    "minishrunken",
    "otfs",
    "propagations",
    "reactivated",
    "reduced",
    "rephased",
    "restarts",
    "restored",
    "shrunken",
    "stabilizing",
    "strengthened",
    "substituted",
    "subsumed",
    "ticks",
    "vivified",
    "walked",
    "weakened"
]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Batch-run bmcp-solver (C++ version) over all top-level .col instances in a folder and export final statistics to CSV and MongoDB."
        )
    )

    parser.add_argument("-s", "--solver", choices=["cadical", "kissat"], default="cadical",
                        help="SAT solver to use (CADICAL or KISSAT). Case-insensitive.")
    parser.add_argument("-m", "--method", default="g", help="Solving method: g (Greater) or s (Staircase).")
    parser.add_argument("-u", "--upper-bound", type=int, default=-1, help="Upper bound, -1 for none.")
    parser.add_argument("-t", "--time-limit", type=int, default=-1, help="Time limit in seconds, -1 for none.")
    parser.add_argument("-o", "--optimal", action="store_true", help="Find optimal solution.")
    parser.add_argument("-i", "--incremental", choices=["x", "y"],
                        help="Enable incremental solving and specify the variable to use (x or y).")

    parser.add_argument(
        "instances_dir",
        type=Path,
        help="Folder containing top-level .col instances",
    )

    parser.add_argument(
        "--stop-on-error",
        action="store_true",
        help="Stop batch execution at first failed run",
    )

    parser.add_argument(
        "--mongo-uri",
        default=os.getenv("MONGO_URI", "mongodb://localhost:27017/"),
        help="MongoDB connection URI. Defaults to MONGO_URI in .env or localhost."
    )
    parser.add_argument(
        "--mongo-db",
        default=os.getenv("MONGO_DB", "bmcp"),
        help="MongoDB database name. Defaults to MONGO_DB in .env or 'bmcp'."
    )

    return parser.parse_args()


def sanitize_component(value: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9_-]+", "-", value.strip())
    return cleaned.strip("-") or "x"


def discover_instances(folder: Path) -> list[Path]:
    if not folder.exists() or not folder.is_dir():
        raise FileNotFoundError(f"instances_dir is not a directory: {folder}")

    files = [p for p in folder.iterdir() if p.is_file() and p.suffix.lower() == ".col"]
    files.sort(key=lambda p: p.name.lower())
    return files


def build_csv_path(args: argparse.Namespace, stamp: str) -> Path:
    script_dir = Path(__file__).resolve().parent
    results_dir = script_dir / "results"
    results_dir.mkdir(parents=True, exist_ok=True)

    parts = [
        sanitize_component(args.method.lower()),
        sanitize_component(args.solver.lower()),
    ]
    if args.incremental:
        parts.append(f"incremental_{args.incremental}")
    elif args.optimal:
        parts.append("optimal")

    filename = "_".join(parts + [stamp]) + ".csv"
    return results_dir / filename


def setup_mongodb(uri: str, db_name: str, col_name: str) -> tuple[MongoClient, Collection]:
    client = MongoClient(uri)
    db = client[db_name]
    collection = db[col_name]
    return client, collection


def parse_value(val: str | None):
    """Helper to convert strings to int/float for better MongoDB querying."""
    if val is None:
        return None
    try:
        if '.' in val:
            return float(val)
        return int(val)
    except ValueError:
        return val


def insert_span_record(collection: Collection, instance_file: str, cmd_line: str, stats: dict[str, str],
                       args: argparse.Namespace):
    document = {
        "timestamp": dt.datetime.now(dt.timezone.utc),
        "instance_file": instance_file,
        "command_line": cmd_line,
        "solver": args.solver,
        "method": args.method,
        "optimal": bool(args.optimal),
        "incremental": args.incremental if args.incremental else False,
    }

    for k in FINAL_STAT_KEYS:
        document[k] = parse_value(stats.get(k))

    collection.insert_one(document)


def build_cpp_args(args: argparse.Namespace, instance: Path) -> list[str]:
    cpp_args = ["-m", args.method, "-s", args.solver.upper()]

    if args.upper_bound >= 0:
        cpp_args.extend(["-u", str(args.upper_bound)])
    if args.time_limit >= 0:
        cpp_args.extend(["-t", str(args.time_limit)])

    if args.optimal:
        cpp_args.append("-o")
    if args.incremental:
        cpp_args.extend(["-i", args.incremental])

    cpp_args.append(str(instance))
    return cpp_args


def parse_final_statistics(stdout: str) -> tuple[dict[str, str], str | None]:
    lines = stdout.splitlines()

    span_msg_pattern = re.compile(r"^(Found a new span|Span is UNSAT|TIMEOUT while checking span):\s*(\d+)")
    last_checked_span = None
    for line in lines:
        match = span_msg_pattern.match(line.strip())
        if match:
            last_checked_span = match.group(2)

    final_header_indexes = [i for i, line in enumerate(lines) if line.strip() == "--- Final Statistics ---"]
    if not final_header_indexes:
        return {}, "final statistics block not found"

    start_idx = final_header_indexes[-1] + 1
    stats: dict[str, str] = {}

    kv_pattern = re.compile(r"^([A-Za-z_]+):\s*(.+)$")
    for raw_line in lines[start_idx:]:
        line = raw_line.strip()
        if not line:
            if stats:
                break
            continue
        if line.startswith("---"):
            break

        match = kv_pattern.match(line)
        if not match:
            if stats:
                break
            continue

        key, value = match.group(1), match.group(2).strip()
        if key in {"encoding_time", "total_solving_time", "total_time"} and value.endswith("s"):
            value = value[:-1]

        if key == "span" and last_checked_span is not None:
            value = last_checked_span

        stats[key] = value

    if "span" not in stats and last_checked_span is not None:
        stats["span"] = last_checked_span

    if not stats:
        return stats, "final statistics block was empty"

    return stats, None


def run_instance(args: argparse.Namespace, instance: Path, db_collection: Collection) -> tuple[int, str, str]:
    script_dir = Path(__file__).resolve().parent
    bmcp_bin = script_dir / "bmcp"

    if not bmcp_bin.exists() or not bmcp_bin.is_file():
        raise FileNotFoundError(f"bmcp binary not found at {bmcp_bin}. Please compile the C++ source first.")

    cmd = [str(bmcp_bin)] + build_cpp_args(args, instance)
    cmd_str = shlex.join(cmd)

    process = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )

    stdout_lines = []
    current_stats = {}
    in_current_stats = False

    kv_pattern = re.compile(r"^([A-Za-z_]+):\s*(.+)$")
    span_msg_pattern = re.compile(r"^(Found a new span|Span is UNSAT|TIMEOUT while checking span):\s*(\d+)")
    last_seen_span = None
    last_seen_result = None

    if process.stdout is not None:
        for line in process.stdout:
            stdout_lines.append(line)
            stripped = line.strip()

            span_match = span_msg_pattern.match(stripped)
            if span_match:
                msg_type = span_match.group(1)
                last_seen_span = span_match.group(2)

                if msg_type == "Found a new span":
                    last_seen_result = "Satisfiable"
                elif msg_type == "Span is UNSAT":
                    last_seen_result = "Unsatisfiable"
                elif msg_type == "TIMEOUT while checking span":
                    last_seen_result = "Unknown"

            if stripped == "--- Current statistic ---":
                in_current_stats = True
                current_stats = {}

                if last_seen_span is not None:
                    current_stats["span"] = last_seen_span
                if last_seen_result is not None:
                    current_stats["result"] = last_seen_result
                continue

            elif stripped == "-------" and in_current_stats:
                in_current_stats = False
                insert_span_record(db_collection, instance.name, cmd_str, current_stats, args)
                continue

            if in_current_stats:
                match = kv_pattern.match(stripped)
                if match:
                    key, value = match.group(1), match.group(2).strip()
                    if key in {"encoding_time", "total_solving_time", "total_time"} and value.endswith("s"):
                        value = value[:-1]

                    if key == "span" and last_seen_span is not None:
                        value = last_seen_span
                    if key == "result" and last_seen_result is not None:
                        value = last_seen_result

                    current_stats[key] = value

    process.wait()
    stderr_output = process.stderr.read() if process.stderr else ""
    return process.returncode, "".join(stdout_lines), stderr_output


def first_nonempty_line(text: str) -> str:
    for line in text.splitlines():
        stripped = line.strip()
        if stripped:
            return stripped
    return ""


def interrupted_csv_path(path: Path) -> Path:
    return path.with_name(f"{path.stem}_interrupted{path.suffix}")


def main() -> int:
    args = parse_args()

    if args.solver.lower() == "kissat" and args.incremental:
        print("Error: kissat cannot be used with --incremental.", file=sys.stderr)
        return 2

    try:
        instances = discover_instances(args.instances_dir)
    except FileNotFoundError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2

    if not instances:
        print(f"Error: no top-level .col files found in {args.instances_dir}", file=sys.stderr)
        return 2

    start_timestamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")

    mongo_client, mongo_collection = setup_mongodb(args.mongo_uri, args.mongo_db, start_timestamp)

    csv_path = build_csv_path(args, start_timestamp)
    fieldnames = ["instance_file"] + FINAL_STAT_KEYS
    rows: list[dict[str, str]] = []

    total = len(instances)
    failed_runs = 0
    failed_parses = 0
    interrupted = False

    try:
        for idx, instance in enumerate(instances, start=1):
            print(f"[{idx}/{total}] Running {instance.name}")
            try:
                exit_code, stdout, stderr = run_instance(args, instance, mongo_collection)
            except KeyboardInterrupt:
                interrupted = True
                print("\nInterrupted by user (Ctrl+C). Stopping batch run.")
                break

            row = {key: "" for key in fieldnames}
            row["instance_file"] = instance.name
            status = "ok"

            stats, parse_error = parse_final_statistics(stdout)
            if stats:
                for key in FINAL_STAT_KEYS:
                    row[key] = stats.get(key, "")

            if exit_code != 0:
                failed_runs += 1
                err = first_nonempty_line(stderr) or "run failed"
                status = "run_failed"
                print(f"  warning: {instance.name} failed: {err}")
            elif parse_error:
                failed_parses += 1
                status = "parse_failed"
                print(f"  warning: {instance.name} parse issue: {parse_error}")

            rows.append(row)

            if args.stop_on_error and status != "ok":
                print("Stopping early due to --stop-on-error.")
                break
    finally:
        mongo_client.close()

    output_csv_path = interrupted_csv_path(csv_path) if interrupted else csv_path

    with output_csv_path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

    ok_count = len(rows) - failed_runs - failed_parses
    print("\nBatch run complete")
    print(f"CSV exported to: {output_csv_path}")

    safe_uri = args.mongo_uri.split("@")[-1] if "@" in args.mongo_uri else args.mongo_uri
    # Log the exact dynamically generated collection name being used
    print(f"MongoDB saved to: {safe_uri} -> {args.mongo_db}.{start_timestamp}")

    print(f"Processed: {len(rows)}/{total}")
    print(f"Successful: {ok_count}")
    print(f"Run failures: {failed_runs}")
    print(f"Parse failures: {failed_parses}")

    if interrupted:
        return 130

    return 0 if failed_runs == 0 and failed_parses == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
