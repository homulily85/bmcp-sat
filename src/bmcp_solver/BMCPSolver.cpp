//
// Created by homulily85 on 3/4/26.
//

#include "BMCPSolver.h"

#include <iostream>
#include <cmath>
#include <random>
#include <algorithm>
#include <functional>

#include "method/GreaterMethod.h"
#include "method/StaircaseMethod.h"
#include "sat_solver/Cadical.h"
#include "sat_solver/Kissat.h"

namespace BMCPSolver {
    void BMCPSolver::calculate_lower_bound() {
        lower_bound = 1; // Colors are in Z+, so minimum span is at least 1
        const int n = graph->get_number_of_nodes();

        // 1. Single Vertex Bound
        // For each node u, we need w(u) colors.
        // They must be separated by the self-loop weight d(u, u).
        for (int u = 0; u < n; ++u) {
            if (const int w_u = node_weight[u]; w_u > 0) {
                const int d_uu = graph->get_weight(u, u);
                int current_vertex_bound = 1 + (w_u - 1) * d_uu;
                lower_bound = std::max(lower_bound, current_vertex_bound);
            }
        }

        // 2. Simple Edge Bound (Clique of size 2)
        // For each edge (u, v), the total colors required between both nodes is w(u) + w(v).
        // The minimum separation between ANY two colors assigned to these nodes
        // is the minimum of their self-loops and the edge weight itself.
        for (const auto &edge: graph->get_edges()) {
            int u = std::get<0>(edge);
            int v = std::get<1>(edge);
            int d_uv = std::get<2>(edge);

            // Ignore self loops here (already covered) and zero-weight nodes
            if (u != v && node_weight[u] > 0 && node_weight[v] > 0) {
                const int w_u = node_weight[u];
                const int w_v = node_weight[v];

                int d_uu = graph->get_weight(u, u);
                int d_vv = graph->get_weight(v, v);

                // The tightest bottleneck distance among these two nodes
                int min_dist = std::min({d_uu, d_vv, d_uv});
                int current_edge_bound = 1 + (w_u + w_v - 1) * min_dist;

                lower_bound = std::max(lower_bound, current_edge_bound);
            }
        }

        if (n > 1) {
            int m = graph->get_number_of_edges();
            double density = (2.0 * m) / (static_cast<double>(n) * n - n);

            // Lambda to calculate BMCP lower bound of a specific clique
            auto get_bmcp_clique_lb = [&](const std::vector<int>& C) {
                if (C.empty()) return 0;
                int W = 0;
                int d_min = 1e9;
                for (size_t i = 0; i < C.size(); ++i) {
                    int u = C[i];
                    W += node_weight[u];
                    d_min = std::min(d_min, graph->get_weight(u, u));
                    for (size_t j = i + 1; j < C.size(); ++j) {
                        int v = C[j];
                        d_min = std::min(d_min, graph->get_weight(u, v));
                    }
                }
                if (W == 0 || d_min == 1e9) return 0;
                return 1 + (W - 1) * d_min;
            };

            int best_clique_lb = 0;

            // if the graph is small enough: iterate over all possible maximal cliques (Bron-Kerbosch)
            if (density <= 0.2 && n < 200) {
                std::vector<int> R, P, X;
                for (int i = 0; i < n; ++i) {
                    if (node_weight[i] > 0) P.push_back(i);
                }

                std::function<void(std::vector<int>&, std::vector<int>&, std::vector<int>&)> bron_kerbosch =
                    [&](std::vector<int>& curr_R, std::vector<int>& curr_P, std::vector<int>& curr_X) {
                    if (curr_P.empty() && curr_X.empty()) {
                        best_clique_lb = std::max(best_clique_lb, get_bmcp_clique_lb(curr_R));
                        return;
                    }
                    std::vector<int> P_copy = curr_P;
                    for (int v : P_copy) {
                        std::vector<int> new_R = curr_R;
                        new_R.push_back(v);

                        std::vector<int> new_P;
                        for (int u : curr_P) {
                            if (graph->get_weight(u, v) > 0) new_P.push_back(u);
                        }

                        std::vector<int> new_X;
                        for (int u : curr_X) {
                            if (graph->get_weight(u, v) > 0) new_X.push_back(u);
                        }

                        bron_kerbosch(new_R, new_P, new_X);

                        curr_P.erase(std::remove(curr_P.begin(), curr_P.end(), v), curr_P.end());
                        curr_X.push_back(v);
                    }
                };

                bron_kerbosch(R, P, X);
            } 
            // else find maximal cliques via randomized selection (Equivalent to MIS on the antigraph)
            else {
                int iterations = 300 * std::max(1, static_cast<int>(std::round(static_cast<double>(m) / n)));

                for (int i = 0; i < iterations; ++i) {
                    std::mt19937 gen(i); // seed = i
                    std::vector<int> available_nodes;
                    for (int v = 0; v < n; ++v) {
                        if (node_weight[v] > 0) available_nodes.push_back(v);
                    }

                    std::vector<int> clique;
                    while (!available_nodes.empty()) {
                        std::uniform_int_distribution<> dist(0, available_nodes.size() - 1);
                        int v = available_nodes[dist(gen)];
                        clique.push_back(v);

                        std::vector<int> next_available;
                        for (int u : available_nodes) {
                            if (u != v && graph->get_weight(u, v) > 0) { // Keep only adjacent nodes
                                next_available.push_back(u);
                            }
                        }
                        available_nodes = std::move(next_available);
                    }
                    best_clique_lb = std::max(best_clique_lb, get_bmcp_clique_lb(clique));
                }
            }

            // Update global lower bound
            lower_bound = std::max(lower_bound, best_clique_lb);
        }
    }

