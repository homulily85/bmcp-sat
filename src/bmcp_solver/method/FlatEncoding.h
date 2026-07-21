//
// Created by nguye on 7/22/2026.
//

#ifndef BMCP_FLATENCODING_H
#define BMCP_FLATENCODING_H

#include "bmcp_solver/BMCPSolver.h"

namespace BMCPSolver
{
class FlatEncoding : public BMCPSolver
{
  protected:
    // x_{u,m} = 1 iff m \in c(u)
    std::map<std::tuple<int, int>, int> x{};
    void create_variable() override;
    void encode() override;

    void cardinality();
    void intra_vertex_distance();
    void inter_vertex_distance();

    void add_assumption(const std::string &variable_for_incremental) override;

  public:
    explicit FlatEncoding(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                          const int upper_bound)
        : BMCPSolver(std::move(graph), node_weight, upper_bound)
    {
    }
};
} // namespace BMCPSolver

#endif // BMCP_FLATENCODING_H
