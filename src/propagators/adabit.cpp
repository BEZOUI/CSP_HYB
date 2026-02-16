// ═══════════════════════════════════════════════════════════════════════════════
//  adabit.cpp — AdaBit: Adaptive Bitwise Propagator
//  Features: Quad-Watched Literals, Domain Mask Caching, Dynamic Density
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"
#include <algorithm>
#include <numeric>

namespace hyb {

AdaBitPropagator::AdaBitPropagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);
    domain_versions_.assign(csp.num_variables(), 0);

    size_t nc = csp.num_constraints();
    table_.resize(nc);
    masks_.resize(nc);
    residues_.resize(nc);
    use_residues_.resize(nc);
    watched_positions_.resize(nc);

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

        // Dynamic density: use residues for sparse constraints
        size_t domain_prod = 1;
        for (int vi : c.scope) {
            domain_prod *= csp.variables[vi].initial_domain.size();
            if (domain_prod > 10000000) break;
        }
        use_residues_[ci] = (nt < domain_prod * 0.15);

        // Build residues (single-bit seeds)
        residues_[ci].resize(c.arity);
        if (use_residues_[ci]) {
            for (int k = 0; k < c.arity; ++k) {
                for (auto& [val, mask] : masks_[ci][k]) {
                    residues_[ci][k][val] = mask; // full mask as residue
                }
            }
        }

        // Quad-Watched Literals: watch the most constrained positions
        std::vector<int> sorted_pos(c.arity);
        std::iota(sorted_pos.begin(), sorted_pos.end(), 0);
        std::sort(sorted_pos.begin(), sorted_pos.end(), [&](int a, int b) {
            return masks_[ci][a].size() < masks_[ci][b].size();
        });
        int nw = std::min(c.arity, (c.arity >= 4) ? 4 : 2);
        watched_positions_[ci].assign(sorted_pos.begin(), sorted_pos.begin() + nw);
    }
}

bool AdaBitPropagator::propagate() {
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

        // ── Step 1: Watched Literals Quick Check ──────────────────────────────
        bool possible = true;
        for (int w_idx : watched_positions_[ci]) {
            auto& var = csp_.variables[c.scope[w_idx]];
            uint64_t ck = cache_key(ci, w_idx);
            auto cit = domain_cache_.find(ck);
            int ver = domain_versions_[c.scope[w_idx]];

            DynBitset mask_acc(curr.size(), false);
            if (cit != domain_cache_.end() && cit->second.version == ver) {
                mask_acc = cit->second.mask;
                ++metrics_.cache_hits;
            } else {
                ++metrics_.cache_misses;
                for (int val : var.domain) {
                    auto it = masks_[ci][w_idx].find(val);
                    if (it != masks_[ci][w_idx].end())
                        mask_acc |= it->second;
                }
                domain_cache_[ck] = {ver, mask_acc};
            }

            ++metrics_.bitwise_ops;
            if (!curr.intersects(mask_acc)) {
                possible = false;
                ++metrics_.watched_literal_hits;
                break;
            }
        }

        if (!possible) {
            constraint_weights_[ci] += 1.0;
            return false;
        }

        // ── Step 2: Full Intersection with Caching ────────────────────────────
        DynBitset new_table = curr;
        for (int k = 0; k < c.arity; ++k) {
            auto& var = csp_.variables[c.scope[k]];
            uint64_t ck = cache_key(ci, k);
            auto cit = domain_cache_.find(ck);
            int ver = domain_versions_[c.scope[k]];

            DynBitset mask_acc(curr.size(), false);
            if (cit != domain_cache_.end() && cit->second.version == ver) {
                mask_acc = cit->second.mask;
            } else {
                for (int val : var.domain) {
                    auto it = masks_[ci][k].find(val);
                    if (it != masks_[ci][k].end())
                        mask_acc |= it->second;
                }
                domain_cache_[ck] = {ver, mask_acc};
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

            // ── Step 3: Filtering ─────────────────────────────────────────────
            for (int k = 0; k < c.arity; ++k) {
                auto& var = csp_.variables[c.scope[k]];
                std::vector<int> to_remove;

                if (use_residues_[ci]) {
                    for (int val : var.domain) {
                        auto rit = residues_[ci][k].find(val);
                        if (rit != residues_[ci][k].end() && curr.intersects(rit->second))
                            continue;

                        auto mit = masks_[ci][k].find(val);
                        if (mit == masks_[ci][k].end()) {
                            to_remove.push_back(val);
                            continue;
                        }
                        ++metrics_.bitwise_ops;
                        DynBitset intersection = curr & mit->second;
                        if (!intersection.is_zero()) {
                            residues_[ci][k][val] = intersection;
                            ++metrics_.residue_updates;
                        } else {
                            to_remove.push_back(val);
                        }
                    }
                } else {
                    for (int val : var.domain) {
                        ++metrics_.bitwise_ops;
                        auto mit = masks_[ci][k].find(val);
                        if (mit == masks_[ci][k].end() || !curr.intersects(mit->second))
                            to_remove.push_back(val);
                    }
                }

                if (!to_remove.empty()) {
                    ++metrics_.revisions;
                    metrics_.domain_reductions += to_remove.size();
                    for (int v : to_remove) var.domain.erase(v);
                    domain_versions_[c.scope[k]]++;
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

void AdaBitPropagator::save_state() {
    saved_table_ = table_;
}

void AdaBitPropagator::restore_state() {
    table_ = saved_table_;
    domain_cache_.clear();  // Critical: prevent stale cache → wrong UNSAT
}

} // namespace hyb
