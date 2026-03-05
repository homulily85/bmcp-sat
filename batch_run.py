import argparse
import csv
import datetime
import os
import subprocess
import sys
import threading

import psutil

# Mapping for status codes to human-readable text
STATUS_MAP = {
    "0": "UNKNOWN",
    "10": "SATISFIABLE",
    "20": "UNSATISFIABLE",
    "30": "OPTIMAL"
}


def parse_arguments():
    parser = argparse.ArgumentParser(description="Batch runner for BMCPSolver.")

    parser.add_argument("--dataset", type=str, default="dataset",
                        help="Path to the folder containing BMCP input files. (default: dataset)")
    parser.add_argument("--exec", type=str, default="./bmcp",
                        help="Path to the bmcp executable. (default: ./bmcp)")

    parser.add_argument("-s", "--solver", type=str, default="CADICAL",
                        help="SAT solver to use (CADICAL or KISSAT). [default: CADICAL]")
    parser.add_argument("-m", "--method", type=str, default="g",
                        help="Solving method to use. [default: g]")

    parser.add_argument("-u", "--upper-bound", type=str, default=None,
                        help="Path to CSV file containing upper bounds (header: instance,upper_bound).")
    parser.add_argument("--default-bound", type=int, default=-1,
                        help="Default upper bound if instance is not in CSV or no CSV is provided. [default: -1]")

    parser.add_argument("-t", "--time-limit", type=int,
                        help="Time limit in seconds. [default: NO_TIME_LIMIT]")
    parser.add_argument("-o", "--optimal", action="store_true",
                        help="Find optimal solution (default is false).")
    parser.add_argument("-i", "--incremental", type=str, choices=['x', 'y', 'X', 'Y'],
                        help="Enable incremental solving and specify the variable to use (x or y).")

    return parser.parse_args()


def load_upper_bounds(csv_path):
    bounds = {}
    if not csv_path:
        return bounds

    if not os.path.isfile(csv_path):
        print(f"Warning: Upper bound CSV '{csv_path}' not found. Using defaults for all instances.")
        return bounds

    with open(csv_path, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            if 'instance' in row and 'upper_bound' in row:
                bounds[row['instance']] = int(row['upper_bound'])
            else:
                print("Warning: Upper bound CSV is missing 'instance' or 'upper_bound' headers.")
                break
    return bounds


def monitor_memory(proc, mem_tracker):
    """Background thread function to poll max memory usage in MB."""
    try:
        p = psutil.Process(proc.pid)
        while proc.poll() is None:
            # RSS (Resident Set Size) is the non-swapped physical memory a process has used
            mem_mb = p.memory_info().rss / (1024 * 1024)
            if mem_mb > mem_tracker[0]:
                mem_tracker[0] = mem_mb
            import time
            time.sleep(0.01)  # Poll every 10ms
    except (psutil.NoSuchProcess, psutil.AccessDenied):
        pass


def run_bmcp_on_file(executable, filepath, upper_bound, args):
    cmd = [executable]

    cmd.extend(["--solver", args.solver])
    cmd.extend(["--method", args.method])
    cmd.extend(["--upper-bound", str(upper_bound)])

    if args.time_limit is not None:
        cmd.extend(["--time-limit", str(args.time_limit)])

    if args.optimal:
        cmd.append("--optimal")

    if args.incremental:
        cmd.extend(["--incremental", args.incremental])

    cmd.append(filepath)

    print(f"Running: {' '.join(cmd)}")

    stats = {"instance": os.path.basename(filepath)}
    mem_tracker = [0.0]

    try:
        # Start the process using Popen instead of run() so we can monitor it
        process = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

        # Start the background memory monitoring thread
        monitor_thread = threading.Thread(target=monitor_memory, args=(process, mem_tracker))
        monitor_thread.start()

        # Wait for the process to finish and grab the output
        stdout, stderr = process.communicate()
        monitor_thread.join()

        if process.returncode != 0 and not stdout.strip():
            print(f"Warning: Process returned non-zero exit status {process.returncode}")

        output = stdout

        is_stats_section = False
        for line in output.splitlines():
            line = line.strip()

            if line == "Detailed statistics:":
                is_stats_section = True
                continue

            if is_stats_section and ":" in line:
                key, value = line.split(":", 1)
                stats[key.strip()] = value.strip()

        if "status" in stats:
            stats["status"] = STATUS_MAP.get(stats["status"], stats["status"])

        # Log the max memory used, rounded to 2 decimal places
        stats["max_memory_used_mb"] = round(mem_tracker[0], 2)

    except Exception as e:
        print(f"Error running {filepath}: {e}")
        stats["error"] = "Process failed"
    except FileNotFoundError:
        print(f"Error: Executable '{executable}' not found.")
        sys.exit(1)

    return stats


def save_results(all_results, args, interrupted=False):
    if not all_results:
        print("No files processed. Nothing to save.")
        return

    output_dir = "results"
    os.makedirs(output_dir, exist_ok=True)

    # 1. Added 'max_memory_used_mb' to the high-priority fixed headers
    fixed_headers = [
        "instance", "V", "E", "upper_bound", "variables",
        "clauses", "status", "span", "max_memory_used_mb",
        "encoding_time", "total_solving_time", "time_used"
    ]

    all_keys = set()
    for res in all_results:
        all_keys.update(res.keys())

    extra_headers = sorted([k for k in all_keys if k not in fixed_headers])
    fieldnames = fixed_headers + extra_headers

    method_str = args.method.lower()
    solver_str = args.solver.lower()
    inc_str = args.incremental.lower() if args.incremental else "no_incremental"
    timestamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")

    base_filename = f"{method_str}_{solver_str}_{inc_str}_{timestamp}"

    if interrupted:
        base_filename += "_interupted"

    csv_filename = f"{base_filename}.csv"
    csv_filepath = os.path.join(output_dir, csv_filename)

    with open(csv_filepath, mode='w', newline='', encoding='utf-8') as csv_file:
        writer = csv.DictWriter(csv_file, fieldnames=fieldnames, restval='')
        writer.writeheader()
        for row_data in all_results:
            writer.writerow(row_data)

    status = "Partial" if interrupted else "Complete"
    print(f"\n{status} batch processing saved to: {csv_filepath}")


def main():
    args = parse_arguments()

    if not os.path.isdir(args.dataset):
        print(f"Error: Dataset directory '{args.dataset}' does not exist.")
        return

    upper_bounds_map = load_upper_bounds(args.upper_bound)
    all_results = []
    interrupted = False

    print("Starting batch run. Press Ctrl+C at any time to safely stop and save progress.")

    try:
        for filename in sorted(os.listdir(args.dataset)):
            filepath = os.path.join(args.dataset, filename)

            if os.path.isfile(filepath):
                current_ub = upper_bounds_map.get(filename, args.default_bound)
                file_stats = run_bmcp_on_file(args.exec, filepath, current_ub, args)
                all_results.append(file_stats)

    except KeyboardInterrupt:
        print("\n\nExecution interrupted by user! Halting batch run...")
        interrupted = True

    save_results(all_results, args, interrupted)


if __name__ == "__main__":
    main()
