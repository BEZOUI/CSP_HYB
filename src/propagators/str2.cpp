// ═══════════════════════════════════════════════════════════════════════════════
//  str2.cpp — STR2: Simple Tabular Reduction 2 (Lecoutre 2011)
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "propagators.hpp"
#include <algorithm>
#include <numeric>

namespace hyb {

STR2Propagator::STR2Propagator(CSPInstance& csp) : Propagator(csp) {
    build_neighbors();
    constraint_weights_.assign(csp.num_constraints(), 1.0);

    ctr_data_.resize(csp.num_constraints());
    for (size_t ci = 0; ci < csp.num_constraints(); ++ci) {
        auto& c = csp.constraints[ci];
        auto& d = ctr_data_[ci];
        d.limit = static_cast<int>(c.tuples.size());
        d.position.resize(d.limit);
        std::iota(d.position.begin(), d.position.end(), 0);
    }
}

bool STR2Propagator::propagate() {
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
        auto& d = ctr_data_[ci];
        auto& pos = d.position;
        int& limit = d.limit;
        int arity = c.arity;

        // Remove invalid tuples
        int curr = 0;
        while (curr < limit) {
            auto& t = c.tuples[pos[curr]];
            ++metrics_.support_checks;
            bool valid = true;
            for (int k = 0; k < arity; ++k) {
                if (csp_.variables[c.scope[k]].domain.find(t[k]) ==
                    csp_.variables[c.scope[k]].domain.end()) {
                    valid = false;
                    break;
                }
            }
            if (valid) {
                ++curr;
            } else {
                --limit;
                std::swap(pos[curr], pos[limit]);
            }
        }

        if (limit == 0) {
            constraint_weights_[ci] += 1.0;
            return false;
        }

        // Collect supports for each position
        std::vector<std::unordered_set<int>> supports(arity);
        for (int i = 0; i < limit; ++i) {
            auto& t = c.tuples[pos[i]];
            for (int k = 0; k < arity; ++k)
                supports[k].insert(t[k]);
        }

        // Filter domains
        bool changed = false;
        for (int k = 0; k < arity; ++k) {
            auto& var = csp_.variables[c.scope[k]];
            auto& dom = var.domain;
            auto& sup = supports[k];
            if (sup.size() < dom.size()) {
                ++metrics_.revisions;
                size_t old_size = dom.size();
                std::vector<int> to_remove;
                for (int v : dom) {
                    if (sup.find(v) == sup.end())
                        to_remove.push_back(v);
                }
                for (int v : to_remove) dom.erase(v);
                metrics_.domain_reductions += (old_size - dom.size());
                if (dom.empty()) {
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

void STR2Propagator::save_state() {
    saved_ctr_data_ = ctr_data_;
}

void STR2Propagator::restore_state() {
    ctr_data_ = saved_ctr_data_;
}

} // namespace hyb
