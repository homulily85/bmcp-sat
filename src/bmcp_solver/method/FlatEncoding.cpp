//
// Created by nguye on 7/22/2026.
//

#include "FlatEncoding.h"
#include <algorithm>
#include <chrono>
#include <vector>

namespace BMCPSolver
{

void FlatEncoding::create_variable()
{
    const auto start_time = std::chrono::high_resolution_clock::now();
    x.clear();

    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        if (node_weight[u] > 0)
        {
            for (int m = 1; m <= upper_bound; m++)
            {
                x[std::make_tuple(u, m)] = sat_solver->create_new_variable();
            }
        }
    }

    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}

void FlatEncoding::encode()
{
    const auto start_time = std::chrono::high_resolution_clock::now();
    create_variable();
    cardinality();
    intra_vertex_distance();
    inter_vertex_distance();

    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        if (node_weight[u] > 0)
        {
            for (int m = span + 1; m <= upper_bound; m++)
            {
                sat_solver->add_clause({-x[std::make_tuple(u, m)]});
            }
        }
    }

    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}

void FlatEncoding::cardinality()
{
    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        int w_u = node_weight[u];
        if (w_u == 0)
            continue;

        std::vector<int> vars;
        for (int m = 1; m <= upper_bound; m++)
        {
            vars.push_back(x[std::make_tuple(u, m)]);
        }
        sat_solver->encode_equals_k(vars, w_u);
    }
}

void FlatEncoding::intra_vertex_distance()
{
    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        int d_uu = graph->get_weight(u, u);
        if (d_uu > 1 && node_weight[u] > 0)
        {
            for (int i = 1; i <= upper_bound; i++)
            {
                int limit = std::min(upper_bound, i + d_uu - 1);
                for (int j = i + 1; j <= limit; j++)
                {
                    sat_solver->add_clause({-x[std::make_tuple(u, i)], -x[std::make_tuple(u, j)]});
                }
            }
        }
    }
}

void FlatEncoding::inter_vertex_distance()
{
    for (const auto &e : graph->get_edges())
    {
        int u = std::get<0>(e);
        int v = std::get<1>(e);
        int d_uv = std::get<2>(e);

        if (u == v || d_uv == 0)
            continue;
        if (node_weight[u] == 0 || node_weight[v] == 0)
            continue;

        for (int i = 1; i <= upper_bound; i++)
        {
            int min_j = std::max(1, i - d_uv + 1);
            int max_j = std::min(upper_bound, i + d_uv - 1);
            for (int j = min_j; j <= max_j; j++)
            {
                sat_solver->add_clause({-x[std::make_tuple(u, i)], -x[std::make_tuple(v, j)]});
            }
        }
    }
}

void FlatEncoding::add_assumption(const std::string &variable_for_incremental)
{
    const auto start_time = std::chrono::high_resolution_clock::now();
    if (variable_for_incremental == "x")
    {
        for (int u = 0; u < graph->get_number_of_nodes(); u++)
        {
            if (node_weight[u] > 0)
            {
                sat_solver->add_clause({-x[std::make_tuple(u, span)]});
            }
        }
    }
    else
    {
        throw std::runtime_error("Invalid variable for incremental in Flat Encoding. Expected 'x'.");
    }
    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}
} // namespace BMCPSolver