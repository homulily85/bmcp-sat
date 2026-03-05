//
// Created by homulily85 on 3/4/26.
//

#include "Graph.h"

#include <fstream>
#include <memory>

void Utility::Graph::add_edge(const int i, const int j, const int w) {
    edges_list.emplace_back(i, j, w);
    matrix[i][j] = w;
    matrix[j][i] = w;
}

const std::vector<std::tuple<int, int, int> > &Utility::Graph::get_edges() const {
    return edges_list;
}

int Utility::Graph::get_weight(int i, int j) const {
    return matrix[i][j];
}

int Utility::Graph::get_number_of_nodes() const {
    return n;
}

int Utility::Graph::get_number_of_edges() const {
    return static_cast<int>(edges_list.size());
}

int Utility::Graph::get_highest_degree_vertex() const {
    if (n == 0) {
        return -1;
    }

    std::vector degrees(n, 0);

    for (const auto &edge: edges_list) {
        degrees[std::get<0>(edge)]++;
        degrees[std::get<1>(edge)]++;
    }

    int max_degree = -1;
    int max_vertex = -1;

    for (int i = 0; i < n; ++i) {
        if (degrees[i] > max_degree) {
            max_degree = degrees[i];
            max_vertex = i;
        }
    }

    return max_vertex;
}

int Utility::Graph::get_degree(const int node) const {
    if (node < 0 || node >= n) {
        throw std::out_of_range("Node index out of bounds");
    }

    int degree = 0;
    for (const int weight: matrix[node]) {
        if (weight != 0) {
            degree++;
        }
    }

    return degree;
}

std::vector<int> Utility::Graph::get_neighbors(const int node) const {
    std::vector<int> neighbors;
    for (int j = 0; j < n; j++) {
        if (matrix[node][j] != 0) {
            neighbors.push_back(j);
        }
    }
    return neighbors;
}

std::pair<std::unique_ptr<Utility::Graph>, std::vector<int> >
Utility::read_bmcp_instance(const std::string &file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open file" + file_path);
    }

    std::unique_ptr<Graph> g;
    std::vector<int> node_weights;
    std::string line;

    while (std::getline(file, line)) {
        if (line.empty())
            continue;

        std::stringstream ss(line);
        char line_type;
        ss >> line_type;

        if (line_type == 'p') {
            std::string ignore;
            int num_nodes;
            ss >> ignore >> num_nodes;

            g = std::make_unique<Graph>(num_nodes);
            node_weights = std::vector<int>(num_nodes);
        } else if (line_type == 'e') {
            if (g == nullptr)
                continue;

            int u, v, w;
            ss >> u >> v >> w;

            g->add_edge(u - 1, v - 1, w);
        } else if (line_type == 'n') {
            if (g == nullptr)
                continue;

            int node_id, weight;
            ss >> node_id >> weight;

            node_weights[node_id - 1] = weight;
        }
    }

    file.close();

    return {std::move(g), std::move(node_weights)};
}
