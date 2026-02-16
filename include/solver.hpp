#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  solver.hpp — MAC solver with dom/wdeg heuristic
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "common.hpp"
#include "propagators.hpp"
#include "timer.hpp"
#include <string>
#include <unordered_map>

namespace hyb {

// ═══════════════════════════════════════════════════════════════════════════════
//  Solver result
// ═══════════════════════════════════════════════════════════════════════════════
struct SolverResult {
    enum Status { SAT, UNSAT, TIMEOUT, ERROR };

    Status status             = UNSAT;
    double total_time         = 0.0;
    double propagation_time   = 0.0;
    double search_time        = 0.0;
    uint64_t nodes            = 0;
    uint64_t backtracks       = 0;
    PropagatorMetrics metrics;
    std::string error_msg;
    std::unordered_map<std::string, int> solution;  // only if SAT

    std::string status_string() const;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Solver — Backtracking + MAC (Maintaining Arc Consistency)
// ═══════════════════════════════════════════════════════════════════════════════
class Solver {
public:
    Solver(CSPInstance& csp, AlgorithmType algo, double timeout_sec = 100.0);

    SolverResult solve();

private:
    CSPInstance& csp_;
    AlgorithmType algo_type_;
    std::unique_ptr<Propagator> prop_;
    double timeout_sec_;
    Timer timer_;

    uint64_t nodes_     = 0;
    uint64_t backtracks_= 0;
    double prop_time_   = 0.0;
    bool timed_out_     = false;

    // dom/wdeg variable ordering
    int select_variable(const std::vector<bool>& assigned);

    // Value ordering (HyperPat-aware)
    std::vector<int> order_values(int var_idx, int depth);

    // Recursive backtrack
    bool backtrack(std::unordered_map<std::string,int>& assignment,
                   std::vector<bool>& assigned,
                   int depth);
};

} // namespace hyb
