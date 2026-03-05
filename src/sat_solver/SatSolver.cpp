//
// Created by homulily85 on 11/29/25.
//

#include "SatSolver.h"

std::unordered_map<std::string, double> SATSolver::SatSolver::get_statistics() const {
    auto stats = std::unordered_map<std::string, double>();
    stats["total_solving_time"] = time_accum;
    stats["clauses"] = number_of_clauses;
    stats["variables"] = number_of_variables;
    return stats;
}
