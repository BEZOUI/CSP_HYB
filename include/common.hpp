#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  common.hpp — Core data structures for CSP modelling
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
//
//  Mirrors: common.py — Variable, Constraint, CSPInstance
// ═══════════════════════════════════════════════════════════════════════════════

#include <string>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <cstdint>
#include <iostream>

namespace hyb {

// ── Forward declarations ──────────────────────────────────────────────────────
struct Constraint;

// ═══════════════════════════════════════════════════════════════════════════════
//  Variable
// ═══════════════════════════════════════════════════════════════════════════════
struct Variable {
    std::string name;
    std::vector<int> initial_domain;       // Immutable reference
    std::unordered_set<int> domain;        // Mutable working set
    int index;                             // Index in CSPInstance::variables

    Variable(const std::string& name, const std::vector<int>& dom, int idx);
    void reset_domain();
    size_t domain_size() const { return domain.size(); }
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Constraint — Table constraint (supports semantics)
// ═══════════════════════════════════════════════════════════════════════════════
using Tuple = std::vector<int>;

struct Constraint {
    std::string name;
    std::vector<int> scope;                // Indices into CSPInstance::variables
    std::vector<Tuple> tuples;             // Allowed tuples (support semantics)
    int arity;
    int index;                             // Index in CSPInstance::constraints

    Constraint(const std::string& name,
               const std::vector<int>& scope,
               const std::vector<Tuple>& tuples,
               int idx);

    bool shares_variable(const Constraint& other) const;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  CSPInstance
// ═══════════════════════════════════════════════════════════════════════════════
struct CSPInstance {
    std::vector<Variable> variables;
    std::vector<Constraint> constraints;
    std::unordered_map<std::string, int> var_name_to_index;
    std::vector<std::vector<int>> var_to_constraints;  // var_idx -> [ctr_idx]

    int add_variable(const std::string& name, const std::vector<int>& domain);
    int add_constraint(const std::string& name,
                       const std::vector<std::string>& scope_names,
                       const std::vector<Tuple>& tuples);

    // Domain snapshot / restore
    using DomainState = std::vector<std::unordered_set<int>>;
    DomainState clone_state() const;
    void restore_state(const DomainState& state);

    void reset_all_domains();

    size_t num_variables() const { return variables.size(); }
    size_t num_constraints() const { return constraints.size(); }

    void print_summary(std::ostream& os = std::cout) const;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Metrics — Collected by every propagator
// ═══════════════════════════════════════════════════════════════════════════════
struct PropagatorMetrics {
    uint64_t support_checks      = 0;
    uint64_t bitwise_ops         = 0;
    uint64_t cache_hits          = 0;
    uint64_t cache_misses        = 0;
    uint64_t revisions           = 0;
    uint64_t propagations        = 0;
    uint64_t domain_reductions   = 0;
    uint64_t constraint_checks   = 0;
    uint64_t residue_updates     = 0;
    uint64_t pattern_hits        = 0;
    uint64_t pattern_count       = 0;
    uint64_t watched_literal_hits= 0;
    double   cache_hit_rate      = 0.0;

    // HYB-specific
    uint64_t activity_updates    = 0;
    uint64_t schedule_skips      = 0;

    void compute_cache_rate() {
        uint64_t total = cache_hits + cache_misses;
        cache_hit_rate = (total > 0) ? (100.0 * cache_hits / total) : 0.0;
    }
};

} // namespace hyb
