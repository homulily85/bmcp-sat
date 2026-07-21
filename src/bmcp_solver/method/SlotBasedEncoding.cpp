#include "SlotBasedEncoding.h"
#include <algorithm>
#include <vector>

namespace BMCPSolver
{

void SlotBasedEncoding::create_variable()
{
    const auto start_time = std::chrono::high_resolution_clock::now();
    x.clear();
    color_value_lower_bound.clear();
    color_value_upper_bound.clear();

    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        for (int i = 0; i < node_weight[u]; i++)
        {
            color_value_lower_bound[std::make_tuple(u, i)] = 1 + i * graph->get_weight(u, u);
            color_value_upper_bound[std::make_tuple(u, i)] = span - (node_weight[u] - 1 - i) * graph->get_weight(u, u);

            if (color_value_lower_bound[std::make_tuple(u, i)] > color_value_upper_bound[std::make_tuple(u, i)])
            {
                is_preprocessing_failed = true;
                return;
            }
        }
    }

    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        for (int i = 0; i < node_weight[u]; i++)
        {
            for (int m = color_value_lower_bound[std::make_tuple(u, i)];
                 m <= color_value_upper_bound[std::make_tuple(u, i)]; m++)
            {
                x[std::make_tuple(u, i, m)] = sat_solver->create_new_variable();
            }
        }
    }

    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}

void SlotBasedEncoding::encode()
{
    const auto start_time = std::chrono::high_resolution_clock::now();
    create_variable();

    if (is_preprocessing_failed)
    {
        const auto dummy_var = sat_solver->create_new_variable();
        sat_solver->add_clause(-dummy_var);
        sat_solver->add_clause(dummy_var);
        return;
    }

    exactly_one();
    intra_vertex_distance();
    inter_vertex_distance();

    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}

void SlotBasedEncoding::exactly_one()
{
    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        for (int i = 0; i < node_weight[u]; i++)
        {
            std::vector<int> vars;
            const int lb = color_value_lower_bound[std::make_tuple(u, i)];
            const int ub = color_value_upper_bound[std::make_tuple(u, i)];

            for (int m = lb; m <= ub; m++)
            {
                vars.push_back(x[std::make_tuple(u, i, m)]);
            }

            sat_solver->encode_equals_k(vars, 1);
        }
    }
}

void SlotBasedEncoding::intra_vertex_distance()
{
    for (int u = 0; u < graph->get_number_of_nodes(); u++)
    {
        int d_uu = graph->get_weight(u, u);
        for (int i = 0; i < node_weight[u] - 1; i++)
        {
            int lb_i = color_value_lower_bound[std::make_tuple(u, i)];
            int ub_i = color_value_upper_bound[std::make_tuple(u, i)];
            int lb_next = color_value_lower_bound[std::make_tuple(u, i + 1)];
            int ub_next = color_value_upper_bound[std::make_tuple(u, i + 1)];

            for (int m = lb_i; m <= ub_i; m++)
            {
                int limit = std::min(ub_next, m + d_uu - 1);
                for (int m_prime = lb_next; m_prime <= limit; m_prime++)
                {
                    sat_solver->add_clause(-x[std::make_tuple(u, i, m)], -x[std::make_tuple(u, i + 1, m_prime)]);
                }
            }
        }
    }
}

void SlotBasedEncoding::inter_vertex_distance()
{
    for (auto e : graph->get_edges())
    {
        int u = std::get<0>(e);
        int v = std::get<1>(e);
        int d_uv = std::get<2>(e);

        if (u == v)
            continue;

        for (int i = 0; i < node_weight[u]; i++)
        {
            for (int j = 0; j < node_weight[v]; j++)
            {
                int lb_u = color_value_lower_bound[std::make_tuple(u, i)];
                int ub_u = color_value_upper_bound[std::make_tuple(u, i)];
                int lb_v = color_value_lower_bound[std::make_tuple(v, j)];
                int ub_v = color_value_upper_bound[std::make_tuple(v, j)];

                for (int m = lb_u; m <= ub_u; m++)
                {
                    int start_m_prime = std::max(lb_v, m - d_uv + 1);
                    int end_m_prime = std::min(ub_v, m + d_uv - 1);

                    for (int m_prime = start_m_prime; m_prime <= end_m_prime; m_prime++)
                    {
                        sat_solver->add_clause(-x[std::make_tuple(u, i, m)], -x[std::make_tuple(v, j, m_prime)]);
                    }
                }
            }
        }
    }
}

void SlotBasedEncoding::add_assumption(const std::string &variable_for_incremental)
{
    const auto start_time = std::chrono::high_resolution_clock::now();

    if (variable_for_incremental == "x")
    {
        for (int i = 0; i < graph->get_number_of_nodes(); i++)
        {
            for (int m = 0; m < node_weight[i]; m++)
            {
                if (span < color_value_lower_bound[std::make_tuple(i, m)])
                {
                    const auto dummy_var = sat_solver->create_new_variable();
                    sat_solver->add_clause(-dummy_var);
                    sat_solver->add_clause(dummy_var);
                }
                else if (span <= color_value_upper_bound[std::make_tuple(i, m)])
                {
                    sat_solver->add_clause(-x[std::make_tuple(i, m, span)]);
                }
            }
        }
    }
    else
    {
        throw std::runtime_error("Invalid variable for incremental in Slot-based encoding. Expected 'x'.");
    }

    encoding_time += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();
}
} // namespace BMCPSolver