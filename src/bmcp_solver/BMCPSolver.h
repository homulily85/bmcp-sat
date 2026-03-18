//
// Created by homulily85 on 3/4/26.
//

#ifndef BMCP_BMCPSOLVER_H
#define BMCP_BMCPSOLVER_H
#include <map>
#include <memory>

#include "utility/Graph.h"

namespace BMCPSolver {
    enum SolvingMethod {
        GREATER
    };

    class BMCPSolver {
    protected:
        const std::unique_ptr<Utility::Graph> graph;
        const std::vector<int> node_weight;
        int lower_bound{};
        int upper_bound{};
        bool is_user_defined_upper_bound{true};
        std::unique_ptr<SATSolver::SatSolver> sat_solver;
        SATSolver::SOLVER solver_name;
        SATSolver::SolverStatus status{SATSolver::UNKNOWN};
        double encoding_time{};
        int span{};

        virtual void create_variable() =0;

        bool is_preprocessing_failed{false};

        virtual void encode() =0;

        std::map<std::tuple<int, int>, int> color_value_lower_bound{};

        std::map<std::tuple<int, int>, int> color_value_upper_bound{};

        // c(u)_i = m
        std::map<std::tuple<int, int, int>, int> x{};

        // c(u)_i >= m
        std::map<std::tuple<int, int, int>, int> y{};

        // c(u)_i >= c(v)_j
        std::map<std::tuple<int, int, int, int>, int> z{};

        void calculate_lower_bound();

        void calculate_upper_bound();

        explicit BMCPSolver(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                            SATSolver::SOLVER solver, int upper_bound);

    public:
        BMCPSolver(const BMCPSolver &other) = delete;

        void operator=(const BMCPSolver &) = delete;

        virtual ~BMCPSolver() = default;

        static std::unique_ptr<BMCPSolver> create_solver(std::unique_ptr<Utility::Graph> graph,
                                                         const std::vector<int> &node_weight,
                                                         SolvingMethod method = GREATER,
                                                         SATSolver::SOLVER solver = SATSolver::CADICAL,
                                                         int upper_bound = -1);

        SATSolver::SolverStatus non_optimal_solving(double time_limit);


        SATSolver::SolverStatus optimal_solving_non_incremental(double time_limit);

        virtual void add_assumption(const std::string &variable_for_incremental) =0;

        SATSolver::SolverStatus optimal_solving_incremental(double time_limit,
                                                            const std::string &variable_for_incremental);

        SATSolver::SolverStatus solve(double time_limit = SATSolver::NO_TIME_LIMIT, bool find_optimal = false,
                                      bool incremental = false,
                                      const std::string &variable_for_incremental = "y");

        [[nodiscard]] int get_span() const;

        [[nodiscard]] std::unordered_map<std::string, double> get_statistics() const;
    };
} // BMCPSolver

#endif //BMCP_BMCPSOLVER_H
