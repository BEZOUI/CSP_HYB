// ═══════════════════════════════════════════════════════════════════════════════
//  main.cpp — HYB CSP Benchmarking Suite
//
//  Paper: "HYB: Hybrid Constraint Propagation via Vectorization
//          and Adaptive Scheduling"
//  Authors: Lillia Oualia, Madani Bezoui, Kamal Amroun
//
//  Algorithms: STR2, STR3, Compact-Table, AdaBit, HyperPat, HYB
//
//  Usage:
//    ./hyb_solver [--benchmarks <dir>] [--results <dir>] [--timeout <sec>]
//                 [--algorithms algo1,algo2,...] [--verbose]
//
//  Default: benchmarks/ → results/results.csv, 100s timeout, all algorithms
// ═══════════════════════════════════════════════════════════════════════════════

#include "common.hpp"
#include "xcsp2_parser.hpp"
#include "propagators.hpp"
#include "solver.hpp"
#include "timer.hpp"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <csignal>
#include <cstring>

namespace fs = std::filesystem;

// ═══════════════════════════════════════════════════════════════════════════════
//  Configuration
// ═══════════════════════════════════════════════════════════════════════════════
struct Config {
    std::string benchmark_dir = "benchmarks";
    std::string results_dir   = "results";
    double timeout_sec        = 100.0;
    double parsing_timeout    = 10.0;
    bool verbose              = false;
    std::vector<hyb::AlgorithmType> algorithms = {
        hyb::AlgorithmType::STR2,
        hyb::AlgorithmType::STR3,
        hyb::AlgorithmType::CompactTable,
        hyb::AlgorithmType::AdaBit,
        hyb::AlgorithmType::HyperPat,
        hyb::AlgorithmType::HYB
    };
};

