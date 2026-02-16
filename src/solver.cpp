// ═══════════════════════════════════════════════════════════════════════════════
//  solver.cpp — MAC Solver with dom/wdeg heuristic
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "solver.hpp"
#include <algorithm>
#include <numeric>
#include <limits>
#include <iostream>

namespace hyb {

std::string SolverResult::status_string() const {
    switch (status) {
        case SAT:     return "SAT";
        case UNSAT:   return "UNSAT";
        case TIMEOUT: return "TIMEOUT";
        case ERROR:   return "ERROR";
    }
    return "UNKNOWN";
}

Solver::Solver(CSPInstance& csp, AlgorithmType algo, double timeout_sec)
    : csp_(csp), algo_type_(algo), timeout_sec_(timeout_sec)
{
    prop_ = create_propagator(algo, csp);
}

SolverResult Solver::solve() {
    SolverResult result;
    timer_.reset();

    try {
        // Initial propagation
        Timer ptimer;
        bool feasible = prop_->propagate();
        prop_time_ += ptimer.elapsed_seconds();

        if (!feasible) {
            result.status = SolverResult::UNSAT;
            result.total_time = timer_.elapsed_seconds();
            result.propagation_time = prop_time_;
            result.metrics = prop_->metrics();
            result.metrics.compute_cache_rate();
            return result;
        }

        // Check timeout
        if (timer_.elapsed_seconds() > timeout_sec_) {
            result.status = SolverResult::TIMEOUT;
            result.total_time = timer_.elapsed_seconds();
            result.metrics = prop_->metrics();
            result.metrics.compute_cache_rate();
            return result;
        }

        // Backtracking search
        std::unordered_map<std::string, int> assignment;
        std::vector<bool> assigned(csp_.num_variables(), false);

        Timer stimer;
        bool found = backtrack(assignment, assigned, 0);
        double search_time = stimer.elapsed_seconds();

        result.total_time = timer_.elapsed_seconds();
        result.propagation_time = prop_time_;
        result.search_time = search_time;
        result.nodes = nodes_;
        result.backtracks = backtracks_;
        result.metrics = prop_->metrics();
        result.metrics.compute_cache_rate();

        if (timed_out_) {
            result.status = SolverResult::TIMEOUT;
        } else if (found) {
            result.status = SolverResult::SAT;
            result.solution = assignment;
        } else {
            result.status = SolverResult::UNSAT;
        }
    } catch (const std::exception& e) {
        result.status = SolverResult::ERROR;
        result.error_msg = e.what();
        result.total_time = timer_.elapsed_seconds();
    }

    return result;
}

int Solver::select_variable(const std::vector<bool>& assigned) {
    // dom/wdeg heuristic: minimize |D(x)| / wdeg(x)
    int best_var = -1;
    double best_score = std::numeric_limits<double>::max();
    auto& weights = prop_->weights();

    for (size_t vi = 0; vi < csp_.num_variables(); ++vi) {
        if (assigned[vi]) continue;
        auto& var = csp_.variables[vi];
        if (var.domain.empty()) return static_cast<int>(vi); // fail-first

        double wdeg = 0.0;
        for (int ci : csp_.var_to_constraints[vi]) {
            auto& c = csp_.constraints[ci];
            // Weight only if constraint has other unassigned variables
            bool has_other = false;
            for (int sv : c.scope) {
                if (sv != static_cast<int>(vi) && !assigned[sv]) {
                    has_other = true;
                    break;
                }
            }
            if (has_other) wdeg += weights[ci];
        }
        wdeg = std::max(1.0, wdeg);

        double score = static_cast<double>(var.domain.size()) / wdeg;
        if (score < best_score) {
            best_score = score;
            best_var = static_cast<int>(vi);
        }
    }
    return best_var;
}

std::vector<int> Solver::order_values(int var_idx, int depth) {
    auto& var = csp_.variables[var_idx];
    std::vector<int> vals(var.domain.begin(), var.domain.end());
    std::sort(vals.begin(), vals.end()); // default: lexicographic

    // HyperPat pattern-guided value ordering at shallow depths
    if (algo_type_ == AlgorithmType::HyperPat && depth < 100) {
        auto* hp = dynamic_cast<HyperPatPropagator*>(prop_.get());
        if (hp) {
            std::sort(vals.begin(), vals.end(), [&](int a, int b) {
                return hp->get_value_score(var_idx, a) >
                       hp->get_value_score(var_idx, b);
            });
        }
    }
    return vals;
}

bool Solver::backtrack(std::unordered_map<std::string, int>& assignment,
                       std::vector<bool>& assigned,
                       int depth) {
    // Check if all assigned
    bool all_assigned = true;
    for (size_t i = 0; i < csp_.num_variables(); ++i) {
        if (!assigned[i]) { all_assigned = false; break; }
    }
    if (all_assigned) return true;

    // Timeout check
    if (timer_.elapsed_seconds() > timeout_sec_) {
        timed_out_ = true;
        return false;
    }

    ++nodes_;

    // Set search depth for HyperPat
    if (algo_type_ == AlgorithmType::HyperPat) {
        auto* hp = dynamic_cast<HyperPatPropagator*>(prop_.get());
        if (hp) hp->search_depth = depth;
    }

    int var_idx = select_variable(assigned);
    if (var_idx < 0) return false;

    auto& var = csp_.variables[var_idx];
    assigned[var_idx] = true;

    // Save state
    auto domain_state = csp_.clone_state();
    prop_->save_state();

    auto ordered_vals = order_values(var_idx, depth);

    for (int val : ordered_vals) {
        // Assign: reduce domain to singleton
        assignment[var.name] = val;
        var.domain.clear();
        var.domain.insert(val);

        // Propagate
        Timer ptimer;
        bool feasible = prop_->propagate();
        prop_time_ += ptimer.elapsed_seconds();

        if (feasible) {
            if (backtrack(assignment, assigned, depth + 1))
                return true;
        }

        ++backtracks_;
        assignment.erase(var.name);

        // Restore state
        csp_.restore_state(domain_state);
        prop_->restore_state();
    }

    assigned[var_idx] = false;
    return false;
}

} // namespace hyb
