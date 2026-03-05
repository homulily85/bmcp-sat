//
// Created by homulily85 on 1/13/26.
//

#include "Cadical.h"

#include <condition_variable>
#include <fstream>
#include <iostream>
#include <memory>

#include <unistd.h>

#define DUP dup
#define DUP2 dup2
#define FILENO fileno
#define UNLINK unlink

static std::mutex stdout_capture_mutex;

void SATSolver::Cadical::capture_and_accumulate_stats() {
    std::lock_guard lock(stdout_capture_mutex);

    auto temp_filename = "cadical_stats_capture.tmp";

    fflush(stdout);

    int original_stdout_fd = DUP(FILENO(stdout));

    if (freopen(temp_filename, "w", stdout) == nullptr) {
        close(original_stdout_fd);
        return;
    }

    solver->statistics();

    fflush(stdout);
    DUP2(original_stdout_fd, FILENO(stdout));

    close(original_stdout_fd);

    std::ifstream infile(temp_filename);
    std::string line;
    while (std::getline(infile, line)) {
        if (line.empty() || line[0] != 'c') continue;

        std::stringstream ss(line);
        std::string token;
        std::vector<std::string> tokens;
        while (ss >> token) {
            tokens.push_back(token);
        }

        if (tokens.size() < 3) continue;

        for (size_t i = 1; i < tokens.size() - 1; ++i) {
            if (tokens[i].back() == ':') {
                std::string key = tokens[i];
                key.pop_back(); // Remove ':'

                try {
                    double value = std::stod(tokens[i + 1]);

                    stats_accum[key] += value;
                } catch (...) {
                }
                break;
            }
        }
    }
    infile.close();

    UNLINK(temp_filename);
}

int SATSolver::Cadical::create_new_variable() {
    number_of_variables++;

    return solver->declare_one_more_variable();
}

void SATSolver::Cadical::add_clause(const std::vector<int> &clause) {
    number_of_clauses++;
    solver->clause(clause);
}

void SATSolver::Cadical::add_clause(const int l) {
    number_of_clauses++;
    solver->clause(l);
}

void SATSolver::Cadical::add_clause(const int l1, const int l2) {
    number_of_clauses++;
    if (l1 < l2) {
        solver->clause(l1, l2);
    } else {
        solver->clause(l2, l1);
    }
}

void SATSolver::Cadical::add_clause(const int l1, const int l2, const int l3) {
    number_of_clauses++;
    const int x = std::min({l1, l2, l3});
    const int z = std::max({l1, l2, l3});
    const int y = l1 + l2 + l3 - x - z;
    solver->clause(x, y, z);
}

void SATSolver::Cadical::add_clause(const int l1, const int l2, const int l3, const int l4) {
    number_of_clauses++;
    solver->clause(l1, l2, l3, l4);
}

int SATSolver::Cadical::solve(const std::vector<int> &assumptions, const double time_limit) {
    if (time_limit != NO_TIME_LIMIT && time_limit < 0.0) {
        status = UNKNOWN;
        return status;
    }

    if (!assumptions.empty()) {
        for (const auto assumption: assumptions) {
            solver->assume(assumption);
        }
    }

    const auto start_time = std::chrono::high_resolution_clock::now();

    if (time_limit == NO_TIME_LIMIT) {
        status = solver->solve();
        capture_and_accumulate_stats();
    } else {
        AtomicTerminator terminator;
        solver->connect_terminator(&terminator);

        std::mutex mtx;
        std::condition_variable cv;
        bool finished = false;

        std::thread timer_thread([&]() {
            std::unique_lock lk(mtx);
            if (!cv.wait_for(lk, std::chrono::duration<double>(time_limit), [&] { return finished; })) {
                terminator.force_terminate.store(true, std::memory_order_relaxed);
            }
        });

        status = solver->solve();

        capture_and_accumulate_stats();

        {
            std::lock_guard lk(mtx);
            finished = true;
        }
        cv.notify_one();

        if (timer_thread.joinable()) {
            timer_thread.join();
        }

        solver->disconnect_terminator();
    }

    time_accum += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - start_time).count();

    return status;
}

void SATSolver::Cadical::reset() {
    number_of_clauses = 0;
    number_of_variables = 0;
    solver = std::make_unique<CaDiCaL::Solver>();
}

std::unordered_map<std::string, double> SATSolver::Cadical::get_statistics() const {
    auto final_stats = stats_accum;

    final_stats["total_solving_time"] = time_accum;
    final_stats["clauses"] = number_of_clauses;
    final_stats["variables"] = number_of_variables;

    return std::move(final_stats);
}
