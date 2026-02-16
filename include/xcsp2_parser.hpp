#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  xcsp2_parser.hpp — XCSP 2.1 XML parser
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
//
//  Handles: domains, variables, relations (supports/conflicts), predicates,
//           and constraints with namespace-agnostic parsing.
// ═══════════════════════════════════════════════════════════════════════════════

#include "common.hpp"
#include <string>

namespace hyb {

/// Parse an XCSP 2.1 XML file and return a fully constructed CSPInstance.
/// Returns an empty instance on failure.
CSPInstance parse_xcsp2(const std::string& filepath);

} // namespace hyb
