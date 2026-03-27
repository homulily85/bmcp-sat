//
// Created by homulily85 on 3/25/26.
//

#ifndef BMCP_STAIRCASEMETHOD_H
#define BMCP_STAIRCASEMETHOD_H
#include "bmcp_solver/BMCPSolver.h"

namespace BMCPSolver {
    class StaircaseMethod : public BMCPSolver {
    protected:
        // m \in c(u)
        std::map<std::tuple<int, int>, int> x{};

        std::map<std::tuple<int, int, int>, int> staircase_aux_vars{};

        std::map<std::tuple<int, int, int, int>, int> used_tuple;

        void create_variable() override;

        void encode() override;

        void limit_number_of_colors();

        void inter_vertex_distance();

        void symmetry_breaking();

        void add_assumption(const std::string &variable_for_incremental) override;

        int get_aux_var_for_staircase(int node, int start, int end);

        void encode_staircase_block(int node, int block_start, int block_end, int block_width);

        void encode_window(int node, int window_index, int n, int block_width);

        void glue_window(int node, int window_index, int n, int block_width);

        static std::vector<std::pair<int, int> > group_range(int n, int k);

        static std::vector<std::pair<int, int> > split_range_by_groups(int a, int b, int k);

        static int find_group_bound(int a, int b, int k, int r);

        std::vector<int>
        create_aux_var_for_groups_backward(int node, const std::vector<std::pair<int, int> > &group, int bound);

        std::vector<int>
        create_aux_var_for_groups_forward(int node, const std::vector<std::pair<int, int> > &group, int bound);

        std::vector<int> get_var_for_groups(int node, const std::vector<std::pair<int, int> > &group);

    public:
        explicit StaircaseMethod(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                                 const SATSolver::SOLVER solver,
                                 const int upper_bound)
            : BMCPSolver(std::move(graph), node_weight, solver, upper_bound) {
        }
    };
} // BMCPSolver

#endif //BMCP_STAIRCASEMETHOD_H
