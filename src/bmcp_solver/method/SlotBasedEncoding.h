#ifndef BMCP_ONEVARIABLEMETHOD_H
#define BMCP_ONEVARIABLEMETHOD_H

#include "bmcp_solver/BMCPSolver.h"

namespace BMCPSolver
{
class SlotBasedEncoding : public BMCPSolver
{
  protected:
    // x_{u,i,m} = 1 iff c(u)_i = m
    std::map<std::tuple<int, int, int>, int> x{};

    void create_variable() override;
    void encode() override;

    void exactly_one();
    void intra_vertex_distance();
    void inter_vertex_distance();

    void add_assumption(const std::string &variable_for_incremental) override;

  public:
    explicit SlotBasedEncoding(std::unique_ptr<Utility::Graph> graph, const std::vector<int> &node_weight,
                               const int upper_bound)
        : BMCPSolver(std::move(graph), node_weight, upper_bound)
    {
    }
};
} // namespace BMCPSolver

#endif