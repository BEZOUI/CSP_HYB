# HYB CSP Solver — C++ Benchmarking Suite

**Paper:** *HYB: Hybrid Constraint Propagation via Vectorization and Adaptive Scheduling*
**Authors:** Lillia Oualia, Madani Bezoui, Kamal Amroun

---

## Algorithms Implemented

| Algorithm       | Type          | Key Features                                                     |
|-----------------|---------------|------------------------------------------------------------------|
| **STR2**        | Tabular       | Dynamic valid tuple set, incremental removal                     |
| **STR3**        | Tabular+Res.  | STR2 + residual support indexing, path-optimality                |
| **Compact-Table** | Bitset     | Reversible sparse bitsets, bitwise intersection filtering        |
| **AdaBit**      | Bitset+Cache  | Quad-watched literals, domain mask caching, dynamic density      |
| **HyperPat**    | Bitset+Pattern| Inverse pattern indexing, pattern dominance, adaptive heuristic  |
| **HYB**         | **Hybrid**    | **Vectorized bitset + Activity-based scheduling (THIS PAPER)**   |

## Architecture (HYB)

```
┌─────────────────────────────────────────────────────────────┐
│                    Control Layer                             │
│   Priority Queue Q ordered by activity A(c)                 │
│   A(c) = α·A(c) + β·pruning_rate   (on change)             │
│   A(c) = α·A(c)                     (on no change / decay)  │
│   Parameters: α=0.9, β=10, conflict_bonus=100               │
├─────────────────────────────────────────────────────────────┤
│                    Data Layer                                │
│   VectorizedRevise(c):                                      │
│     Phase 1: Vc &= OR(Sx,a for a∈D(x))  ∀x∈scope(c)       │
│     Phase 2: if popcount(Vc & Sx,a)==0 → remove a from D(x) │
│   Bitset Vc, Support bitsets Sx,a, Counters countx,a        │
└─────────────────────────────────────────────────────────────┘
```

## Build

### Prerequisites
- C++17 compiler (GCC ≥ 9, Clang ≥ 10)
- CMake ≥ 3.14
- TinyXML2 (auto-fetched via FetchContent if not installed)

### Compile
```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

### Run
```bash
# Place XCSP 2.1 XML files in benchmarks/ directory
./hyb_solver

# With options
./hyb_solver --benchmarks ../benchmarks --timeout 300 --algorithms str2,compact_table,hyb --verbose
```

### Command-line Options
| Option                | Default        | Description                              |
|-----------------------|----------------|------------------------------------------|
| `--benchmarks <dir>`  | `benchmarks/`  | Directory containing XCSP XML files      |
| `--results <dir>`     | `results/`     | Output directory for CSV results         |
| `--timeout <sec>`     | `100`          | Per-instance solving timeout             |
| `--parsing-timeout <s>`| `10`          | Per-instance parsing timeout             |
| `--algorithms <list>` | all 6          | Comma-separated algorithm names          |
| `--verbose`           | off            | Detailed diagnostic output               |

## Output

Results are written to `results/results.csv` with the following columns:

```
instance, algorithm, success, time, nodes, backtracks,
propagation_time, search_time, support_checks, bitwise_ops,
cache_hits, cache_misses, cache_hit_rate, revisions,
propagations, domain_reductions, constraint_checks,
residue_updates, pattern_hits, pattern_count,
watched_literal_hits, activity_updates, schedule_skips,
timeout, error
```

This CSV is **compatible** with the Python visualization suite (`visualization.py`).

## Project Structure

```
hyb_csp_solver/
├── CMakeLists.txt              Build configuration
├── README.md                   This file
├── include/
│   ├── bitset.hpp              Dynamic bitset with popcount
│   ├── common.hpp              Variable, Constraint, CSPInstance
│   ├── propagators.hpp         All propagator declarations
│   ├── solver.hpp              MAC solver with dom/wdeg
│   ├── timer.hpp               High-resolution timing
│   └── xcsp2_parser.hpp        XCSP 2.1 parser interface
├── src/
│   ├── common.cpp              Core data structures
│   ├── main.cpp                Benchmarking driver
│   ├── solver.cpp              Backtracking search
│   ├── xcsp2_parser.cpp        XML parsing + predicate evaluation
│   └── propagators/
│       ├── str2.cpp            STR2 algorithm
│       ├── str3.cpp            STR3 algorithm
│       ├── compact_table.cpp   Compact-Table algorithm
│       ├── adabit.cpp          AdaBit algorithm
│       ├── hyperpat.cpp        HyperPat algorithm
│       └── hyb.cpp             HYB algorithm (this paper)
├── benchmarks/                 Place XCSP XML files here
└── results/                    CSV output directory
```

## Benchmarks

Use XCSP 2.1 instances from [XCSP Repository](https://www.xcsp.org/). The parser supports:
- Table constraints (relations with supports/conflicts semantics)
- Predicate/functional constraints (eq, ne, lt, le, gt, ge, add, sub, mul, etc.)
- Namespace-agnostic XML parsing

## License

Academic use. See paper for citation requirements.
