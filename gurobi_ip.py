import argparse
import csv
# Import Gurobi
import gurobipy as gp
import os
import random
import sys
import time
import tracemalloc
from datetime import datetime
from gurobipy import GRB


def parse_bmcp_file(file_path):
    """
    Parses a DIMACS-style BMCP geometric graph input from a file.
    """
    vertices = set()
    edges = []
    demands = {}
    self_distances = {}

    with open(file_path, 'r') as f:
        for line in f:
            parts = line.strip().split()
            if not parts:
                continue

            prefix = parts[0]

            # Skip comments and problem definition line
            if prefix in ('c', 'p'):
                continue

            # Parse edge/distance constraints
            elif prefix == 'e':
                u = int(parts[1])
                v = int(parts[2])
                w = int(parts[3])

                vertices.add(u)
                vertices.add(v)

                # If u == v, this is the separation distance for colors on the SAME node
                if u == v:
                    self_distances[u] = w
                # Otherwise, it's the separation distance for ADJACENT nodes
                else:
                    edges.append((u, v, w))

            # Parse node color demands
            elif prefix == 'n':
                u = int(parts[1])
                q = int(parts[2])
                vertices.add(u)
                demands[u] = q

    return sorted(list(vertices)), edges, demands, self_distances


def build_distance_map(vertices, edges, self_distances):
    distance_map = {u: {} for u in vertices}
    for u in vertices:
        distance_map[u][u] = self_distances.get(u, 0)
    for u, v, w in edges:
        distance_map[u][v] = w
        distance_map[v][u] = w
    return distance_map


def calculate_lower_bound(vertices, edges, demands, distance_map):
    lower_bound = 1  # Colors are in Z+, so minimum span is at least 1
    n = len(vertices)

    # 1. Single Vertex Bound
    for u in vertices:
        w_u = demands.get(u, 0)
        if w_u > 0:
            d_uu = distance_map[u].get(u, 0)
            current_vertex_bound = 1 + (w_u - 1) * d_uu
            lower_bound = max(lower_bound, current_vertex_bound)

    # 2. Simple Edge Bound (Clique of size 2)
    for u, v, d_uv in edges:
        if u != v and demands.get(u, 0) > 0 and demands.get(v, 0) > 0:
            w_u = demands.get(u, 0)
            w_v = demands.get(v, 0)

            d_uu = distance_map[u].get(u, 0)
            d_vv = distance_map[v].get(v, 0)

            min_dist = min(d_uu, d_vv, d_uv)
            current_edge_bound = 1 + (w_u + w_v - 1) * min_dist
            lower_bound = max(lower_bound, current_edge_bound)

    if n > 1:
        m = len(edges)
        density = (2.0 * m) / (n * n - n) if n > 1 else 0

        def get_bmcp_clique_lb(C):
            if not C: return 0
            W = sum(demands.get(u, 0) for u in C)
            d_min = float('inf')
            for i in range(len(C)):
                u = C[i]
                d_min = min(d_min, distance_map[u].get(u, 0))
                for j in range(i + 1, len(C)):
                    v = C[j]
                    d_min = min(d_min, distance_map[u].get(v, 0))
            if W == 0 or d_min == float('inf'): return 0
            return 1 + (W - 1) * d_min

        best_clique_lb = 0

        if density <= 0.2 and n < 200:
            R, P, X = [], [u for u in vertices if demands.get(u, 0) > 0], []

            def bron_kerbosch(curr_R, curr_P, curr_X):
                nonlocal best_clique_lb
                if not curr_P and not curr_X:
                    best_clique_lb = max(best_clique_lb,
                                         get_bmcp_clique_lb(curr_R))
                    return
                for v in list(curr_P):
                    new_R = curr_R + [v]
                    new_P = [u for u in curr_P if
                             u != v and distance_map[u].get(v, 0) > 0]
                    new_X = [u for u in curr_X if
                             u != v and distance_map[u].get(v, 0) > 0]

                    bron_kerbosch(new_R, new_P, new_X)

                    curr_P.remove(v)
                    curr_X.append(v)

            bron_kerbosch(R, P, X)
        else:
            # find maximal cliques via randomized selection
            iterations = int(300 * max(1, round(m / n)))

            for i in range(iterations):
                random.seed(i)
                available_nodes = [v for v in vertices if demands.get(v, 0) > 0]
                clique = []
                while available_nodes:
                    v = random.choice(available_nodes)
                    clique.append(v)

                    next_available = []
                    for u in available_nodes:
                        if u != v and distance_map[u].get(v, 0) > 0:
                            next_available.append(u)
                    available_nodes = next_available
                best_clique_lb = max(best_clique_lb, get_bmcp_clique_lb(clique))

        lower_bound = max(lower_bound, best_clique_lb)

    return lower_bound