    void BMCPSolver::calculate_upper_bound() {
        const int n = graph->get_number_of_nodes();

        // V' <- V
        std::vector<bool> in_V_prime(n, true);
        int v_prime_size = n;

        // numCol[i] <- 0
        // colorAssign[i] <- empty
        std::vector<int> numCol(n, 0);
        std::vector<std::vector<int> > colorAssign(n);

        // while V' != empty do
        while (v_prime_size > 0) {
            // i <- arg max_{v \in V'} q_v
            int max_q = -1;
            int i = -1;
            for (int v = 0; v < n; ++v) {
                if (in_V_prime[v] && node_weight[v] > max_q) {
                    max_q = node_weight[v];
                    i = v;
                }
            }

            if (i == -1) break; // Safety fallback

            // while numCol[i] < q_i do
            while (numCol[i] < node_weight[i]) {
                // candColor <- (numCol[i] * d_{i,i}) + 1
                int candColor = (numCol[i] * graph->get_weight(i, i)) + 1;
                bool violated = true;

                // while violated == true do
                while (violated) {
                    violated = false;

                    // FIX: We must check against already processed nodes (!in_V_prime[j])
                    // AND we must check against the current node itself (j == i) to maintain
                    // the strict d_{i,i} separation between multiple colors on the same node.
                    for (int j = 0; j < n; ++j) {
                        if (!in_V_prime[j] || j == i) {
                            int dist = graph->get_weight(i, j);

                            // Optimization: skip entirely if there's no edge/distance constraint
                            if (dist == 0) continue;

                            // for each k \in colorAssign[j] do
                            for (int k: colorAssign[j]) {
                                // if |k - candColor| < d_{i,j} then
                                if (std::abs(k - candColor) < dist) {
                                    violated = true;
                                    candColor = candColor + 1;
                                    break;
                                }
                            }
                        }
                        // if violated == true then break
                        if (violated) {
                            break;
                        }
                    }
                }

                // colorAssign[i] <- colorAssign[i] U {candColor}
                colorAssign[i].push_back(candColor);
                // numCol[i] <- numCol[i] + 1
                numCol[i] = numCol[i] + 1;
            }

            // V' <- V' - {i}
            in_V_prime[i] = false;
            v_prime_size--;
        }

        // The upper bound is defined as the maximum color assigned throughout the graph.
        int max_color = 0;
        for (int v = 0; v < n; ++v) {
            for (int c: colorAssign[v]) {
                if (c > max_color) {
                    max_color = c;
                }
            }
        }

        // Save bounds to instance property
        this->upper_bound = max_color;
    }


