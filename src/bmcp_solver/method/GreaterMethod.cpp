//
// Created by homulily85 on 3/4/26.
//

#include "GreaterMethod.h"

namespace BMCPSolver {
    void GreaterMethod::create_variable() {
        x.clear();
        y.clear();
        z.clear();

        // $x_{u,i,m} \quad \forall u \in V, i \in [1, w(u)], m \in [1, k]$
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = 1; m <= span; m++) {
                    x[std::make_tuple(u, i, m)] = sat_solver->create_new_variable();
                }
            }
        }
        // $y_{u,i,m} \quad \forall u \in V, i \in [1, w(u)], m \in [1, k]$
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = 1; m <= span; m++) {
                    y[std::make_tuple(u, i, m)] = sat_solver->create_new_variable();
                }
            }
        }

        // $z_{u,i,v,j} = 1 \forall \{u,v\} \in E, i \in [1, w(u)], j \in [1, w(v)]$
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
    }

    void GreaterMethod::encode() {
        const auto start_time = std::chrono::high_resolution_clock::now();
        create_variable();

        x_y_linking();
        y_linking();
        limiting_x_value();
        z_linking();
        intra_vertex_distance();
        inter_vertex_distance();

        encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
    }

    void GreaterMethod::x_y_linking() {
        // x_{u,i,m} \leftrightarrow y_{u,i,m} \wedge \neg y_{u,i,m+1} \qquad \forall u \in V, i \in [1, w(u)], m \in [1, k-1]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = 1; m < span; m++) {
                    sat_solver->add_clause(
                        x[std::make_tuple(u, i, m)], -y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m + 1)]
                    );
                    // std::cout << "x[" << u << "," << i << "," << m << "]  -y[" << u << "," << i << "," << m << "]  y["
                    // << u << "," << i << "," << m + 1 << "]" << std::endl;
                    sat_solver->add_clause(-x[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m)]);
                    // std::cout << "-x[" << u << "," << i << "," << m << "]  y[" << u << "," << i << "," << m << "]" <<
                    // std::endl;
                    sat_solver->add_clause(-x[std::make_tuple(u, i, m)], -y[std::make_tuple(u, i, m + 1)]);
                    // std::cout << "-x[" << u << "," << i << "," << m << "]  -y[" << u << "," << i << "," << m + 1 << "]"
                    // << std::endl;
                }
            }
        }

        // x_{u,i,k} \leftrightarrow y_{u,i,k} \qquad \forall u \in V, i \in [1, w(u)]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                sat_solver->add_clause(-x[std::make_tuple(u, i, span)], y[std::make_tuple(u, i, span)]);
                // std::cout << "-x[" << u << "," << i << "," << span << "]  y[" << u << "," << i << "," << span << "]" <<
                // std::endl;
                sat_solver->add_clause(x[std::make_tuple(u, i, span)], -y[std::make_tuple(u, i, span)]);
                // std::cout << "x[" << u << "," << i << "," << span << "]  -y[" << u << "," << i << "," << span << "]" <<
                // std::endl;
            }
        }
    }

    void GreaterMethod::y_linking() {
        //  y_{u,i,m} \rightarrow y_{u,i,m-1} \qquad \forall u \in V, i \in [1, w(u)], m \in [2, k]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                for (int m = 2; m <= span; m++) {
                    sat_solver->add_clause(-y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i, m - 1)]);
                    // std::cout << "-y[" << u << "," << i << "," << m << "]  y[" << u << "," << i << "," << m - 1 << "]"
                    // << std::endl;
                }
            }
        }

        // y_{u,i,m} \rightarrow y_{u,i+1,m} \qquad \forall u \in V, i \in [1, w(u)-1], m \in [1, k]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int m = 1; m <= span; m++) {
                    sat_solver->add_clause(-y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i + 1, m)]);
                    // std::cout << "-y[" << u << "," << i << "," << m << "]  y[" << u << "," << i + 1 << "," << m << "]"
                    // << std::endl;
                }
            }
        }
    }

    void GreaterMethod::limiting_x_value() {
        // y_{u,i,1+(i-1)d_{u,u}} \qquad \forall u \in V, i \in [1, w(u)]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u]; i++) {
                if (int m = 1 + i * graph->get_weight(u, u); m <= span) {
                    sat_solver->add_clause(y[std::make_tuple(u, i, m)]);
                    // std::cout << "y[" << u << "," << i << "," << m << "]" << std::endl;
                } else {
                    // If 1 + (i-1)d_{u,u} > k, then we cannot assign a value to ith color of u, which means that the formula is unsatisfiable.
                    // We can add a clause that is always false to indicate this.
                    sat_solver->add_clause(-1);
                    sat_solver->add_clause(1);
                }
            }
        }

        // \neg y_{u,i,k+1-(w(u)-i)d_{u,u}} \qquad \forall u \in V, i \in [1, w(u) -1]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u] - 1; i++) {
                if (int m = span + 1 - (node_weight[u] - 1 - i) * graph->get_weight(u, u); m >= 1) {
                    sat_solver->add_clause(-y[std::make_tuple(u, i, m)]);
                    // std::cout << "-y[" << u << "," << i << "," << m << "]" << std::endl;
                } else {
                    // If k + 1 - (w(u)-i)d_{u,u} < 1, then we cannot assign a value to ith color of u, which means that the formula is unsatisfiable.
                    // We can add a clause that is always false to indicate this.
                    sat_solver->add_clause(-1);
                    sat_solver->add_clause(1);
                }
            }
        }
    }

    void GreaterMethod::z_linking() {
        // z_{u,i,v,j} \rightarrow z_{u,i+1,v,j} \qquad \forall \{u,v\} \in E, i \in [1, w(u)-1], j \in [1, w(v)]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    sat_solver->add_clause(-z[std::make_tuple(u, i, v, j)], z[std::make_tuple(u, i + 1, v, j)]);
                    // std::cout << "-z[" << u << "," << i << "," << v << "," << j << "]  z[" << u << "," << i + 1 << ","
                    // << v << "," << j << "]" << std::endl;
                }
            }
        }

        // z_{u,i,v,j} \rightarrow z_{u,i,v,j-1} \qquad \forall \{u,v\} \in E, i \in [1, w(u)], j \in [2, w(v)]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 1; j < node_weight[v]; j++) {
                    sat_solver->add_clause(-z[std::make_tuple(u, i, v, j)], z[std::make_tuple(u, i, v, j - 1)]);
                    // std::cout << "-z[" << u << "," << i << "," << v << "," << j << "]  z[" << u << "," << i << "," << v
                    // << "," << j - 1 << "]" << std::endl;
                }
            }
        }
    }

    void GreaterMethod::intra_vertex_distance() {
        // y_{u,i,m} \rightarrow y_{u,i+1,m+d_{u,u}} \qquad \forall u \in V, i \in [1, w(u)-1], m \in [1, k-d_{u,u}]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int m = 1; m <= span - graph->get_weight(u, u); m++) {
                    sat_solver->add_clause(
                        -y[std::make_tuple(u, i, m)], y[std::make_tuple(u, i + 1, m + graph->get_weight(u, u))]
                    );
                    // std::cout << "-y[" << u << "," << i << "," << m << "]  y[" << u << "," << i + 1 << "," << m +
                    // graph->get_weight(u, u) << "]" << std::endl;
                }
            }
        }

        // \neg y_{u,i,m} \qquad \forall u \in V, i \in [1, w(u)-1], m \in [k-d_{u,u}+1, k]
        for (int u = 0; u < graph->get_number_of_nodes(); u++) {
            for (int i = 0; i < node_weight[u] - 1; i++) {
                for (int m = span - graph->get_weight(u, u) + 1; m <= span; m++) {
                    sat_solver->add_clause(-y[std::make_tuple(u, i, m)]);
                    // std::cout << "-y[" << u << "," << i << "," << m << "]" << std::endl;
                }
            }
        }
    }

    void GreaterMethod::inter_vertex_distance() {
        // z_{u,i,v,j} \rightarrow (y_{v,j,m} \rightarrow y_{u,i,m+d_{u,v}}) \qquad \forall \{u,v\} \in E, i \in [1, w(u)], j \in [1, w(v)], m \in [1, k-d_{u,v}]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = 1; m <= span - graph->get_weight(u, v); m++) {
                        sat_solver->add_clause(
                            -z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(v, j, m)],
                            y[std::make_tuple(u, i, m + graph->get_weight(u, v))]
                        );
                        // std::cout << "-z[" << u << "," << i << "," << v << "," << j << "]  -y[" << v << "," << j << ","
                        // << m << "]  y[" << u << "," << i << "," << m + graph->get_weight(u, v) << "]" <<
                        // std::endl;
                    }
                }
            }
        }

        // z_{u,i,v,j} \rightarrow \neg y_{v,j,m} \qquad \forall \{u,v\} \in E, i \in [1, w(u)], j \in [1, w(v)], m \in [k-d_{u,v}+1, k]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = span - graph->get_weight(u, v) + 1; m <= span; m++) {
                        sat_solver->add_clause(
                            -z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(v, j, m)]
                        );
                        // std::cout << "-z[" << u << "," << i << "," << v << "," << j << "]  -y[" << v << "," << j << ","
                        // << m << "]" << std::endl;
                    }
                }
            }
        }

        // \neg z_{u,i,v,j} \rightarrow (y_{u,i,m} \rightarrow y_{v,j,m+d_{u,v}}) \qquad \forall \{u,v\} \in E, i \in [1, w(u)], j \in [1, w(v)], m \in [1, k-d_{u,v}]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = 1; m <= span - graph->get_weight(u, v); m++) {
                        sat_solver->add_clause(
                            z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(u, i, m)],
                            y[std::make_tuple(v, j, m + graph->get_weight(u, v))]
                        );
                        // std::cout << "z[" << u << "," << i << "," << v << "," << j << "]  -y[" << u << "," << i << ","
                        // << m << "]  y[" << v << "," << j << "," << m + graph->get_weight(u, v) << "]" <<
                        // std::endl;
                    }
                }
            }
        }

        // \neg z_{u,i,v,j} \rightarrow \neg y_{u,i,m} \qquad \forall \{u,v\} \in E, i \in [1, w(u)], j \in [1, w(v)], m \in [k-d_{u,v}+1, k]
        for (auto e: graph->get_edges()) {
            int u = std::get<0>(e);
            int v = std::get<1>(e);
            if (u == v) {
                continue;
            }
            for (int i = 0; i < node_weight[u]; i++) {
                for (int j = 0; j < node_weight[v]; j++) {
                    for (int m = span - graph->get_weight(u, v) + 1; m <= span; m++) {
                        sat_solver->add_clause(
                            z[std::make_tuple(u, i, v, j)], -y[std::make_tuple(u, i, m)]
                        );
                        // std::cout << "z[" << u << "," << i << "," << v << "," << j << "]  -y[" << u << "," << i << ","
                        // << m << "]" << std::endl;
                    }
                }
            }
        }
    }

    void GreaterMethod::add_assumption(const std::string &variable_for_incremental) {
        if (variable_for_incremental == "y") {
            for (int i = 0; i < graph->get_number_of_nodes(); i++) {
                for (int m = 0; m < node_weight[i]; m++) {
                    sat_solver->add_clause(-y[{i, m, span}]);
                }
            }
        } else if (variable_for_incremental == "x") {
            for (int i = 0; i < graph->get_number_of_nodes(); i++) {
                for (int m = 0; m < node_weight[i]; m++) {
                    sat_solver->add_clause(-x[{i, m, span}]);
                }
            }
        } else {
            throw std::runtime_error("Invalid variable for incremental in Greater mMethod.");
        }
    }
}