def calculate_upper_bound(vertices, demands, distance_map):
    n = len(vertices)
    in_V_prime = {v: True for v in vertices}
    v_prime_size = n

    numCol = {v: 0 for v in vertices}
    colorAssign = {v: [] for v in vertices}

    while v_prime_size > 0:
        max_q = -1
        i = -1
        for v in vertices:
            if in_V_prime[v] and demands.get(v, 0) > max_q:
                max_q = demands.get(v, 0)
                i = v

        if i == -1: break

        while numCol[i] < demands.get(i, 0):
            candColor = (numCol[i] * distance_map[i].get(i, 0)) + 1
            violated = True

            while violated:
                violated = False

                for j in vertices:
                    if not in_V_prime[j] or j == i:
                        dist = distance_map[i].get(j, 0)
                        if dist == 0: continue

                        for k in colorAssign[j]:
                            if abs(k - candColor) < dist:
                                violated = True
                                candColor += 1
                                break
                    if violated:
                        break

            colorAssign[i].append(candColor)
            numCol[i] += 1

        in_V_prime[i] = False
        v_prime_size -= 1

    max_color = 0
    for v in vertices:
        for c in colorAssign[v]:
            if c > max_color:
                max_color = c

    return max_color


def solve_mingeq_multi_cdgp(vertices, edges, demands, self_distances,
                            lower_bound, upper_bound, time_limit):
    """
    Builds and solves the MinGEQ-Multi-CDGP-IP model using Gurobi.
    Strictly implements the formulation: Equations (3.17) - (3.23)
    """
    env = gp.Env(empty=True)
    env.setParam('LogToConsole', 0)
    env.start()
    mdl = gp.Model("MinGEQ-Multi-CDGP-IP", env=env)

    mdl.Params.Threads = 1
    mdl.Params.TimeLimit = time_limit

    # --- Variables ---
    # x[i][c] = 1 if color c is assigned to vertex i (Eq. 3.22)
    x = {}
    for i in vertices:
        x[i] = {}
        for c in range(1, upper_bound + 1):
            x[i][c] = mdl.addVar(vtype=GRB.BINARY, name=f"x_{i}_{c}")

    # z_max = maximum color used (Eq. 3.23)
    z_max = mdl.addVar(vtype=GRB.CONTINUOUS, lb=lower_bound, name="z_max")

    # --- Objective ---
    # (3.17) Minimize z_max
    mdl.setObjective(z_max, GRB.MINIMIZE)

    # --- Constraints ---
    # (3.18) Each vertex i must receive exactly q_i colors
    for i in vertices:
        q_i = demands.get(i, 1)
        mdl.addConstr(
            gp.quicksum(x[i][c] for c in range(1, upper_bound + 1)) == q_i,
            name=f"demand_{i}")

    # (3.19) Separation constraints for adjacent vertices
    # x_ic + x_je <= 1 for all (i, j) in E and |c - e| < d_ij
    for (i, j, d_ij) in edges:
        if d_ij > 0:
            for c in range(1, upper_bound + 1):
                e_min = max(1, c - d_ij + 1)
                e_max = min(upper_bound, c + d_ij - 1)
                for e in range(e_min, e_max + 1):
                    mdl.addConstr(x[i][c] + x[j][e] <= 1,
                                  name=f"adj_{i}_{j}_{c}_{e}")

    # (3.20) Separation constraints for the same vertex (multicoloring)
    # x_ic + x_ie <= 1 for all i in V and |c - e| < d_ii (enforcing c < e to prevent x_ic + x_ic <= 1)
    for i in vertices:
        d_ii = self_distances.get(i, 1)
        if d_ii > 0:
            for c in range(1, upper_bound + 1):
                e_max = min(upper_bound, c + d_ii - 1)
                for e in range(c + 1, e_max + 1):
                    mdl.addConstr(x[i][c] + x[i][e] <= 1,
                                  name=f"self_{i}_{c}_{e}")

    # (3.21) z_max must be >= c * x_ic for all used colors
    for i in vertices:
        for c in range(1, upper_bound + 1):
            mdl.addConstr(z_max >= c * x[i][c], name=f"zmax_{i}_{c}")

    # Solve with time and memory tracking
    tracemalloc.start()
    start_time = time.time()

    mdl.optimize()

    wall_time = time.time() - start_time
    _, peak_memory = tracemalloc.get_traced_memory()
    tracemalloc.stop()

    results = {
        "status": "UNKNOWN",
        "span": "N/A",
        "time_used": round(
            mdl.Runtime if hasattr(mdl, "Runtime") else wall_time, 2),
        "memory_used": round(peak_memory / (1024 * 1024), 2)
        # Peak Python memory allocation in MB
    }

    # Extract Status and Span
    if mdl.Status == GRB.OPTIMAL:
        results["status"] = "OPTIMAL"
        results["span"] = int(round(z_max.X))
    elif mdl.SolCount > 0:
        results["status"] = "FEASIBLE"
        results["span"] = int(round(z_max.X))
    elif mdl.Status == GRB.INFEASIBLE:
        results["status"] = "INFEASIBLE"
    elif mdl.Status == GRB.TIME_LIMIT:
        results["status"] = "TIME_LIMIT"

    # Free up model resources
    mdl.dispose()
    env.dispose()

    return results


