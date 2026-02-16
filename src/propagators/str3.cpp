// ═══════════════════════════════════════════════════════════════════════════════
//  str3.cpp — STR3: Simple Tabular Reduction 3 with residues
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"
#include <algorithm>
#include <numeric>

namespace hyb {

STR3Propagator::STR3Propagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);

    size_t nc = csp.num_constraints();
    active_tuples_.resize(nc);
    local_supports_.resize(nc);
    residues_.resize(nc);

    for (size_t ci = 0; ci < nc; ++ci) {
        auto& c = csp.constraints[ci];
        int nt = static_cast<int>(c.tuples.size());
        int arity = c.arity;

        // All tuples initially active
        for (int i = 0; i < nt; ++i)
            active_tuples_[ci].insert(i);

        local_supports_[ci].resize(arity);
        residues_[ci].resize(arity);

        for (int t_idx = 0; t_idx < nt; ++t_idx) {
            auto& t = c.tuples[t_idx];
            for (int k = 0; k < arity; ++k) {
                int var_idx = c.scope[k];
                int val = t[k];
                uint64_t key = make_key(var_idx, val);
                kill_map_[key].emplace_back(static_cast<int>(ci), t_idx);
                local_supports_[ci][k][val].push_back(t_idx);
                if (residues_[ci][k].find(val) == residues_[ci][k].end())
                    residues_[ci][k][val] = 0;
            }
        }
    }
}

bool STR3Propagator::initial_propagate() {
    // Use STR2-style full scan for initial propagation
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
        auto& actives = active_tuples_[ci];
        int arity = c.arity;

        // Remove invalid tuples
        std::vector<int> to_remove;
        for (int t_idx : actives) {
            ++metrics_.support_checks;
            auto& t = c.tuples[t_idx];
            bool valid = true;
            for (int k = 0; k < arity; ++k) {
                if (csp_.variables[c.scope[k]].domain.find(t[k]) ==
                    csp_.variables[c.scope[k]].domain.end()) {
                    valid = false;
                    break;
                }
            }
            if (!valid) to_remove.push_back(t_idx);
        }
        for (int idx : to_remove) actives.erase(idx);

        if (actives.empty()) {
            constraint_weights_[ci] += 1.0;
            return false;
        }

        // Collect supports
        std::vector<std::unordered_set<int>> supports(arity);
        for (int t_idx : actives) {
            auto& t = c.tuples[t_idx];
            for (int k = 0; k < arity; ++k)
                supports[k].insert(t[k]);
        }

        bool changed = false;
        for (int k = 0; k < arity; ++k) {
            auto& var = csp_.variables[c.scope[k]];
            std::vector<int> prune;
            for (int v : var.domain)
                if (supports[k].find(v) == supports[k].end())
                    prune.push_back(v);
            if (!prune.empty()) {
                ++metrics_.revisions;
                metrics_.domain_reductions += prune.size();
                for (int v : prune) var.domain.erase(v);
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
    return true;
}

bool STR3Propagator::propagate() {
    // First call: use initial propagation
    if (metrics_.propagations == 0) {
        return initial_propagate();
    }

    ++metrics_.propagations;

    // Incremental propagation: identify removed values
    // This is called after variable assignment → detect domain changes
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
        auto& actives = active_tuples_[ci];
        int arity = c.arity;

        // Check and remove invalid tuples
        std::vector<int> to_remove;
        for (int t_idx : actives) {
            auto& t = c.tuples[t_idx];
            bool valid = true;
            for (int k = 0; k < arity; ++k) {
                if (csp_.variables[c.scope[k]].domain.count(t[k]) == 0) {
                    valid = false;
                    break;
                }
            }
            if (!valid) to_remove.push_back(t_idx);
        }
        for (int idx : to_remove) actives.erase(idx);

        if (actives.empty()) {
            constraint_weights_[ci] += 1.0;
            return false;
        }

        // Filter using residues
        bool changed = false;
        for (int k = 0; k < arity; ++k) {
            int var_idx = c.scope[k];
            auto& var = csp_.variables[var_idx];
            auto& sup_map = local_supports_[ci][k];
            auto& res_map = residues_[ci][k];

            std::vector<int> prune;
            for (int val : var.domain) {
                auto sit = sup_map.find(val);
                if (sit == sup_map.end()) {
                    prune.push_back(val);
                    continue;
                }
                auto& sups = sit->second;

                // Check residue first
                auto rit = res_map.find(val);
                int res_idx = (rit != res_map.end()) ? rit->second : 0;
                bool found = false;

                if (res_idx < static_cast<int>(sups.size()) &&
                    actives.count(sups[res_idx])) {
                    ++metrics_.cache_hits;
                    found = true;
                } else {
                    ++metrics_.cache_misses;
                    // Search forward
                    for (int i = res_idx + 1; i < static_cast<int>(sups.size()); ++i) {
                        if (actives.count(sups[i])) {
                            res_map[val] = i;
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        // Search backward
                        for (int i = 0; i < res_idx; ++i) {
                            if (actives.count(sups[i])) {
                                res_map[val] = i;
                                found = true;
                                break;
                            }
                        }
                    }
                }

                if (!found) prune.push_back(val);
            }

            if (!prune.empty()) {
                ++metrics_.revisions;
                metrics_.domain_reductions += prune.size();
                for (int v : prune) var.domain.erase(v);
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
    return true;
}

void STR3Propagator::save_state() {
    saved_active_ = active_tuples_;
}

void STR3Propagator::restore_state() {
    active_tuples_ = saved_active_;
}

} // namespace hyb