    BMCPSolver::BMCPSolver(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                           const SATSolver::SOLVER solver, const int upper_bound) : graph(std::move(graph)),
        node_weight(node_weight), upper_bound(upper_bound), solver_name(solver) {
        if (solver == SATSolver::CADICAL) {
            sat_solver = std::make_unique<SATSolver::Cadical>();
        } else if (solver == SATSolver::KISSAT) {
            sat_solver = std::make_unique<SATSolver::Kissat>();
        } else {
            throw std::invalid_argument("Invalid SAT solver");
        }

        if (this->upper_bound < 0) {
            calculate_upper_bound();
            is_user_defined_upper_bound = false;
        }

        calculate_lower_bound();

        span = this->upper_bound;
    }

    std::unique_ptr<BMCPSolver> BMCPSolver::create_solver(std::unique_ptr<Utility::Graph> graph,
                                                          const std::vector<int> &node_weight,
                                                          const SolvingMethod method,
                                                          const SATSolver::SOLVER solver, const int upper_bound) {
        switch (method) {
            case GREATER:
                return std::make_unique<GreaterMethod>(std::move(graph), node_weight, solver, upper_bound);

            case STAIRCASE:
                return std::make_unique<StaircaseMethod>(std::move(graph), node_weight, solver, upper_bound);
            default:
                throw std::invalid_argument("Invalid solving method");
        }
    }

    SATSolver::SolverStatus BMCPSolver::non_optimal_solving(const double time_limit) {
        if (is_user_defined_upper_bound) {
            encode();
            int result;
            if (time_limit == SATSolver::NO_TIME_LIMIT) {
                result = sat_solver->solve();
            } else {
                result = sat_solver->solve({}, time_limit);
            }

            if (result == 0) {
                status = SATSolver::UNKNOWN;
            } else {
                status = (result == 10) ? SATSolver::SATISFIABLE : SATSolver::UNSATISFIABLE;
            }
            print_step_statistics(upper_bound, status);
            return status;
        } else {
            status = SATSolver::SATISFIABLE;
            print_step_statistics(upper_bound, status);
            return status;
        }
    }

    SATSolver::SolverStatus BMCPSolver::optimal_solving_non_incremental(const double time_limit) {
        if (int result_initial = non_optimal_solving(time_limit);
            result_initial == SATSolver::UNKNOWN || result_initial == SATSolver::UNSATISFIABLE) {
            status = static_cast<SATSolver::SolverStatus>(result_initial);
            return status;
        }

        int best_span = span;
        int low = lower_bound;
        int high = span - 1;
        bool timed_out = false;

        while (low <= high) {
            const int mid = low + (high - low) / 2;
            span = mid;

            sat_solver->reset();
            encode();

            double remaining_time = SATSolver::NO_TIME_LIMIT;
            if (time_limit != SATSolver::NO_TIME_LIMIT) {
                remaining_time = time_limit - encoding_time - sat_solver->get_statistics()["total_solving_time"];
                if (remaining_time <= 0) {
                    timed_out = true;
                    print_step_statistics(mid, SATSolver::UNKNOWN);
                    break;
                }
            }

            int current_result;
            if (remaining_time == SATSolver::NO_TIME_LIMIT) {
                current_result = sat_solver->solve();
            } else {
                current_result = sat_solver->solve({}, remaining_time);
            }

            SATSolver::SolverStatus step_status = SATSolver::UNKNOWN;
            if (current_result == 10) step_status = SATSolver::SATISFIABLE;
            else if (current_result == 20) step_status = SATSolver::UNSATISFIABLE;

            print_step_statistics(mid, step_status);

            if (current_result == 10) {
                best_span = mid;
                high = mid - 1;
            } else if (current_result == 20) {
                low = mid + 1;
            } else {
                timed_out = true;
                break;
            }
        }

        span = best_span;
        status = timed_out ? SATSolver::SATISFIABLE : SATSolver::OPTIMAL;
        return status;
    }

