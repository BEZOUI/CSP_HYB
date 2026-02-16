// ═══════════════════════════════════════════════════════════════════════════════
//  common.cpp — Core CSP data structures
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
// ═══════════════════════════════════════════════════════════════════════════════

#include "common.hpp"
#include <algorithm>
#include <iomanip>

namespace hyb {

// ── Variable ──────────────────────────────────────────────────────────────────
Variable::Variable(const std::string& name, const std::vector<int>& dom, int idx)
    : name(name), initial_domain(dom), domain(dom.begin(), dom.end()), index(idx) {}

void Variable::reset_domain() {
    domain.clear();
    domain.insert(initial_domain.begin(), initial_domain.end());
}

// ── Constraint ────────────────────────────────────────────────────────────────
Constraint::Constraint(const std::string& name,
                       const std::vector<int>& scope,
                       const std::vector<Tuple>& tuples,
                       int idx)
    : name(name), scope(scope), tuples(tuples),
      arity(static_cast<int>(scope.size())), index(idx) {}

bool Constraint::shares_variable(const Constraint& other) const {
    for (int v : scope)
        for (int u : other.scope)
            if (v == u) return true;
    return false;
}

// ── CSPInstance ────────────────────────────────────────────────────────────────
int CSPInstance::add_variable(const std::string& name, const std::vector<int>& domain) {
    int idx = static_cast<int>(variables.size());
    variables.emplace_back(name, domain, idx);
    var_name_to_index[name] = idx;
    var_to_constraints.emplace_back();
    return idx;
}

int CSPInstance::add_constraint(const std::string& name,
                                const std::vector<std::string>& scope_names,
                                const std::vector<Tuple>& tuples) {
    std::vector<int> scope;
    scope.reserve(scope_names.size());
    for (auto& sn : scope_names) {
        auto it = var_name_to_index.find(sn);
        if (it == var_name_to_index.end()) {
            std::cerr << "[CSP] Warning: variable '" << sn << "' not found.\n";
            return -1;
        }
        scope.push_back(it->second);
    }

    int idx = static_cast<int>(constraints.size());
    constraints.emplace_back(name, scope, tuples, idx);

    for (int vi : scope) {
        var_to_constraints[vi].push_back(idx);
    }
    return idx;
}

CSPInstance::DomainState CSPInstance::clone_state() const {
    DomainState state;
    state.reserve(variables.size());
    for (auto& v : variables)
        state.push_back(v.domain);
    return state;
}

void CSPInstance::restore_state(const DomainState& state) {
    for (size_t i = 0; i < variables.size(); ++i) {
        variables[i].domain = state[i];
    }
}

void CSPInstance::reset_all_domains() {
    for (auto& v : variables) v.reset_domain();
}

void CSPInstance::print_summary(std::ostream& os) const {
    os << "CSP Instance: |V| = " << variables.size()
       << ", |C| = " << constraints.size();

    if (!constraints.empty()) {
        size_t total_tuples = 0;
        int max_arity = 0;
        for (auto& c : constraints) {
            total_tuples += c.tuples.size();
            max_arity = std::max(max_arity, c.arity);
        }
        os << ", total tuples = " << total_tuples
           << ", max arity = " << max_arity;
    }
    os << "\n";
}

} // namespace hyb
