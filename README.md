# BMCPSolver: SAT-based Exact Solver for the Bandwidth Multicoloring Problem

This repository provides the C++ source code for the paper **"Proving
Optimality for the Bandwidth Multicoloring Problem via SAT"**

---

## Prerequisites and Dependencies

* **C++ Standard:** C++20 is required.


* **Build System:** CMake version 3.14 or higher.


* **CaDiCaL SAT Solver:** Users need to compile and include the CaDiCaL SAT
  solver themselves. The build system looks for the compiled library at
  `external/cadical/libcadical.a` and the header file at
  `external/cadical/include/cadical.hpp`


* **External Libraries:** GoogleTest and Argparse are fetched and managed
  automatically via CMake.

---

## Build Instructions

1. Ensure you have compiled CaDiCaL and placed `libcadical.a` and its headers in
   the `external/cadical/` directory.


2. Run the following CMake commands from the root directory:

```bash
mkdir build
cd build
cmake ..
cmake --build .

```

This will generate the `bmcp` executable and the `bmcp_tests` unit test binary.

---

## Usage

The compiled `bmcp` program requires an input instance file and accepts several
optional arguments.

```bash
./bmcp [OPTIONS] input_file

```

### Command-Line Arguments

* `input_file`: Path to the BMCP instance file to read.


* `-m, --method METHOD`: Solving method to use. Case-insensitive.


* `obe`: Order-based Encoding (Default).


* `sbe`: Slot-based Encoding.


* `fe`: Flat Encoding.


* `-u, --upper-bound BOUND`: Provide an upper bound for the solver. Default is
  `-1` (which forces the solver to calculate the upper bound using a greedy
  heuristic).


* `-t, --time-limit SECONDS`: Time limit in seconds. Default is no time limit.


* `-o, --optimal`: Flag to find the optimal solution. If not provided, it
  defaults to false and only seeks a non-optimal satisfiable solution.


* `-i, --incremental VAR`: Enable incremental solving. You must specify the
  variable to use (either `x` or `y`), case-insensitive.

### Example

To solve a BMCP instance using the default Order-Based Encoding (OBE) and search
for the optimal span within a 3600-second time limit:

```bash
./bmcp -m obe -o -t 3600 instances/GEOM20.txt

```

---

## Output and Statistics

Upon execution, the solver reports the result status (`Optimal`, `Satisfiable`,
`Unsatisfiable`, or `Unknown` due to timeout) along with the calculated span.
Final statistics include:

* `total_solving_time`: The time spent actively solving.


* `encoding_time`: The time required to generate variables and clauses.


* `variables` / `clauses`: The total variables and clauses added to the CaDiCaL
  solver.


* `lower_bound` / `upper_bound`: The bounds established during the initial graph
  analysis.