if __name__ == "__main__":
    # Setup command-line argument parsing
    parser = argparse.ArgumentParser(
        description="Batch solve BMCP instances using Gurobi.")
    parser.add_argument("folderpath", type=str,
                        help="Path to the folder containing DIMACS-format BMCP instances.")
    parser.add_argument("--ub", type=int, default=-1,
                        help="Upper bound for colors. If -1, calculated automatically.")
    parser.add_argument("--timeout", type=int, default=3600,
                        help="Time limit in seconds for the solver (default: 3600).")
    parser.add_argument("--resume", type=str, default=None,
                        help="Path to an existing CSV file to resume from. Skips already processed instances.")
    args = parser.parse_args()

    if not os.path.isdir(args.folderpath):
        print(f"Error: The folder '{args.folderpath}' does not exist.")
        sys.exit(1)

    headers = [
        "instance_name", "V", "E", "lower_bound",
        "upper_bound", "status", "span",
        "time_used", "memory_used"
    ]

    processed_instances = set()

    # Handle the resume logic
    if args.resume:
        if not os.path.isfile(args.resume):
            print(f"Error: The resume file '{args.resume}' does not exist.")
            sys.exit(1)

        csv_filename = args.resume
        file_mode = 'a'
        write_header = False

        # Read the existing CSV to find out what has already been processed
        try:
            with open(csv_filename, 'r') as f:
                reader = csv.reader(f)
                next(reader, None)  # Skip the header
                for row in reader:
                    if row:  # Ignore empty lines
                        processed_instances.add(
                            row[0])  # The instance filename is the first column
            print(
                f"Resuming from {csv_filename}. Found {len(processed_instances)} previously processed instances.")
        except Exception as e:
            print(f"Error reading resume file: {e}")
            sys.exit(1)

    else:
        # Create a new file if not resuming
        timestamp = datetime.now().strftime("%Y-%m-%d-%H-%M-%S")
        csv_filename = f"GUROBI_MIP_{timestamp}.csv"
        file_mode = 'w'
        write_header = True
        print(
            f"Starting batch process. Results will be saved to: {csv_filename}")

    try:
        with open(csv_filename, mode=file_mode, newline='') as csv_file:
            writer = csv.writer(csv_file, delimiter=',')
            if write_header:
                writer.writerow(headers)

            # Iterate through all files in the folder
            for filename in sorted(os.listdir(args.folderpath)):
                filepath = os.path.join(args.folderpath, filename)

                # Skip directories
                if not os.path.isfile(filepath):
                    continue

                # Skip instances we already processed
                if filename in processed_instances:
                    print(f"Skipping {filename} (already processed)")
                    continue

                print(f"\nProcessing: {filename} ...")

                try:
                    vertices, edges, demands, self_distances = parse_bmcp_file(
                        filepath)

                    if not vertices:
                        print(f"  -> Skipped (Empty or invalid format)")
                        continue

                    distance_map = build_distance_map(vertices, edges,
                                                      self_distances)
                    lb_calc = calculate_lower_bound(vertices, edges, demands,
                                                    distance_map)

                    if args.ub == -1:
                        ub = calculate_upper_bound(vertices, demands,
                                                   distance_map)
                    else:
                        ub = args.ub

                    # Solve the instance
                    solve_results = solve_mingeq_multi_cdgp(
                        vertices=vertices,
                        edges=edges,
                        demands=demands,
                        self_distances=self_distances,
                        lower_bound=lb_calc,
                        upper_bound=ub,
                        time_limit=args.timeout
                    )

                    # Write to CSV
                    row = [
                        filename,
                        len(vertices),
                        len(edges),
                        lb_calc,
                        ub,
                        solve_results["status"],
                        solve_results["span"],
                        solve_results["time_used"],
                        solve_results["memory_used"]
                    ]
                    writer.writerow(row)
                    csv_file.flush()  # Ensure data is written immediately in case of unexpected crashes

                    print(
                        f"  -> {solve_results['status']} | Span: {solve_results['span']} | Time: {solve_results['time_used']}s | Mem: {solve_results['memory_used']}MB")

                except Exception as e:
                    print(f"  -> Error processing {filename}: {e}")
                    # Log the failure in the CSV as well
                    writer.writerow(
                        [filename, "ERROR", "ERROR", "ERROR", "ERROR",
                         "UNKNOWN", "N/A", "N/A", "N/A"])
                    csv_file.flush()

        # --- File clean up after full successful completion ---
        # If we reach this point, the loop finished naturally (no KeyboardInterrupt)
        name, ext = os.path.splitext(csv_filename)
        if name.endswith("_partial"):
            final_filename = f"{name[:-8]}{ext}"  # Slice off the 8 characters of "_partial"
            if os.path.exists(csv_filename):
                os.rename(csv_filename, final_filename)
                csv_filename = final_filename

        print(f"\nBatch processing complete. Output saved to {csv_filename}")

    except KeyboardInterrupt:
        # User pressed Ctrl+C
        print("\n\nBatch processing interrupted by user.")

        name, ext = os.path.splitext(csv_filename)

        # Only append _partial if it doesn't already have it
        if not name.endswith("_partial"):
            partial_filename = f"{name}_partial{ext}"
            if os.path.exists(csv_filename):
                os.rename(csv_filename, partial_filename)
                print(f"Partial results saved to {partial_filename}")
        else:
            print(f"Partial results updated in {csv_filename}")

        sys.exit(0)
