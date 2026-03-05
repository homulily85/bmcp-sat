//
// Created by homulily85 on 3/4/26.
//

#include "BMCPSolver.h"

#include "method/GreaterMethod.h"
#include "sat_solver/Cadical.h"
#include "sat_solver/Kissat.h"

namespace BMCPSolver {
    void BMCPSolver::calculate_upper_bound() {
    }


    BMCPSolver::BMCPSolver(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                           const SATSolver::SOLVER solver, const int upper_bound) : graph(std::move(graph)),
        node_weight(node_weight), upper_bound(upper_bound) {
        if (solver == SATSolver::CADICAL) {
            sat_solver = std::make_unique<SATSolver::Cadical>();
        } else if (solver == SATSolver::KISSAT) {
            sat_solver = std::make_unique<SATSolver::Kissat>();
        } else {
            throw std::invalid_argument("Invalid SAT solver");
        }

        if (this->upper_bound < 0) {
            calculate_upper_bound();
        }

        span = this->upper_bound;
    }

    std::unique_ptr<BMCPSolver> BMCPSolver::create_solver(std::unique_ptr<Utility::Graph> graph,
                                                          const std::vector<int> &node_weight,
                                                          const SolvingMethod method,
                                                          const SATSolver::SOLVER solver, const int upper_bound) {
        switch (method) {
            case Greater:
                return std::make_unique<GreaterMethod>(std::move(graph), node_weight, solver, upper_bound);

            default:
                throw std::invalid_argument("Invalid solving method");
        }
    }

    SATSolver::SolverStatus BMCPSolver::non_optimal_solving(const double time_limit) {
        encode();
        if (const int result = sat_solver->solve({}, time_limit); result == CaDiCaL::Status::UNKNOWN) {
            status = SATSolver::UNKNOWN;
            return status;
        } else {
            status = result == CaDiCaL::Status::SATISFIABLE ? SATSolver::SATISFIABLE : SATSolver::UNSATISFIABLE;
            return status;
        }
    }

    SATSolver::SolverStatus BMCPSolver::optimal_solving_non_incremental(double time_limit) {
        int result{non_optimal_solving(time_limit)};

        if (result == SATSolver::UNKNOWN) {
            status = SATSolver::UNKNOWN;
            return status;
        }

        if (result == SATSolver::UNSATISFIABLE) {
            status = SATSolver::UNSATISFIABLE;
            return status;
        }

        while (result == CaDiCaL::Status::SATISFIABLE && span > 0) {
            sat_solver->reset();
            span--;
            encode();

            if (time_limit == SATSolver::NO_TIME_LIMIT) {
                result = sat_solver->solve();
                if (result != CaDiCaL::Status::SATISFIABLE) {
                    span++;
                }
            } else {
                const auto remaining_time = time_limit - encoding_time - sat_solver->get_statistics()[
                                                "total_solving_time"];
                result = sat_solver->solve({}, remaining_time);

                if (result != CaDiCaL::Status::SATISFIABLE) {
                    span++;
                }
            }
        }

        status = result != CaDiCaL::Status::UNKNOWN ? SATSolver::OPTIMAL : SATSolver::SATISFIABLE;
        return status;
    }

    SATSolver::SolverStatus BMCPSolver::solve(double time_limit, bool find_optimal) {
        if (find_optimal) {
            return optimal_solving_non_incremental(time_limit);
        } else {
            return non_optimal_solving(time_limit);
        }
    }

    int BMCPSolver::get_span() const {
        return (status != SATSolver::UNKNOWN && status != SATSolver::UNSATISFIABLE) ? span : -1;
    }

    std::unordered_map<std::string, double> BMCPSolver::get_statistics() const {
        auto stats = sat_solver->get_statistics();

        stats["V"] = graph->get_number_of_nodes();
        stats["E"] = graph->get_number_of_edges();
        stats["upper_bound"] = upper_bound;
        stats["status"] = status;
        stats["span"] = get_span();
        stats["encoding_time"] = encoding_time;

        stats["time_used"] = encoding_time + stats["total_solving_time"];

        return std::move(stats);
    }
} // BMCPSolver