Config parse_args(int argc, char* argv[]) {
    Config cfg;
    for (int i = 1; i < argc; ++i) {
        std::string arg(argv[i]);
        if (arg == "--benchmarks" && i + 1 < argc)
            cfg.benchmark_dir = argv[++i];
        else if (arg == "--results" && i + 1 < argc)
            cfg.results_dir = argv[++i];
        else if (arg == "--timeout" && i + 1 < argc)
            cfg.timeout_sec = std::stod(argv[++i]);
        else if (arg == "--parsing-timeout" && i + 1 < argc)
            cfg.parsing_timeout = std::stod(argv[++i]);
        else if (arg == "--verbose")
            cfg.verbose = true;
        else if (arg == "--algorithms" && i + 1 < argc) {
            cfg.algorithms.clear();
            std::string algos_str(argv[++i]);
            std::replace(algos_str.begin(), algos_str.end(), ',', ' ');
            std::istringstream ss(algos_str);
            std::string a;
            while (ss >> a)
                cfg.algorithms.push_back(hyb::algorithm_from_string(a));
        }
        else if (arg == "--help" || arg == "-h") {
            std::cout << "HYB CSP Solver — Benchmarking Suite\n"
                      << "Usage: hyb_solver [options]\n\n"
                      << "Options:\n"
                      << "  --benchmarks <dir>    Benchmark directory (default: benchmarks/)\n"
                      << "  --results <dir>       Results directory (default: results/)\n"
                      << "  --timeout <sec>       Per-instance timeout (default: 100)\n"
                      << "  --parsing-timeout <s> Parsing timeout (default: 10)\n"
                      << "  --algorithms <list>   Comma-separated: str2,str3,compact_table,adabit,hyperpat,hyb\n"
                      << "  --verbose             Detailed output\n"
                      << "  --help                This message\n";
            std::exit(0);
        }
    }
    return cfg;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  CSV Writer
// ═══════════════════════════════════════════════════════════════════════════════
class CSVWriter {
public:
    explicit CSVWriter(const std::string& path) : path_(path) {
        ofs_.open(path);
        // Write header
        ofs_ << "instance,algorithm,success,time,nodes,backtracks,"
             << "propagation_time,search_time,support_checks,bitwise_ops,"
             << "cache_hits,cache_misses,cache_hit_rate,revisions,"
             << "propagations,domain_reductions,constraint_checks,"
             << "residue_updates,pattern_hits,pattern_count,"
             << "watched_literal_hits,activity_updates,schedule_skips,"
             << "timeout,error\n";
    }

    void write_row(const std::string& instance,
                   const std::string& algorithm,
                   const hyb::SolverResult& res) {
        ofs_ << instance << ","
             << algorithm << ","
             << res.status_string() << ","
             << std::fixed << std::setprecision(6) << res.total_time << ","
             << res.nodes << ","
             << res.backtracks << ","
             << std::fixed << std::setprecision(6) << res.propagation_time << ","
             << std::fixed << std::setprecision(6) << res.search_time << ","
             << res.metrics.support_checks << ","
             << res.metrics.bitwise_ops << ","
             << res.metrics.cache_hits << ","
             << res.metrics.cache_misses << ","
             << std::fixed << std::setprecision(2) << res.metrics.cache_hit_rate << ","
             << res.metrics.revisions << ","
             << res.metrics.propagations << ","
             << res.metrics.domain_reductions << ","
             << res.metrics.constraint_checks << ","
             << res.metrics.residue_updates << ","
             << res.metrics.pattern_hits << ","
             << res.metrics.pattern_count << ","
             << res.metrics.watched_literal_hits << ","
             << res.metrics.activity_updates << ","
             << res.metrics.schedule_skips << ","
             << (res.status == hyb::SolverResult::TIMEOUT ? "true" : "false") << ","
             << res.error_msg << "\n";
        ofs_.flush();
    }

    void write_skip(const std::string& instance, const std::string& reason) {
        ofs_ << instance << ",ALL,SKIPPED,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,false,"
             << reason << "\n";
        ofs_.flush();
    }

    ~CSVWriter() { ofs_.close(); }

private:
    std::string path_;
    std::ofstream ofs_;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Separator utilities
// ═══════════════════════════════════════════════════════════════════════════════
void print_sep(char c = '=', int n = 80) {
    for (int i = 0; i < n; ++i) std::cout << c;
    std::cout << "\n";
}

void print_result(const std::string& algo, const hyb::SolverResult& res, double timeout) {
    std::cout << "    [" << std::setw(15) << std::left << algo << "] ";
    switch (res.status) {
        case hyb::SolverResult::SAT:
            std::cout << "SAT   | " << std::fixed << std::setprecision(4)
                      << res.total_time << "s | Nodes: " << res.nodes;
            break;
        case hyb::SolverResult::UNSAT:
            std::cout << "UNSAT | " << std::fixed << std::setprecision(4)
                      << res.total_time << "s | Nodes: " << res.nodes;
            break;
        case hyb::SolverResult::TIMEOUT:
            std::cout << "TIMEOUT > " << timeout << "s";
            break;
        case hyb::SolverResult::ERROR:
            std::cout << "ERROR: " << res.error_msg;
            break;
    }
    std::cout << "\n";

    // Extra metrics
    if (res.metrics.bitwise_ops > 0)
        std::cout << "              Bitwise Ops: "
                  << res.metrics.bitwise_ops << "\n";
    if (res.metrics.watched_literal_hits > 0)
        std::cout << "              Watched Lit Hits: "
                  << res.metrics.watched_literal_hits << "\n";
    if (res.metrics.pattern_hits > 0)
        std::cout << "              Pattern Hits: " << res.metrics.pattern_hits
                  << " (from " << res.metrics.pattern_count << " patterns)\n";
    if (res.metrics.activity_updates > 0)
        std::cout << "              Activity Updates: " << res.metrics.activity_updates
                  << " | Skips: " << res.metrics.schedule_skips << "\n";
    if (res.metrics.cache_hit_rate > 0.0)
        std::cout << "              Cache Hit Rate: "
                  << std::fixed << std::setprecision(1) << res.metrics.cache_hit_rate << "%\n";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Main
// ═══════════════════════════════════════════════════════════════════════════════
int main(int argc, char* argv[]) {
    Config cfg = parse_args(argc, argv);

    // Ensure directories exist
    if (!fs::exists(cfg.benchmark_dir)) {
        fs::create_directories(cfg.benchmark_dir);
        std::cerr << "Created " << cfg.benchmark_dir << "/ — place XCSP XML files here.\n";
        return 1;
    }
    fs::create_directories(cfg.results_dir);

    // Collect XML files
    std::vector<std::string> files;
    for (auto& entry : fs::directory_iterator(cfg.benchmark_dir)) {
        if (entry.path().extension() == ".xml")
            files.push_back(entry.path().filename().string());
    }
    std::sort(files.begin(), files.end());

    if (files.empty()) {
        std::cerr << "No XML files found in " << cfg.benchmark_dir << "/\n";
        return 1;
    }

    // CSV output
    std::string csv_path = cfg.results_dir + "/results.csv";
    CSVWriter csv(csv_path);

    // Banner
    std::cout << "\n";
    print_sep('=');
    std::cout << "  HYB CSP SOLVER — Benchmarking Suite (C++ Edition)\n"
              << "  Paper: Oualia, Bezoui, Amroun (2025)\n"
              << "  Algorithms: ";
    for (size_t i = 0; i < cfg.algorithms.size(); ++i) {
        if (i > 0) std::cout << ", ";
        std::cout << hyb::algorithm_name(cfg.algorithms[i]);
    }
    std::cout << "\n"
              << "  Instances: " << files.size()
              << " | Timeout: " << cfg.timeout_sec << "s\n";
    print_sep('=');

    // ── Main loop ─────────────────────────────────────────────────────────────
    int total_solved = 0, total_runs = 0;
    hyb::Timer global_timer;

    for (auto& xml_file : files) {
        std::cout << "\n";
        print_sep('-');
        std::cout << "  Instance: " << xml_file << "\n";

        // Parse
        std::string filepath = cfg.benchmark_dir + "/" + xml_file;
        std::cout << "  Parsing... " << std::flush;
        hyb::Timer parse_timer;
        hyb::CSPInstance base_csp = hyb::parse_xcsp2(filepath);
        double parse_time = parse_timer.elapsed_seconds();

        if (base_csp.num_variables() == 0 || base_csp.num_constraints() == 0) {
            std::cout << "SKIPPED (empty or failed)\n";
            csv.write_skip(xml_file, "Parse failure");
            continue;
        }

        if (parse_time > cfg.parsing_timeout) {
            std::cout << "SKIPPED (parsing timeout > " << cfg.parsing_timeout << "s)\n";
            csv.write_skip(xml_file, "Parsing timeout");
            continue;
        }

        std::cout << "Done (" << std::fixed << std::setprecision(3)
                  << parse_time << "s)\n";
        std::cout << "  ";
        base_csp.print_summary();
        print_sep('-');

        // Run each algorithm
        for (auto algo : cfg.algorithms) {
            std::string algo_str = hyb::algorithm_name(algo);

            // Deep-copy CSP for isolation
            hyb::CSPInstance csp_copy = base_csp;
            csp_copy.reset_all_domains();

            // Solve
            hyb::Solver solver(csp_copy, algo, cfg.timeout_sec);
            hyb::SolverResult result = solver.solve();

            // Report
            print_result(algo_str, result, cfg.timeout_sec);
            csv.write_row(xml_file, algo_str, result);

            ++total_runs;
            if (result.status == hyb::SolverResult::SAT ||
                result.status == hyb::SolverResult::UNSAT)
                ++total_solved;
        }
    }

    // Summary
    std::cout << "\n";
    print_sep('=');
    std::cout << "  BENCHMARK COMPLETE\n"
              << "  Total runs: " << total_runs
              << " | Solved: " << total_solved
              << " | Timeouts: " << (total_runs - total_solved) << "\n"
              << "  Total wall time: " << std::fixed << std::setprecision(1)
              << global_timer.elapsed_seconds() << "s\n"
              << "  Results saved to: " << csv_path << "\n";
    print_sep('=');

    return 0;
}
