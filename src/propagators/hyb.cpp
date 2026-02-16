// ═══════════════════════════════════════════════════════════════════════════════
//  hyb.cpp — HYB: Hybrid Constraint Propagation via Vectorization
//            and Adaptive Scheduling
//
//  Paper: Oualia, Bezoui, Amroun (2025)
//
//  Architecture:
//    Layer 1 (Data):     Vectorized bitset filtering with popcount support
//    Layer 2 (Control):  Activity-based priority scheduling
//    Feedback:           Pruning rates update activity scores A(c)
//
//  Algorithm 1 (Main Loop):
//    while Q not empty:
//      c = Q.pop_max_activity()
//      changed = VectorizedRevise(c)
//      if changed: A(c) += β * pruning_rate; schedule neighbors
//      else:       A(c) = α * A(c)      // decay
//
//  Algorithm 2 (VectorizedRevise):
//    Phase 1 — Invalidate: Vc &= OR(Sx,a for a in D(x)) for each x in scope(c)
//    Phase 2 — Prune: if popcount(Vc & Sx,a) == 0 → remove a from D(x)
//
//  Parameters: α=0.9, β=10.0, conflict_bonus=100.0
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"
#include <algorithm>
#include <cmath>

namespace hyb {

HYBPropagator::HYBPropagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);

    size_t nc = csp.num_constraints();
    table_.resize(nc);
    support_.resize(nc);
    support_count_.resize(nc);
    activity_.assign(nc, 1.0);
    in_queue_.assign(nc, false);

    for (size_t ci = 0; ci < nc; ++ci) {
        auto& c = csp.constraints[ci];
        size_t nt = c.tuples.size();

        // ── Data Layer: Build Vc and Sx,a ─────────────────────────────────────
        table_[ci] = DynBitset(nt, true);

        support_[ci].resize(c.arity);
        support_count_[ci].resize(c.arity);

        for (size_t t_idx = 0; t_idx < nt; ++t_idx) {
            auto& t = c.tuples[t_idx];
            for (int k = 0; k < c.arity; ++k) {
                int val = t[k];
                if (support_[ci][k].find(val) == support_[ci][k].end())
                    support_[ci][k][val] = DynBitset(nt, false);
                support_[ci][k][val].set(t_idx);
            }
        }

        // Initialize support counts
        for (int k = 0; k < c.arity; ++k) {
            for (auto& [val, mask] : support_[ci][k]) {
                support_count_[ci][k][val] = mask.popcount();
            }
        }
    }
}

bool HYBPropagator::vectorized_revise(int ci, bool& wipeout) {
    wipeout = false;
    auto& c = csp_.constraints[ci];
    DynBitset& Vc = table_[ci];
    DynBitset prev_Vc = Vc;

    // ── Phase 1: Invalidate tuples ────────────────────────────────────────────
    // Vc = Vc & OR(Sx,a for a in D(x)) for each x in scope(c)
    for (int k = 0; k < c.arity; ++k) {
        auto& var = csp_.variables[c.scope[k]];
        DynBitset domain_mask(Vc.size(), false);

        for (int val : var.domain) {
            auto it = support_[ci][k].find(val);
            if (it != support_[ci][k].end())
                domain_mask |= it->second;
        }
        metrics_.bitwise_ops += var.domain.size() + 1;

        Vc &= domain_mask;
        if (Vc.is_zero()) {
            wipeout = true;
            constraint_weights_[ci] += 1.0;
            return true;  // Changed (to empty)
        }
    }

    bool table_changed = (Vc != prev_Vc);

    // ── Phase 2: Prune unsupported values ─────────────────────────────────────
    bool any_pruned = false;
    size_t total_pruned = 0;

    for (int k = 0; k < c.arity; ++k) {
        auto& var = csp_.variables[c.scope[k]];
        std::vector<int> to_remove;

        for (int val : var.domain) {
            auto it = support_[ci][k].find(val);
            if (it == support_[ci][k].end()) {
                to_remove.push_back(val);
                continue;
            }

            // count = popcount(Vc & Sx,a)
            size_t count = Vc.and_popcount(it->second);
            ++metrics_.bitwise_ops;
            support_count_[ci][k][val] = count;

            if (count == 0)
                to_remove.push_back(val);
        }

        if (!to_remove.empty()) {
            ++metrics_.revisions;
            metrics_.domain_reductions += to_remove.size();
            total_pruned += to_remove.size();
            for (int v : to_remove) var.domain.erase(v);
            if (var.domain.empty()) {
                wipeout = true;
                constraint_weights_[ci] += 1.0;
                return true;
            }
            any_pruned = true;
        }
    }

    return table_changed || any_pruned;
}

void HYBPropagator::recompute_counts(int ci) {
    auto& c = csp_.constraints[ci];
    for (int k = 0; k < c.arity; ++k) {
        for (auto& [val, mask] : support_[ci][k]) {
            support_count_[ci][k][val] = table_[ci].and_popcount(mask);
        }
    }
}

