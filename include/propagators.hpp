#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  propagators.hpp — All constraint propagation algorithms
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
//
//  Algorithms:
//    1. STR2      — Simple Tabular Reduction (Lecoutre 2011)
//    2. STR3      — STR with residues (Lecoutre & Szymanek 2015)
//    3. CT        — Compact-Table with reversible sparse bitsets (Demeulenaere+ 2016)
//    4. AdaBit    — Adaptive Bitwise Propagator (quad-watched, cached masks)
//    5. HyperPat  — Hyper-Pattern Propagator (pattern dominance)
//    6. HYB       — Hybrid: Vectorized bitset + Activity-based scheduling
//                   (Oualia, Bezoui, Amroun — This Paper)
// ═══════════════════════════════════════════════════════════════════════════════

#include "common.hpp"
#include "bitset.hpp"
#include <vector>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <queue>

namespace hyb {

// ═══════════════════════════════════════════════════════════════════════════════
//  Abstract Base Propagator
// ═══════════════════════════════════════════════════════════════════════════════
class Propagator {
public:
    explicit Propagator(CSPInstance& csp) : csp_(csp) {}
    virtual ~Propagator() = default;

    /// Run propagation to fixpoint. Returns false if a domain wipe-out occurs.
    virtual bool propagate() = 0;

    /// Save / restore algorithm-specific state (for backtracking).
    virtual void save_state() = 0;
    virtual void restore_state() = 0;

    /// Access collected metrics.
    const PropagatorMetrics& metrics() const { return metrics_; }
    PropagatorMetrics& metrics() { return metrics_; }

    /// Constraint weights for dom/wdeg heuristic.
    std::vector<double>& weights() { return constraint_weights_; }
    const std::vector<double>& weights() const { return constraint_weights_; }

    /// Neighbors: constraints sharing a variable with constraint i.
    const std::vector<std::vector<int>>& neighbors() const { return neighbors_; }

protected:
    CSPInstance& csp_;
    PropagatorMetrics metrics_;
    std::vector<double> constraint_weights_;
    std::vector<std::vector<int>> neighbors_;

    void build_neighbors();
};

// ═══════════════════════════════════════════════════════════════════════════════
//  STR2
// ═══════════════════════════════════════════════════════════════════════════════
class STR2Propagator : public Propagator {
public:
    explicit STR2Propagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

private:
    struct CtrData {
        std::vector<int> position;   // index permutation
        int limit;                   // valid tuples are in [0, limit)
    };
    std::vector<CtrData> ctr_data_;
    std::vector<CtrData> saved_ctr_data_;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  STR3
// ═══════════════════════════════════════════════════════════════════════════════
class STR3Propagator : public Propagator {
public:
    explicit STR3Propagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

private:
    // Per constraint: set of active tuple indices
    std::vector<std::unordered_set<int>> active_tuples_;
    // kill_map: (var_idx, val) -> list of (ctr_idx, tuple_idx)
    std::unordered_map<uint64_t, std::vector<std::pair<int,int>>> kill_map_;
    // local_supports[ctr][k][val] -> list of tuple indices
    std::vector<std::vector<std::unordered_map<int, std::vector<int>>>> local_supports_;
    // residues[ctr][k][val] -> index into local_supports
    std::vector<std::vector<std::unordered_map<int, int>>> residues_;

    // Saved state
    std::vector<std::unordered_set<int>> saved_active_;

    static uint64_t make_key(int var_idx, int val) {
        return (static_cast<uint64_t>(var_idx) << 32) | static_cast<uint32_t>(val);
    }

    // Initial propagation uses STR2-style full scan
    bool initial_propagate();
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Compact-Table
// ═══════════════════════════════════════════════════════════════════════════════
class CompactTablePropagator : public Propagator {
public:
    explicit CompactTablePropagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

private:
    // Per constraint: current valid bitset
    std::vector<DynBitset> table_;
    // Per constraint, per position, per value: support bitset
    std::vector<std::vector<std::unordered_map<int, DynBitset>>> masks_;

    // Saved state
    std::vector<DynBitset> saved_table_;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  AdaBit — Adaptive Bitwise Propagator
// ═══════════════════════════════════════════════════════════════════════════════
class AdaBitPropagator : public Propagator {
public:
    explicit AdaBitPropagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

private:
    std::vector<DynBitset> table_;
    std::vector<std::vector<std::unordered_map<int, DynBitset>>> masks_;

