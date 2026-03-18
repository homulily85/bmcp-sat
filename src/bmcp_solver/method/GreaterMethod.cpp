//
// Created by homulily85 on 3/4/26.
//

#include "GreaterMethod.h"

namespace BMCPSolver {
    void GreaterMethod::create_variable() {
        const auto start_time = std::chrono::high_resolution_clock::now();
        x.clear();
        y.clear();
        z.clear();
        color_value_lower_bound.clear();
        color_value_upper_bound.clear();

        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                color_value_lower_bound[std::make_tuple(u, i)] = 1 + i * graph->get_weight(u, u);
                color_value_upper_bound[std::make_tuple(u, i)] =
                        span - (node_weight[u] - 1 - i) * graph->get_weight(u, u);

                if (color_value_lower_bound[std::make_tuple(u, i)] > color_value_upper_bound[std::make_tuple(u, i)]) {
                    is_preprocessing_failed = true;
                    return;
                }
            }
        }

        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = color_value_lower_bound[std::make_tuple(u, i)];
                     m <= color_value_upper_bound[{std::make_tuple(u, i)}]; m++) {
                    x[std::make_tuple(u, i, m)] = sat_solver->create_new_variable();
                }
            }
        }

        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = color_value_lower_bound[std::make_tuple(u, i)];
                     m <= color_value_upper_bound[{std::make_tuple(u, i)}]; m++) {
                    y[std::make_tuple(u, i, m)] = sat_solver->create_new_variable();
                }
            }
        }

        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    z[std::make_tuple(u, i, v, j)] = sat_solver->create_new_variable();
                }
            }
        }
        encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
    }

    void GreaterMethod::encode() {
        const auto start_time = std::chrono::high_resolution_clock::now();
        create_variable();

        if (is_preprocessing_failed) {
            const auto dummy_var = sat_solver->create_new_variable();
            sat_solver->add_clause(-dummy_var);
            sat_solver->add_clause(dummy_var);
            return;
        }

        x_y_linking();
        y_linking();
        z_linking();
        intra_vertex_distance();
        inter_vertex_distance();
        limiting_x_value();

        encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
    }


    void GreaterMethod::x_y_linking() {
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = color_value_lower_bound[std::make_tuple(u, i)];
                     m <= color_value_upper_bound[{std::make_tuple(u, i)}] - 1; m++) {
                    sat_solver->add_clause(
                        x[std::make_tuple(u, i, m)], -y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m + 1)]
                    );
                    sat_solver->add_clause(-x[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m)]);
                    sat_solver->add_clause(-x[std::make_tuple(u, i, m)], -y[std::make_tuple(u, i, m + 1)]);
                }
            }
        }

        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                sat_solver->add_clause(-x[std::make_tuple(u, i, color_value_upper_bound[{std::make_tuple(u, i)}])],
                                       y[std::make_tuple(u, i, color_value_upper_bound[{std::make_tuple(u, i)}])]);
                sat_solver->add_clause(x[std::make_tuple(u, i, color_value_upper_bound[{std::make_tuple(u, i)}])],
                                       -y[std::make_tuple(u, i, color_value_upper_bound[{std::make_tuple(u, i)}])]);
            }
        }
    }

    void GreaterMethod::y_linking() {
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = color_value_lower_bound[{std::make_tuple(u, i)}] + 1; m <= color_value_upper_bound[{
                             std::make_tuple(u, i)
                         }]; m++) {
                    sat_solver->add_clause(-y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m - 1)]);
                }
            }
        }
    }

    void GreaterMethod::limiting_x_value() {
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                auto lb = color_value_lower_bound[std::make_tuple(u, i)];
                sat_solver->add_clause(y[std::make_tuple(u, i, lb)]);
            }
        }
    }

    void GreaterMethod::z_linking() {
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    sat_solver->add_clause(-z[std::make_tuple(u, i, v, j)], z[std::make_tuple(u, i + 1, v, j)]);
                }
            }
        }

        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 1; j < node_weight[v]; j++) {
                    sat_solver->add_clause(-z[std::make_tuple(u, i, v, j)], z[std::make_tuple(u, i, v, j - 1)]);
                }
            }
        }
    }

    void GreaterMethod::intra_vertex_distance() {
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int m = color_value_lower_bound[{std::make_tuple(u, i)}];
                     m <= color_value_upper_bound[{std::make_tuple(u, i)}]; m++) {
                    sat_solver->add_clause(
                        -y[std::make_tuple(u, i, m)],
                        y[std::make_tuple(u, i + 1, m + graph->get_weight(u, u))]
                    );
                }
            }
        }
    }

    void GreaterMethod::inter_vertex_distance() {
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = color_value_lower_bound[{std::make_tuple(v, j)}];
                         m <= color_value_upper_bound[{std::make_tuple(v, j)}]; m++) {
                        if (m + graph->get_weight(u, v) < color_value_lower_bound[{std::make_tuple(u, i)}]) {
                            continue;
                        }
                        if (m + graph->get_weight(u, v) <= color_value_upper_bound[{std::make_tuple(u, i)}]) {
                            sat_solver->add_clause(
                                -z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(v, j, m)],
                                y[std::make_tuple(u, i, m + graph->get_weight(u, v))]
                            );
                        } else {
                            sat_solver->add_clause(
                                -z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(v, j, m)]
                            );
                        }
                    }
                }
            }
        }

        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = color_value_lower_bound[{std::make_tuple(u, i)}];
                         m <= color_value_upper_bound[{std::make_tuple(u, i)}]; m++) {
                        if (m + graph->get_weight(u, v) < color_value_lower_bound[{std::make_tuple(v, j)}]) {
                            continue;
                        }
                        if (m + graph->get_weight(u, v) <= color_value_upper_bound[{std::make_tuple(v, j)}]) {
                            sat_solver->add_clause(
                                z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(u, i, m)],
                                y[std::make_tuple(v, j, m + graph->get_weight(u, v))]
                            );
                        } else {
                            sat_solver->add_clause(
                                z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(u, i, m)]
                            );
                        }
                    }
                }
            }
        }
    }

    void GreaterMethod::add_assumption(const std::string &variable_for_incremental) {
        const auto start_time = std::chrono::high_resolution_clock::now();
        if (variable_for_incremental == "y") {
            for (int i = 0; i < graph->get_number_of_nodes(); i++) {
                for (int m = 0; m < node_weight[i]; m++) {
                    if (span < color_value_lower_bound[{std::make_tuple(i, m)}]) {
                        const auto dummy_var = sat_solver->create_new_variable();
                        sat_solver->add_clause(-dummy_var);
                        sat_solver->add_clause(dummy_var);
                    } else if (span <= color_value_upper_bound[{std::make_tuple(i, m)}]) {
                        sat_solver->add_clause(-y[std::make_tuple(i, m, span)]);
                    }
                }
            }
        } else if (variable_for_incremental == "x") {
            for (int i = 0; i < graph->get_number_of_nodes(); i++) {
                for (int m = 0; m < node_weight[i]; m++) {
                    if (span < color_value_lower_bound[{std::make_tuple(i, m)}]) {
                        const auto dummy_var = sat_solver->create_new_variable();
                        sat_solver->add_clause(-dummy_var);
                        sat_solver->add_clause(dummy_var);
                    } else if (span <= color_value_upper_bound[{std::make_tuple(i, m)}]) {
                        sat_solver->add_clause(-x[std::make_tuple(i, m, span)]);
                    }
                }
            }
        } else {
            throw std::runtime_error("Invalid variable for incremental in Greater mMethod.");
        }
        encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
    }
}