bool HYBPropagator::propagate() {
    ++metrics_.propagations;

    // ── Control Layer: Initialize priority queue ──────────────────────────────
    // Clear and rebuild PQ
    while (!pq_.empty()) pq_.pop();
    std::fill(in_queue_.begin(), in_queue_.end(), false);

    for (size_t ci = 0; ci < csp_.num_constraints(); ++ci) {
        pq_.push({activity_[ci], static_cast<int>(ci)});
        in_queue_[ci] = true;
    }

    // ── Algorithm 1: Main Loop ────────────────────────────────────────────────
    while (!pq_.empty()) {
        auto [act, ci] = pq_.top();
        pq_.pop();

        if (!in_queue_[ci]) continue;  // stale entry
        in_queue_[ci] = false;
        ++metrics_.constraint_checks;

        // Count total domain size before revision
        auto& c = csp_.constraints[ci];
        size_t total_before = 0;
        for (int k = 0; k < c.arity; ++k)
            total_before += csp_.variables[c.scope[k]].domain.size();

        // ── VectorizedRevise (Algorithm 2) ────────────────────────────────────
        bool wipeout = false;
        bool changed = vectorized_revise(ci, wipeout);

        if (wipeout) {
            // Conflict bonus
            activity_[ci] += conflict_bonus;
            ++metrics_.activity_updates;
            return false;
        }

        if (changed) {
            // Compute pruning rate
            size_t total_after = 0;
            for (int k = 0; k < c.arity; ++k)
                total_after += csp_.variables[c.scope[k]].domain.size();

            double pruning_rate = 0.0;
            if (total_before > 0)
                pruning_rate = static_cast<double>(total_before - total_after) / total_before;

            // Update activity: A(c) = α * A(c) + β * pruning_rate
            activity_[ci] = alpha * activity_[ci] + beta * pruning_rate;
            ++metrics_.activity_updates;

            // Schedule affected neighbors
            for (int ni : neighbors_[ci]) {
                if (!in_queue_[ni]) {
                    in_queue_[ni] = true;
                    pq_.push({activity_[ni], ni});
                }
            }
        } else {
            // Decay: A(c) = α * A(c)
            activity_[ci] = alpha * activity_[ci];
            ++metrics_.schedule_skips;
        }
    }
    return true;
}

void HYBPropagator::save_state() {
    saved_table_ = table_;
}

void HYBPropagator::restore_state() {
    table_ = saved_table_;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Propagator infrastructure shared code
// ═══════════════════════════════════════════════════════════════════════════════

void Propagator::build_neighbors() {
    size_t nc = csp_.num_constraints();
    neighbors_.resize(nc);
    for (size_t i = 0; i < nc; ++i) {
        for (size_t j = 0; j < nc; ++j) {
            if (i != j && csp_.constraints[i].shares_variable(csp_.constraints[j]))
                neighbors_[i].push_back(static_cast<int>(j));
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Factory
// ═══════════════════════════════════════════════════════════════════════════════

std::string algorithm_name(AlgorithmType t) {
    switch (t) {
        case AlgorithmType::STR2:         return "str2";
        case AlgorithmType::STR3:         return "str3";
        case AlgorithmType::CompactTable: return "compact_table";
        case AlgorithmType::AdaBit:       return "adabit";
        case AlgorithmType::HyperPat:     return "hyperpat";
        case AlgorithmType::HYB:          return "hyb";
    }
    return "unknown";
}

AlgorithmType algorithm_from_string(const std::string& s) {
    if (s == "str2")          return AlgorithmType::STR2;
    if (s == "str3")          return AlgorithmType::STR3;
    if (s == "compact_table") return AlgorithmType::CompactTable;
    if (s == "adabit")        return AlgorithmType::AdaBit;
    if (s == "hyperpat")      return AlgorithmType::HyperPat;
    if (s == "hyb")           return AlgorithmType::HYB;
    return AlgorithmType::STR2; // default
}

std::unique_ptr<Propagator> create_propagator(AlgorithmType type, CSPInstance& csp) {
    switch (type) {
        case AlgorithmType::STR2:         return std::make_unique<STR2Propagator>(csp);
        case AlgorithmType::STR3:         return std::make_unique<STR3Propagator>(csp);
        case AlgorithmType::CompactTable: return std::make_unique<CompactTablePropagator>(csp);
        case AlgorithmType::AdaBit:       return std::make_unique<AdaBitPropagator>(csp);
        case AlgorithmType::HyperPat:     return std::make_unique<HyperPatPropagator>(csp);
        case AlgorithmType::HYB:          return std::make_unique<HYBPropagator>(csp);
    }
    return std::make_unique<STR2Propagator>(csp);
}

} // namespace hyb
