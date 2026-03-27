import argparse
import concurrent.futures
import csv
import datetime
import os
import subprocess
import sys
import threading

import psutil

STATUS_MAP = {
    "0": "UNKNOWN",
    "10": "SATISFIABLE",
    "20": "UNSATISFIABLE",
    "30": "OPTIMAL"
}

shutdown_event = threading.Event()
active_processes = []
process_lock = threading.Lock()


def parse_arguments():
    parser = argparse.ArgumentParser(description="Batch runner for BMCPSolver.")

    parser.add_argument("--dataset", type=str, default="dataset",
                        help="Path to the folder containing BMCP input files. (default: dataset)")
    parser.add_argument("--exec", type=str, default="./bmcp",
                        help="Path to the bmcp executable. (default: ./bmcp)")

    parser.add_argument("-s", "--solver", type=str, default="CADICAL",
                        help="SAT solver to use (CADICAL or KISSAT).[default: CADICAL]")
    parser.add_argument("-m", "--method", type=str, default="g", choices=['g', 's'],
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

    parser.add_argument("-p", "--parallel-span", action="store_true",
                        help="Enable parallel solving per instance across spans. Disables parallel instance processing. Requires UB > -1 and no incremental mode.")

    parser.add_argument("-r", "--resume", type=str, default=None,
                        help="Path to a previous CSV result file to resume execution from.")

    parser.add_argument("-j", "--jobs", type=int, default=1,
                        help="Number of parallel jobs to run. [default: 1]")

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


def load_previous_results(csv_path):
    results = []
    processed_instances = set()

    if not csv_path:
        return results, processed_instances

    if not os.path.isfile(csv_path):
        print(f"Warning: Resume CSV '{csv_path}' not found. Starting a fresh run.")
        return results, processed_instances

    with open(csv_path, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            results.append(row)
            if 'instance' in row:
                processed_instances.add(row['instance'])

    print(f"Loaded {len(processed_instances)} previous instances from '{csv_path}'.")
    return results, processed_instances


def monitor_memory(proc, mem_tracker, abort_event=None):
    """Background thread function to poll max memory usage in MB and handle specific cancellation."""
    try:
        p = psutil.Process(proc.pid)
        while proc.poll() is None:
            if shutdown_event.is_set() or (abort_event and abort_event.is_set()):
                proc.terminate()
                break

            mem_mb = p.memory_info().rss / (1024 * 1024)
            if mem_mb > mem_tracker[0]:
                mem_tracker[0] = mem_mb
            import time
            time.sleep(0.01)  # Poll every 10ms
    except (psutil.NoSuchProcess, psutil.AccessDenied):
        pass


def run_bmcp_on_file(executable, filepath, upper_bound, args):
    """Original worker: processes an entire instance via the executable's built-in routines."""
    if shutdown_event.is_set():
        return None

    cmd = [executable, "--solver", args.solver, "--method", args.method, "--upper-bound", str(upper_bound)]

    if args.time_limit is not None:
        cmd.extend(["--time-limit", str(args.time_limit)])

    if args.optimal:
        cmd.append("--optimal")

    if args.incremental:
        cmd.extend(["--incremental", args.incremental])

    cmd.append(filepath)

    print(f"Starting: {os.path.basename(filepath)}")

    stats = {"instance": os.path.basename(filepath)}
    mem_tracker = [0.0]

    try:
        process = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

        with process_lock:
            active_processes.append(process)

        monitor_thread = threading.Thread(target=monitor_memory, args=(process, mem_tracker))
        monitor_thread.start()

        stdout, stderr = process.communicate()
        monitor_thread.join()

        with process_lock:
            if process in active_processes:
                active_processes.remove(process)

        if shutdown_event.is_set() or process.returncode in (-2, -9, -15, 130, 137):
            return None

        if process.returncode != 0 and not stdout.strip():
            print(f"Warning: Process {os.path.basename(filepath)} returned non-zero exit status {process.returncode}")

        is_stats_section = False
        for line in stdout.splitlines():
            line = line.strip()
            if line == "Detailed statistics:":
                is_stats_section = True
                continue

            if is_stats_section and ":" in line:
                key, value = line.split(":", 1)
                stats[key.strip()] = value.strip()

        if "status" in stats:
            stats["status"] = STATUS_MAP.get(stats["status"], stats["status"])

        stats["max_memory_used_mb"] = round(mem_tracker[0], 2)
        print(f"Finished: {os.path.basename(filepath)}[{stats.get('status', 'UNKNOWN')}]")
        print(
            f"Founded span: {stats.get('span', 'N/A')}, Time used: {stats.get('time_used', 'N/A')}s, Max Memory: {stats['max_memory_used_mb']} MB")

    except Exception as e:
        if not shutdown_event.is_set():
            print(f"Error running {filepath}: {e}")
        stats["error"] = "Process failed"

    return stats


def run_bmcp_span_worker(executable, filepath, span, args, abort_event):
    """Targeted worker: executes exactly one span for the parallel search."""
    if shutdown_event.is_set() or abort_event.is_set():
        return None

    cmd = [executable, "--solver", args.solver, "--method", args.method, "--upper-bound", str(span)]

    # We NO LONGER pass --time-limit here. Python handles it globally for the instance.
    cmd.append(filepath)

    stats = {"instance": os.path.basename(filepath), "span": str(span)}
    mem_tracker = [0.0]

    try:
        process = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

        with process_lock:
            active_processes.append(process)

        monitor_thread = threading.Thread(target=monitor_memory, args=(process, mem_tracker, abort_event))
        monitor_thread.start()

        stdout, stderr = process.communicate()
        monitor_thread.join()

        with process_lock:
            if process in active_processes:
                active_processes.remove(process)

        if shutdown_event.is_set() or abort_event.is_set() or process.returncode in (-2, -9, -15, 130, 137):
            return None

        is_stats_section = False
        for line in stdout.splitlines():
            line = line.strip()
            if line == "Detailed statistics:":
                is_stats_section = True
                continue

            if is_stats_section and ":" in line:
                key, value = line.split(":", 1)
                stats[key.strip()] = value.strip()

        if "status" in stats:
            stats["status"] = STATUS_MAP.get(stats["status"], stats["status"])

        stats["max_memory_used_mb"] = round(mem_tracker[0], 2)
        return stats

    except Exception as e:
        if not shutdown_event.is_set() and not abort_event.is_set():
            print(f"Error running {filepath} (span {span}): {e}")
        stats["error"] = "Process failed"
        return stats


def run_instance_parallel_spans(executable, filepath, upper_bound, args):
    """Manages parallel span processing for a single instance descending from the Upper Bound."""
    import time
    start_time = time.time()

    print(f"\nStarting parallel span search for: {os.path.basename(filepath)}[UB={upper_bound}]")

    min_sat = upper_bound + 1
    max_unsat = -1
    best_stats = None
    timeout_reached = False

    executor = concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs)
    span_to_future = {}
    span_to_event = {}

    # Tập hợp lưu các span đã được gán để không chạy lại
    tested_spans = set()

    def submit_span(s):
        if s <= 0 or s <= max_unsat or s >= min_sat:
            return
        evt = threading.Event()
        span_to_event[s] = evt
        f = executor.submit(run_bmcp_span_worker, executable, filepath, s, args, evt)
        span_to_future[f] = s
        tested_spans.add(s)

    def get_next_spans(needed):
        """Hàm tự động tính toán các span tiếp theo ưu tiên khoảng cách >= 10."""
        if needed <= 0:
            return []

        candidates = []
        active_spans = set(span_to_future.values())

        # Tạo danh sách các span hợp lệ còn lại (từ cao xuống thấp)
        available = [s for s in range(min_sat - 1, max_unsat, -1)
                     if s not in tested_spans and s not in active_spans and s > 0]

        # Bước 1: Quét ưu tiên khoảng cách tối thiểu là 10
        for s in available:
            if len(candidates) == needed:
                break
            # Kiểm tra khoảng cách với các span đang chạy và các ứng viên đã chọn
            compare_set = active_spans.union(candidates)
            if all(abs(s - active) >= 10 for active in compare_set):
                candidates.append(s)

        # Bước 2: Nếu thiếu worker (do dải khả dụng hẹp lại), fallback về logic cũ là lấp đầy dần từ trên xuống
        if len(candidates) < needed:
            for s in available:
                if len(candidates) == needed:
                    break
                if s not in candidates:
                    candidates.append(s)

        return candidates

    # Nạp worker pool ban đầu
    for span in get_next_spans(args.jobs):
        submit_span(span)

    optimal_found = False

    while span_to_future and not shutdown_event.is_set():
        # --- GLOBAL TIMEOUT LOGIC ---
        elapsed_time = time.time() - start_time
        remaining_time = None

        if args.time_limit is not None:
            remaining_time = args.time_limit - elapsed_time
            if remaining_time <= 0:
                print(f"  -> Time limit of {args.time_limit}s reached!")
                timeout_reached = True
                break

        try:
            done, _ = concurrent.futures.wait(
                span_to_future.keys(),
                timeout=remaining_time,
                return_when=concurrent.futures.FIRST_COMPLETED
            )
        except concurrent.futures.TimeoutError:
            timeout_reached = True
            break

        if not done and remaining_time is not None:
            timeout_reached = True
            break
        # ----------------------------

        for future in done:
            span = span_to_future.pop(future)
            stats = future.result()

            if not stats:
                continue

            status = stats.get("status")
            if status == "SATISFIABLE":
                print(f"  -> Span {span}: SATISFIABLE")
                if span < min_sat:
                    min_sat = span
                    best_stats = stats

                # Hủy các worker đang tìm ở span lớn hơn hoặc bằng min_sat mới
                for active_f, active_s in list(span_to_future.items()):
                    if active_s >= min_sat:
                        span_to_event[active_s].set()

            elif status == "UNSATISFIABLE":
                print(f"  -> Span {span}: UNSATISFIABLE")
                if span > max_unsat:
                    max_unsat = span

                # Hủy các worker đang tìm ở span nhỏ hơn hoặc bằng max_unsat mới
                for active_f, active_s in list(span_to_future.items()):
                    if active_s <= max_unsat:
                        span_to_event[active_s].set()

        # Boundary logic: Optimal is UNSAT + 1
        if max_unsat != -1 and min_sat == max_unsat + 1:
            optimal_found = True
            break

        # Nạp lại worker pool bằng logic get_next_spans
        active_count = sum(1 for f in span_to_future if not f.done())
        needed = args.jobs - active_count
        if needed > 0:
            for span in get_next_spans(needed):
                submit_span(span)

    # Cleanup pending operations (especially crucial if we timed out)
    for evt in span_to_event.values():
        evt.set()
    executor.shutdown(wait=False)

    total_time_used = round(time.time() - start_time, 2)

    if not best_stats:
        best_stats = {
            "instance": os.path.basename(filepath),
            "status": "UNKNOWN" if timeout_reached else "UNSATISFIABLE",
            "span": str(upper_bound)
        }

    best_stats["time_used"] = str(total_time_used)
    best_stats["encoding_time"] = ""
    best_stats["total_solving_time"] = ""

    best_stats["upper_bound"] = str(upper_bound)

    if timeout_reached:
        best_stats["status"] = "SATISFIABLE"
        found_sat_msg = f" (Best SAT span found: {min_sat})" if min_sat <= upper_bound else ""
        print(f"Finished: {os.path.basename(filepath)} [TIMEOUT]{found_sat_msg} in {total_time_used}s")
    elif optimal_found:
        best_stats["status"] = "OPTIMAL"
        best_stats["span"] = str(min_sat)
        print(f"Finished: {os.path.basename(filepath)}[OPTIMAL at span {min_sat}] in {total_time_used}s")
    else:
        if min_sat == 1:
            best_stats["status"] = "OPTIMAL"
            best_stats["span"] = "1"
            print(f"Finished: {os.path.basename(filepath)}[OPTIMAL at span 1] in {total_time_used}s")
        elif min_sat <= upper_bound:
            print(
                f"Finished: {os.path.basename(filepath)}[SATISFIABLE at span {min_sat}, UNSAT boundary not found] in {total_time_used}s")
        else:
            print(
                f"Finished: {os.path.basename(filepath)} [UNSATISFIABLE up to UB {upper_bound}] in {total_time_used}s")

    return best_stats


def save_results(all_results, args, interrupted=False):
    if not all_results:
        print("No files processed. Nothing to save.")
        return

    output_dir = "results"
    os.makedirs(output_dir, exist_ok=True)

    fixed_headers = [
        "instance", "V", "E", "lower_bound", "upper_bound", "variables",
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

    # Validate parallel span conditions
    if args.parallel_span:
        if args.incremental:
            print("Error: Parallel span solving is currently only supported for non-incremental mode.")
            sys.exit(1)

    upper_bounds_map = load_upper_bounds(args.upper_bound)
    all_results, processed_instances = load_previous_results(args.resume)
    interrupted = False

    tasks = []
    for filename in sorted(os.listdir(args.dataset)):
        if filename in processed_instances:
            print(f"Skipping already processed instance: {filename}")
            continue

        filepath = os.path.join(args.dataset, filename)
        if os.path.isfile(filepath):
            current_ub = upper_bounds_map.get(filename, args.default_bound)
            tasks.append((filepath, current_ub))

    try:
        if args.parallel_span:
            print(
                f"Starting parallel SPAN mode with {args.jobs} thread(s) per instance. (Instances executed sequentially). Press Ctrl+C to safely stop.")

            for filepath, ub in tasks:
                if shutdown_event.is_set():
                    break
                if ub <= -1:
                    print(f"Skipping {os.path.basename(filepath)}: Parallel span mode requires UB > -1.")
                    continue

                file_stats = run_instance_parallel_spans(args.exec, filepath, ub, args)
                if file_stats:
                    all_results.append(file_stats)

        else:
            print(f"Starting parallel INSTANCE mode with {args.jobs} parallel job(s). Press Ctrl+C to safely stop.")
            executor = concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs)
            future_to_task = {}

            for filepath, ub in tasks:
                future = executor.submit(run_bmcp_on_file, args.exec, filepath, ub, args)
                future_to_task[future] = filepath

            for future in concurrent.futures.as_completed(future_to_task):
                if shutdown_event.is_set():
                    break

                filepath = future_to_task[future]
                try:
                    file_stats = future.result()
                    if file_stats:
                        all_results.append(file_stats)
                except Exception as exc:
                    if not shutdown_event.is_set():
                        print(f"{os.path.basename(filepath)} generated an exception: {exc}")

            executor.shutdown(wait=False)

    except KeyboardInterrupt:
        print("\n\nExecution interrupted by user! Forcibly killing active jobs and halting...")
        interrupted = True

        shutdown_event.set()

        # Try to kill remaining parallel instances if using the default mode
        if not args.parallel_span:
            for future in future_to_task:
                future.cancel()

        with process_lock:
            for p in active_processes:
                try:
                    p.kill()
                except Exception:
                    pass

    save_results(all_results, args, interrupted)


if __name__ == "__main__":
    main()