    // Residues per ctr, per position, per value (single-bit residue)
    std::vector<std::vector<std::unordered_map<int, DynBitset>>> residues_;
    // Dynamic density flag per constraint
    std::vector<bool> use_residues_;
    // Quad-watched positions per constraint
    std::vector<std::vector<int>> watched_positions_;
    // Domain mask cache: key=(ctr_idx, position) -> (version, mask)
    struct CacheEntry { int version; DynBitset mask; };
    std::unordered_map<uint64_t, CacheEntry> domain_cache_;
    std::vector<int> domain_versions_;

    std::vector<DynBitset> saved_table_;

    uint64_t cache_key(int ctr, int pos) const {
        return (static_cast<uint64_t>(ctr) << 32) | static_cast<uint32_t>(pos);
    }
};

// ═══════════════════════════════════════════════════════════════════════════════
//  HyperPat — Hyper-Pattern Propagator
// ═══════════════════════════════════════════════════════════════════════════════
class HyperPatPropagator : public Propagator {
public:
    explicit HyperPatPropagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

    /// Pattern-guided value scoring for search heuristic
    double get_value_score(int var_idx, int val) const;

    int search_depth = 0;

private:
    std::vector<DynBitset> table_;
    std::vector<std::vector<std::unordered_map<int, DynBitset>>> masks_;

    // Pattern structures per constraint
    struct Pattern {
        DynBitset mask;
        int var_pos;       // position in scope
        int val;
        size_t coverage;   // popcount of mask
    };
    std::vector<std::vector<Pattern>> patterns_;
    // pattern_index[ctr][k][val] -> list of pattern indices
    std::vector<std::vector<std::unordered_map<int, std::vector<int>>>> pattern_index_;

    std::vector<DynBitset> saved_table_;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  HYB — Hybrid Constraint Propagation (THIS PAPER)
//
//  Architecture:
//    Layer 1 (Data):    Vectorized bitset filtering (à la Compact-Table)
//    Layer 2 (Control): Activity-based adaptive scheduling
//
//  Key innovation: dual-layer feedback — pruning rates feed back into
//  the scheduling priority, directing effort to high-impact constraints.
//
//  Parameters: α (decay) = 0.9, β (scaling) = 10, conflict bonus = 100
// ═══════════════════════════════════════════════════════════════════════════════
class HYBPropagator : public Propagator {
public:
    explicit HYBPropagator(CSPInstance& csp);
    bool propagate() override;
    void save_state() override;
    void restore_state() override;

    // Tunable parameters (from paper Section 4.3)
    double alpha = 0.9;           // Activity decay factor
    double beta  = 10.0;          // Pruning-rate scaling
    double conflict_bonus = 100.0; // Bonus on domain wipe-out

private:
    // ── Data Layer ────────────────────────────────────────────────────────────
    std::vector<DynBitset> table_;             // Vc — valid tuple bitset
    std::vector<std::vector<std::unordered_map<int, DynBitset>>> support_;  // Sx,a
    std::vector<std::vector<std::unordered_map<int, size_t>>> support_count_; // countx,a

    // ── Control Layer ─────────────────────────────────────────────────────────
    std::vector<double> activity_;             // A(c) per constraint

    // Priority queue: (activity, ctr_index)
    using PQEntry = std::pair<double, int>;
    std::priority_queue<PQEntry> pq_;
    std::vector<bool> in_queue_;

    // ── Saved state ───────────────────────────────────────────────────────────
    std::vector<DynBitset> saved_table_;

    /// VectorizedRevise (Algorithm 2 from paper)
    /// Returns true if any domain was reduced, false otherwise.
    /// Sets wipeout = true if a domain becomes empty.
    bool vectorized_revise(int ctr_idx, bool& wipeout);

    /// Recompute support counts from current table and domain
    void recompute_counts(int ctr_idx);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Factory
// ═══════════════════════════════════════════════════════════════════════════════
enum class AlgorithmType {
    STR2,
    STR3,
    CompactTable,
    AdaBit,
    HyperPat,
    HYB
};

std::string algorithm_name(AlgorithmType t);
AlgorithmType algorithm_from_string(const std::string& s);

std::unique_ptr<Propagator> create_propagator(AlgorithmType type, CSPInstance& csp);

} // namespace hyb
