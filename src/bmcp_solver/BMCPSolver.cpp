//
// Created by homulily85 on 3/4/26.
//

#include "BMCPSolver.h"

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
            if (const int result = sat_solver->solve({}, time_limit); result == CaDiCaL::Status::UNKNOWN) {
                status = SATSolver::UNKNOWN;
                return status;
            } else {
                status = result == CaDiCaL::Status::SATISFIABLE ? SATSolver::SATISFIABLE : SATSolver::UNSATISFIABLE;
                return status;
            }
        } else {
            status = SATSolver::SATISFIABLE;
            return status;
        }
    }

    SATSolver::SolverStatus BMCPSolver::optimal_solving_non_incremental(const double time_limit) {
        // 1. Find an initial upper bound
        int result{non_optimal_solving(time_limit)};

        if (result == SATSolver::UNKNOWN) {
            status = SATSolver::UNKNOWN;
            return status;
        }

        if (result == SATSolver::UNSATISFIABLE) {
            status = SATSolver::UNSATISFIABLE;
            return status;
        }

        // 2. Setup Binary Search Boundaries
        int best_span = span; // Track the best known SAT span
        int low = lower_bound; // Use our theoretical minimum
        int high = span - 1; // We already know 'span' is SAT
        bool timed_out = false;

        // 3. Binary Search Loop
        while (low <= high) {
            const int mid = low + (high - low) / 2;
            span = mid;

            sat_solver->reset();
            encode();

            // Calculate remaining time
            double remaining_time = SATSolver::NO_TIME_LIMIT;
            if (time_limit != SATSolver::NO_TIME_LIMIT) {
                remaining_time = time_limit - encoding_time - sat_solver->get_statistics()["total_solving_time"];
                // If we are already out of time before even calling solve
                if (remaining_time <= 0) {
                    timed_out = true;
                    break;
                }
            }

            // Solve with or without time limit
            if (remaining_time == SATSolver::NO_TIME_LIMIT) {
                result = sat_solver->solve();
            } else {
                result = sat_solver->solve({}, remaining_time);
            }

            // 4. Adjust boundaries based on result
            if (result == CaDiCaL::Status::SATISFIABLE) {
                best_span = mid; // We found a better span!
                high = mid - 1; // Try to find an even smaller one
            } else if (result == CaDiCaL::Status::UNSATISFIABLE) {
                low = mid + 1; // Span is too tight, need a larger one
            } else {
                // UNKNOWN or timeout. In binary search, a timeout on 'mid'
                // means we can't easily safely branch left or right.
                timed_out = true;
                break;
            }
        }

        // 5. Cleanup and Status
        span = best_span; // Ensure the class state reflects the optimal/best found

        // If we finished the while loop without timing out, we have mathematically
        // proven the optimal span. Otherwise, we just return the best SAT found.
        status = timed_out ? SATSolver::SATISFIABLE : SATSolver::OPTIMAL;

        return status;
    }

    SATSolver::SolverStatus BMCPSolver::optimal_solving_incremental(const double time_limit,
                                                                    const std::string &variable_for_incremental) {
        {
            int result{non_optimal_solving(time_limit)};

            if (result == SATSolver::UNKNOWN) {
                status = SATSolver::UNKNOWN;
                return status;
            }

            if (result == SATSolver::UNSATISFIABLE) {
                status = SATSolver::UNSATISFIABLE;
                return status;
            }

            if (!is_user_defined_upper_bound) {
                span--;
                encode();

                if (time_limit == SATSolver::NO_TIME_LIMIT) {
                    result = sat_solver->solve();
                } else {
                    const auto remaining_time = time_limit - encoding_time - sat_solver->get_statistics()[
                                                    "total_solving_time"];
                    result = sat_solver->solve({}, remaining_time);
                }

                if (result != SATSolver::SATISFIABLE) {
                    span++;
                }
            }

            while (result == SATSolver::SATISFIABLE && span > lower_bound) {
                add_assumption(variable_for_incremental);

                if (time_limit == SATSolver::NO_TIME_LIMIT) {
                    result = sat_solver->solve();
                    if (result == SATSolver::SATISFIABLE) {
                        span--;
                    }
                } else {
                    const auto remaining_time = time_limit - encoding_time - sat_solver->get_statistics()[
                                                    "total_solving_time"];
                    result = sat_solver->solve({}, remaining_time);

                    if (result == SATSolver::SATISFIABLE) {
                        span--;
                    }
                }
            }

            status = result != SATSolver::UNKNOWN ? SATSolver::OPTIMAL : SATSolver::SATISFIABLE;
            return status;
        }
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
} // BMCPSolver
