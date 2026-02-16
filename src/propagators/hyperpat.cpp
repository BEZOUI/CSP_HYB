// ═══════════════════════════════════════════════════════════════════════════════
//  hyperpat.cpp — HyperPat: Hyper-Pattern Propagator
//  Features: Inverse Pattern Indexing, Pattern Dominance, Adaptive Heuristic
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"
#include <algorithm>

namespace hyb {

HyperPatPropagator::HyperPatPropagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);

    size_t nc = csp.num_constraints();
    table_.resize(nc);
    masks_.resize(nc);
    patterns_.resize(nc);
    pattern_index_.resize(nc);

    for (size_t ci = 0; ci < nc; ++ci) {
        auto& c = csp.constraints[ci];
        size_t nt = c.tuples.size();

        table_[ci] = DynBitset(nt, true);

        // Build masks
        masks_[ci].resize(c.arity);
        for (size_t t_idx = 0; t_idx < nt; ++t_idx) {
            auto& t = c.tuples[t_idx];
            for (int k = 0; k < c.arity; ++k) {
                int val = t[k];
                if (masks_[ci][k].find(val) == masks_[ci][k].end())
                    masks_[ci][k][val] = DynBitset(nt, false);
                masks_[ci][k][val].set(t_idx);
            }
        }

        // ── Hyper-Pattern Discovery ──────────────────────────────────────────
        pattern_index_[ci].resize(c.arity);
        for (int k = 0; k < c.arity; ++k) {
            for (auto& [val, mask] : masks_[ci][k]) {
                size_t coverage = mask.popcount();
                if (coverage > nt / 10) {  // >10% coverage threshold
                    Pattern p;
                    p.mask = mask;
                    p.var_pos = k;
                    p.val = val;
                    p.coverage = coverage;
                    int pidx = static_cast<int>(patterns_[ci].size());
                    patterns_[ci].push_back(std::move(p));
                    pattern_index_[ci][k][val].push_back(pidx);
                    ++metrics_.pattern_count;
                }
            }
        }
    }
}

double HyperPatPropagator::get_value_score(int var_idx, int val) const {
    if (search_depth > 100) return 0.0;

    double score = 0.0;
    for (int ci : csp_.var_to_constraints[var_idx]) {
        auto& c = csp_.constraints[ci];
        // Find position of var in scope
        for (int k = 0; k < c.arity; ++k) {
            if (c.scope[k] == var_idx) {
                auto it = pattern_index_[ci][k].find(val);
                if (it != pattern_index_[ci][k].end()) {
                    for (int pidx : it->second)
                        score += patterns_[ci][pidx].coverage;
                }
                break;
            }
        }
    }
    return score;
}

bool HyperPatPropagator::propagate() {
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

        // Phase 1: Intersect all domain masks
        DynBitset new_table = curr;
        for (int k = 0; k < c.arity; ++k) {
            auto& var = csp_.variables[c.scope[k]];
            DynBitset mask_acc(curr.size(), false);
            for (int val : var.domain) {
                auto it = masks_[ci][k].find(val);
                if (it != masks_[ci][k].end())
                    mask_acc |= it->second;
            }
            new_table &= mask_acc;
            ++metrics_.bitwise_ops;
            if (new_table.is_zero()) {
                constraint_weights_[ci] += 1.0;
                return false;
            }
        }

        if (new_table != curr) {
            table_[ci] = new_table;
            curr = new_table;
            bool changed = false;

            // ── Pattern Dominance (Subsumption) ──────────────────────────────
            std::vector<std::unordered_set<int>> valid_values(c.arity);
            size_t check_limit = std::min(patterns_[ci].size(), size_t(32));

            for (size_t i = 0; i < check_limit; ++i) {
                auto& p = patterns_[ci][i];
                // If pattern mask is entirely contained in current table
                DynBitset inter = p.mask & curr;
                if (inter == p.mask) {
                    ++metrics_.cache_hits;
                    ++metrics_.pattern_hits;
                    valid_values[p.var_pos].insert(p.val);
                } else {
                    ++metrics_.bitwise_ops;
                }
            }

            // Phase 2: Filter with pattern shortcut
            for (int k = 0; k < c.arity; ++k) {
                auto& var = csp_.variables[c.scope[k]];
                auto& known = valid_values[k];

                std::vector<int> to_remove;
                for (int val : var.domain) {
                    if (known.count(val)) continue;  // Pattern guarantees support
                    ++metrics_.bitwise_ops;
                    auto it = masks_[ci][k].find(val);
                    if (it == masks_[ci][k].end() || !curr.intersects(it->second))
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

void HyperPatPropagator::save_state() {
    saved_table_ = table_;
}

void HyperPatPropagator::restore_state() {
    table_ = saved_table_;
}

} // namespace hyb