    SATSolver::SolverStatus BMCPSolver::optimal_solving_incremental(const double time_limit,
                                                                    const std::string &variable_for_incremental) {
        int current_result = non_optimal_solving(time_limit);

    if (current_result == SATSolver::UNKNOWN || current_result == SATSolver::UNSATISFIABLE) {
        status = static_cast<SATSolver::SolverStatus>(current_result);
        return status;
    }

    if (span <= lower_bound) {
        status = SATSolver::OPTIMAL;
        return status;
    }

    if (!is_user_defined_upper_bound) {
        span--;
        encode();

        if (time_limit == SATSolver::NO_TIME_LIMIT) {
            current_result = sat_solver->solve();
        } else {
            const auto remaining_time = time_limit - encoding_time - sat_solver->get_statistics()[
                                            "total_solving_time"];
            current_result = sat_solver->solve({}, remaining_time);
        }

        SATSolver::SolverStatus step_status = SATSolver::UNKNOWN;
        if (current_result == 10) step_status = SATSolver::SATISFIABLE;
        else if (current_result == 20) step_status = SATSolver::UNSATISFIABLE;

        print_step_statistics(span, step_status);

        if (current_result != 10) {
            span++;
        }
    }

        while (current_result == 10 && span > lower_bound) {
            int current_span_check = span - 1;
            add_assumption(variable_for_incremental);

            if (time_limit == SATSolver::NO_TIME_LIMIT) {
                current_result = sat_solver->solve();
            } else {
                const auto remaining_time = time_limit - encoding_time - sat_solver->get_statistics()[
                                                "total_solving_time"];
                if (remaining_time <= 0) {
                    current_result = 0; // Timeout trigger
                } else {
                    current_result = sat_solver->solve({}, remaining_time);
                }
            }

            SATSolver::SolverStatus step_status = SATSolver::UNKNOWN;
            if (current_result == 10) step_status = SATSolver::SATISFIABLE;
            else if (current_result == 20) step_status = SATSolver::UNSATISFIABLE;

            print_step_statistics(current_span_check, step_status);

            if (current_result == 10) {
                span--;
            }
        }

        status = current_result != 0 ? SATSolver::OPTIMAL : SATSolver::SATISFIABLE;
        return status;
    }

    SATSolver::SolverStatus BMCPSolver::solve(const double time_limit, const bool find_optimal, const bool incremental,
                                              const std::string &variable_for_incremental) {
        if (!find_optimal) {
            return non_optimal_solving(time_limit);
        } else {
            if (!incremental) {
                return optimal_solving_non_incremental(time_limit);
            } else {
                if (solver_name == SATSolver::KISSAT) {
                    throw std::runtime_error("Incremental solving is not supported for Kissat.");
                }
                return optimal_solving_incremental(time_limit, variable_for_incremental);
            }
        }
    }

    int BMCPSolver::get_span() const {
        return (status != SATSolver::UNKNOWN && status != SATSolver::UNSATISFIABLE) ? span : -1;
    }

    std::unordered_map<std::string, double> BMCPSolver::get_statistics() const {
        auto stats = sat_solver->get_statistics();

        stats["V"] = graph->get_number_of_nodes();
        stats["E"] = graph->get_number_of_edges();
        stats["lower_bound"] = lower_bound;
        stats["upper_bound"] = upper_bound;
        stats["status"] = status;
        stats["span"] = get_span();
        stats["encoding_time"] = encoding_time;

        stats["time_used"] = encoding_time + stats["total_solving_time"];

        return std::move(stats);
    }

    void BMCPSolver::print_step_statistics(const int checked_span, const SATSolver::SolverStatus current_status) const {
        if (current_status == SATSolver::SATISFIABLE || current_status == SATSolver::OPTIMAL) {
            std::cout << "Found a new span: " << checked_span << "\n\n";
        } else if (current_status == SATSolver::UNSATISFIABLE) {
            std::cout << "Span is UNSAT: " << checked_span << "\n\n";
        } else {
            std::cout << "TIMEOUT while checking span: " << checked_span << "\n\n";
        }

        std::cout << "--- Current statistic ---\n";
        auto stats = get_statistics();


        std::string result_str;
        switch (current_status) {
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

        if (const int current_span = get_span(); current_span != -1) {
            std::cout << "span: " << current_span << "\n";
        } else {
            std::cout << "span: N/A\n";
        }

        for (const auto &[key, value]: stats) {
            std::cout << key << ": " << value << "\n";
        }
        std::cout << "-------\n\n";
    }
} // BMCPSolver
