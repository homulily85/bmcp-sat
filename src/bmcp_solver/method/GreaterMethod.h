//
// Created by homulily85 on 3/4/26.
//

#ifndef BMCP_GREATERMETHOD_H
#define BMCP_GREATERMETHOD_H
#include "bmcp_solver/BMCPSolver.h"

namespace BMCPSolver {
    class GreaterMethod : public BMCPSolver {
    protected:
        // c(u)_i = m
        std::map<std::tuple<int, int, int>, int> x{};

        // c(u)_i >= m
        std::map<std::tuple<int, int, int>, int> y{};

        void create_variable() override;

        void encode() override;

        void symmetry_breaking();

        void x_y_linking();

        void y_linking();

        void limiting_x_value();

        void intra_vertex_distance();

        void inter_vertex_distance();

        void add_assumption(const std::string &variable_for_incremental) override;

    public:
        explicit GreaterMethod(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                               const SATSolver::SOLVER solver,
                               const int upper_bound)
            : BMCPSolver(std::move(graph), node_weight, solver, upper_bound) {
        }
    };
} // BMCPSolver

#endif //BMCP_GREATERMETHOD_H
