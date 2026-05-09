#include <argparse/argparse.hpp>
#include <iostream>
#include <string>
#include <algorithm>
#include <cctype>
#include <optional>

#include "bmcp_solver/BMCPSolver.h"
#include "sat_solver/SatSolver.h"

int main(int argc, char *argv[]) {
    argparse::ArgumentParser program("BMCPSolver");

    program.add_description("A solver for the Bandwidth MultiColoring Problem (BMCP).");

    auto to_upper = [](const std::string &value) {
        std::string result = value;
        std::ranges::transform(result, result.begin(), [](const unsigned char c) { return std::toupper(c); });
        return result;
    };

    auto to_lower = [](const std::string &value) {
        std::string result = value;
        std::ranges::transform(result, result.begin(), [](const unsigned char c) { return std::tolower(c); });
        return result;
    };

    program.add_argument("input_file")
            .help("Path to the BMCP instance file to read.");

    program.add_argument("-s", "--solver")
            .help("SAT solver to use (CADICAL or KISSAT). Case-insensitive. [default: CADICAL]")
            .metavar("SOLVER")
            .nargs(1)
            .action(to_upper)
            .choices("CADICAL", "KISSAT");

    program.add_argument("-m", "--method")
            .help("Solving method to use (g for Greater, s for Staircase). Case-insensitive. [default: g]")
            .metavar("METHOD")
            .nargs(1)
            .action(to_lower)
            .choices("g", "s");

    program.add_argument("-u", "--upper-bound")
            .help("Upper bound for the solver. [default: -1]")
            .metavar("BOUND")
            .nargs(1)
            .scan<'i', int>();

    program.add_argument("-t", "--time-limit")
            .help("Time limit in seconds. [default: NO_TIME_LIMIT]")
            .metavar("SECONDS")
            .nargs(1)
            .scan<'g', double>();

    program.add_argument("-o", "--optimal")
            .help("Find optimal solution (default is false).")
            .flag();

    program.add_argument("-i", "--incremental")
            .help("Enable incremental solving and specify the variable to use (x or y). Case-insensitive.")
            .metavar("VAR")
            .nargs(1)
            .action(to_lower)
            .choices("x", "y");

    try {
        program.parse_args(argc, argv);
    } catch (const std::exception &err) {
        std::cerr << "Error: " << err.what() << std::endl;
        std::cerr << program;
        return 1;
    }

    const auto input_file = program.get<std::string>("input_file");

    const auto solver_str = program.present<std::string>("--solver").value_or("CADICAL");
    const auto method_str = program.present<std::string>("--method").value_or("g");
    const auto upper_bound = program.present<int>("--upper-bound").value_or(-1);
    const auto time_limit = program.present<double>("--time-limit").value_or(SATSolver::NO_TIME_LIMIT);
    const auto find_optimal = program.get<bool>("--optimal");

    bool incremental = false;
    std::string var_incremental = "y";

    if (const auto var_inc = program.present<std::string>("--incremental")) {
        incremental = true;
        var_incremental = *var_inc;
    }

    const SATSolver::SOLVER solver = (solver_str == "KISSAT") ? SATSolver::KISSAT : SATSolver::CADICAL;

    BMCPSolver::SolvingMethod method;
    if (method_str == "g") {
        method = BMCPSolver::SolvingMethod::GREATER;
    } else if (method_str == "s") {
        method = BMCPSolver::SolvingMethod::STAIRCASE;
    } else {
        std::cerr << "Error: Invalid solving method '" << method_str << "'.\n";
        return 1;
    }

    auto [graph, node_weight] = Utility::read_bmcp_instance(input_file);

    const auto bmcp_solver = BMCPSolver::BMCPSolver::create_solver(
        std::move(graph),
        node_weight,
        method,
        solver,
        upper_bound
    );

    auto status = bmcp_solver->solve(time_limit, find_optimal, incremental, var_incremental);

    std::cout << "\n --- Results ---\n";
    switch (status) {
        case SATSolver::OPTIMAL:
            std::cout << "Found an optimal solution\n";
            break;
        case SATSolver::SATISFIABLE:
            std::cout << "Found a satisfiable solution\n";
            break;
        case SATSolver::UNSATISFIABLE:
            std::cout << "No solution exists\n";
            break;
        case SATSolver::UNKNOWN:
        default:
            std::cout << "Cannot find a solution due to time out\n";
            break;
    }

    const int final_span = bmcp_solver->get_span();
    if (final_span != -1) {
        std::cout << "Span: " << final_span << "\n";
    } else {
        std::cout << "Span: N/A\n";
    }
    
    std::cout << "\n--- Final Statistics ---\n";
    auto stats = bmcp_solver->get_statistics();

    std::string result_str;
    switch (status) {
        case SATSolver::OPTIMAL: result_str = "Optimal";
            break;
        case SATSolver::SATISFIABLE: result_str = "Satisfiable";
            break;
        case SATSolver::UNSATISFIABLE: result_str = "Unsatisfiable";
            break;
        case SATSolver::UNKNOWN: result_str = "Unknown";
            break;
        default: result_str = "None";
            break;
    }
    std::cout << "result: " << result_str << "\n";

    if (final_span != -1) {
        std::cout << "span: " << final_span << "\n";
    } else {
        std::cout << "span: N/A\n";
    }

    for (const auto &[key, value]: stats) {
        std::cout << key << ": " << value << "\n";
    }

    return 0;
}
