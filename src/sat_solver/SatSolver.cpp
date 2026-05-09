//
// Created by homulily85 on 11/29/25.
//

#include "SatSolver.h"
#include "card_encoder/clset.hh"
#include "card_encoder/seqcounter.hh"
#include <algorithm>

std::unordered_map<std::string, double> SATSolver::SatSolver::get_statistics() const {
    auto stats = std::unordered_map<std::string, double>();
    stats["total_solving_time"] = time_accum;
    stats["clauses"] = number_of_clauses;
    stats["variables"] = number_of_variables;
    return stats;
}

void SATSolver::SatSolver::encode_equals_k(const std::vector<int> &vars, int k) {
    auto clauseSet = ClauseSet();

    auto top_id = number_of_variables;

    seqcounter_encode_atmostN(top_id, clauseSet, const_cast<std::vector<int> &>(vars), k);

    for (int i = number_of_variables + 1; i <= top_id; i++) {
        create_new_variable();
    }

    auto &pb_clauses = clauseSet.get_clauses();

    size_t processed_count = 0;
    for (auto &clause: pb_clauses) {
        std::ranges::sort(clause);
        add_clause(clause);

        processed_count++;
    }

    seqcounter_encode_atleastN(top_id, clauseSet, const_cast<std::vector<int> &>(vars), k);

    for (int i = number_of_variables + 1; i <= top_id; i++) {
        create_new_variable();
    }

    auto &all_clauses = clauseSet.get_clauses();
    for (size_t i = processed_count; i < all_clauses.size(); ++i) {
        auto &clause = all_clauses[i];
        std::ranges::sort(clause);
        add_clause(clause);
    }
}
