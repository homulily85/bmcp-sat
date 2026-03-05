//
// Created by homulily85 on 3/4/26.
//

#ifndef BMCP_GRAPH_H
#define BMCP_GRAPH_H
#include <string>
#include <vector>

#include "sat_solver/SatSolver.h"

namespace Utility {
    class Graph {
    private:
        std::vector<std::tuple<int, int, int> > edges_list{};
        std::vector<std::vector<int> > matrix{};
        int n{};

    public:
        explicit Graph(const int n)
            : edges_list(std::vector<std::tuple<int, int, int> >()), matrix(std::vector(n, std::vector<int>(n))),
              n(n) {
        }

        void add_edge(int i, int j, int w);

        [[nodiscard]] const std::vector<std::tuple<int, int, int> > &get_edges() const;

        [[nodiscard]] int get_weight(int i, int j) const;

        [[nodiscard]] int get_number_of_nodes() const;

        [[nodiscard]] int get_number_of_edges() const;

        [[nodiscard]] int get_highest_degree_vertex() const;

        [[nodiscard]] int get_degree(int node) const;

        [[nodiscard]] std::vector<int> get_neighbors(int node) const;
    };

    std::pair<std::unique_ptr<Graph>, std::vector<int> > read_bmcp_instance(const std::string &file_path);
} // Utility

#endif //BMCP_GRAPH_H
