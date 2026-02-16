// ═══════════════════════════════════════════════════════════════════════════════
//  compact_table.cpp — Compact-Table: bitset-based GAC propagator
//  (Demeulenaere, Pesant, Quimper, et al., 2016)
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"

namespace hyb {

CompactTablePropagator::CompactTablePropagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);

    size_t nc = csp.num_constraints();
    table_.resize(nc);
    masks_.resize(nc);

    for (size_t ci = 0; ci < nc; ++ci) {
        auto& c = csp.constraints[ci];
        size_t nt = c.tuples.size();

        // Initialize table with all bits set
        table_[ci] = DynBitset(nt, true);

        // Build masks: masks_[ci][k][val] = bitset of tuples supporting (x_k = val)
        masks_[ci].resize(c.arity);
        for (size_t t_idx = 0; t_idx < nt; ++t_idx) {
            auto& t = c.tuples[t_idx];
            for (int k = 0; k < c.arity; ++k) {
                int val = t[k];
                auto& m = masks_[ci][k];
                if (m.find(val) == m.end())
                    m[val] = DynBitset(nt, false);
                m[val].set(t_idx);
            }
        }
    }
}

bool CompactTablePropagator::propagate() {
    ++metrics_.propagations;

    std::deque<int> queue;
    std::vector<bool> in_queue(csp_.num_constraints(), false);
    for (size_t i = 0; i < csp_.num_constraints(); ++i) {
        queue.push_back(static_cast<int>(i));
        in_queue[i] = true;
    }

    while (!queue.empty()) {
        int ci = queue.front();
        queue.pop_front();
        in_queue[ci] = false;
        ++metrics_.constraint_checks;

        auto& c = csp_.constraints[ci];
        DynBitset curr = table_[ci];

        // Phase 1: Intersect with domain masks
        for (int k = 0; k < c.arity; ++k) {
            auto& var = csp_.variables[c.scope[k]];
            auto& m = masks_[ci][k];

            DynBitset domain_mask(curr.size(), false);
            for (int val : var.domain) {
                auto it = m.find(val);
                if (it != m.end())
                    domain_mask |= it->second;
            }
            metrics_.bitwise_ops += var.domain.size();

            curr &= domain_mask;
            if (curr.is_zero()) {
                constraint_weights_[ci] += 1.0;
                return false;
            }
        }

        if (curr != table_[ci]) {
            table_[ci] = curr;

            // Phase 2: Filter unsupported values
            bool changed = false;
            for (int k = 0; k < c.arity; ++k) {
                auto& var = csp_.variables[c.scope[k]];
                auto& m = masks_[ci][k];

                std::vector<int> to_remove;
                for (int val : var.domain) {
                    ++metrics_.bitwise_ops;
                    auto it = m.find(val);
                    if (it == m.end() || !curr.intersects(it->second))
                        to_remove.push_back(val);
                }
                if (!to_remove.empty()) {
                    ++metrics_.revisions;
                    metrics_.domain_reductions += to_remove.size();
                    for (int v : to_remove) var.domain.erase(v);
                    if (var.domain.empty()) {
                        constraint_weights_[ci] += 1.0;
                        return false;
                    }
                    changed = true;
                }
            }

            if (changed) {
                for (int ni : neighbors_[ci]) {
                    if (!in_queue[ni]) {
                        queue.push_back(ni);
                        in_queue[ni] = true;
                    }
                }
            }
        }
    }
    return true;
}

void CompactTablePropagator::save_state() {
    saved_table_ = table_;
}

void CompactTablePropagator::restore_state() {
    table_ = saved_table_;
}

} // namespace hyb
