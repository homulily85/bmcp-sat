#include <iostream>

#include "bmcp_solver/BMCPSolver.h"
#include "utility/Graph.h"

int main() {
    // auto [g, node_weight] = Utility::read_bmcp_instance("../dataset/test.col");
    auto [g, node_weight] = Utility::read_bmcp_instance("../dataset/c21_1_d1.col");

    const auto s = BMCPSolver::BMCPSolver::create_solver(std::move(g), node_weight, BMCPSolver::Greater,
                                                         SATSolver::CADICAL, 533);
    s->solve(600, true);

    std::cout << s->get_span();

    for (const auto statistic = s->get_statistics(); const auto &[key, value]: statistic) {
        std::cout << key << ": " << value << std::endl;
    }

    return 0;
}
