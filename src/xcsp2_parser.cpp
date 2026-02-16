// ═══════════════════════════════════════════════════════════════════════════════
//  xcsp2_parser.cpp — XCSP 2.1 XML parser (namespace-agnostic)
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
//
//  Handles: domains, variables, relations (supports/conflicts),
//           predicates (functional constraints), inline tuples.
// ═══════════════════════════════════════════════════════════════════════════════

#include "xcsp2_parser.hpp"
#include <tinyxml2.h>
#include <sstream>
#include <algorithm>
#include <iostream>
#include <numeric>
#include <set>
#include <cmath>
#include <functional>

using namespace tinyxml2;

namespace hyb {
namespace {

// ── Utility: strip XML namespace from tag ─────────────────────────────────────
std::string local_name(const char* tag) {
    if (!tag) return "";
    std::string s(tag);
    auto pos = s.find('}');
    return (pos != std::string::npos) ? s.substr(pos + 1) : s;
}

// ── Utility: get attribute ignoring namespace ─────────────────────────────────
std::string get_attr(const XMLElement* e, const char* suffix, const char* def = "") {
    // Direct match
    const char* v = e->Attribute(suffix);
    if (v) return std::string(v);
    // Namespace-suffixed match
    for (auto a = e->FirstAttribute(); a; a = a->Next()) {
        std::string aname(a->Name());
        if (aname.size() >= strlen(suffix) &&
            aname.compare(aname.size() - strlen(suffix), strlen(suffix), suffix) == 0)
            return std::string(a->Value());
    }
    return std::string(def);
}

std::string get_id(const XMLElement* e) {
    std::string v = get_attr(e, "name");
    if (!v.empty()) return v;
    return get_attr(e, "id");
}

// ── Parse domain values: "1..5 7 9..12" ──────────────────────────────────────
std::vector<int> parse_domain_values(const std::string& text) {
    std::vector<int> vals;
    std::istringstream iss(text);
    std::string token;
    while (iss >> token) {
        auto dp = token.find("..");
        if (dp != std::string::npos) {
            try {
                int lo = std::stoi(token.substr(0, dp));
                int hi = std::stoi(token.substr(dp + 2));
                for (int i = lo; i <= hi; ++i) vals.push_back(i);
            } catch (...) {}
        } else {
            try { vals.push_back(std::stoi(token)); } catch (...) {}
        }
    }
    return vals;
}

// ── Parse tuple list: "1 2 3|4 5 6" ──────────────────────────────────────────
std::vector<Tuple> parse_tuples(const std::string& text) {
    std::vector<Tuple> result;
    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), '\n', '|');
    std::replace(normalized.begin(), normalized.end(), '\r', ' ');

    std::istringstream iss(normalized);
    std::string part;
    while (std::getline(iss, part, '|')) {
        // Trim
        auto start = part.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        part = part.substr(start);

        Tuple t;
        std::replace(part.begin(), part.end(), ',', ' ');
        std::istringstream pss(part);
        int v;
        while (pss >> v) t.push_back(v);
        if (!t.empty()) result.push_back(std::move(t));
    }
    return result;
}

// ── Predicate evaluation engine ───────────────────────────────────────────────

// Split "X, add(Y, Z)" respecting parentheses
std::vector<std::string> split_args(const std::string& s) {
    std::vector<std::string> args;
    std::string cur;
    int depth = 0;
    for (char c : s) {
        if (c == ',' && depth == 0) {
            // Trim and push
            auto st = cur.find_first_not_of(" \t");
            if (st != std::string::npos) cur = cur.substr(st);
            auto ed = cur.find_last_not_of(" \t");
            if (ed != std::string::npos) cur = cur.substr(0, ed + 1);
            args.push_back(cur);
            cur.clear();
        } else {
            if (c == '(') ++depth;
            else if (c == ')') --depth;
            cur += c;
        }
    }
    if (!cur.empty()) {
        auto st = cur.find_first_not_of(" \t");
        if (st != std::string::npos) cur = cur.substr(st);
        auto ed = cur.find_last_not_of(" \t");
        if (ed != std::string::npos) cur = cur.substr(0, ed + 1);
        args.push_back(cur);
    }
    return args;
}

// Recursive evaluator returns int (booleans are 0/1)
using VarDict = std::unordered_map<std::string, int>;

int eval_expr(const std::string& expr, const VarDict& vars) {
    std::string e = expr;
    // Trim
    auto st = e.find_first_not_of(" \t");
    if (st == std::string::npos) return 0;
    e = e.substr(st);
    auto ed = e.find_last_not_of(" \t");
    e = e.substr(0, ed + 1);

    // Variable?
    auto it = vars.find(e);
    if (it != vars.end()) return it->second;

    // Integer?
    try { return std::stoi(e); } catch (...) {}

    // Function call?
    auto paren = e.find('(');
    if (paren == std::string::npos) return 0;

    std::string func = e.substr(0, paren);
    std::string body = e.substr(paren + 1, e.rfind(')') - paren - 1);
    auto args = split_args(body);

    std::vector<int> vals;
    vals.reserve(args.size());
    for (auto& a : args) vals.push_back(eval_expr(a, vars));

    if (func == "eq")  return vals[0] == vals[1] ? 1 : 0;
    if (func == "ne")  return vals[0] != vals[1] ? 1 : 0;
    if (func == "lt")  return vals[0] <  vals[1] ? 1 : 0;
    if (func == "le")  return vals[0] <= vals[1] ? 1 : 0;
    if (func == "gt")  return vals[0] >  vals[1] ? 1 : 0;
    if (func == "ge")  return vals[0] >= vals[1] ? 1 : 0;
    if (func == "add") {
        int s = 0; for (auto v : vals) s += v; return s;
    }
    if (func == "sub") return vals[0] - vals[1];
    if (func == "mul") {
        int p = 1; for (auto v : vals) p *= v; return p;
    }
    if (func == "div") return vals[1] != 0 ? vals[0] / vals[1] : 0;
    if (func == "mod") return vals[1] != 0 ? vals[0] % vals[1] : 0;
    if (func == "abs") return std::abs(vals[0]);
    if (func == "neg") return -vals[0];
    if (func == "pow") return static_cast<int>(std::pow(vals[0], vals[1]));
    if (func == "and") {
        for (auto v : vals) if (!v) return 0;
        return 1;
    }
    if (func == "or") {
        for (auto v : vals) if (v) return 1;
        return 0;
    }
    if (func == "not") return vals[0] ? 0 : 1;
    if (func == "xor") {
        int cnt = 0; for (auto v : vals) if (v) ++cnt;
        return cnt == 1 ? 1 : 0;
    }
    if (func == "iff") return vals[0] == vals[1] ? 1 : 0;
    if (func == "if") return vals[0] ? vals[1] : vals[2];

    return 0;
}

// Convert XML predicate tree to string expression
std::string xml_to_expr(const XMLElement* node) {
    std::string tag = local_name(node->Name());

    if (tag == "var" || tag == "integer" || tag == "value") {
        const char* t = node->GetText();
        return t ? std::string(t) : "0";
    }

    std::vector<std::string> children;
    for (auto c = node->FirstChildElement(); c; c = c->NextSiblingElement()) {
        std::string ctag = local_name(c->Name());
        if (ctag != "parameters")
            children.push_back(xml_to_expr(c));
    }

    if (children.empty()) return tag;
    std::string result = tag + "(";
    for (size_t i = 0; i < children.size(); ++i) {
        if (i > 0) result += ", ";
        result += children[i];
    }
    result += ")";
    return result;
}

// Evaluate predicate over all domain combinations → produce allowed tuples
std::vector<Tuple> evaluate_predicate(const std::string& expr,
                                       const std::vector<std::string>& var_names,
                                       const std::vector<std::vector<int>>& domains) {
    std::vector<Tuple> result;
    if (var_names.empty() || domains.empty()) return result;

    // Compute domain sizes and total combinations
    size_t total = 1;
    for (auto& d : domains) {
        total *= d.size();
        if (total > 10000000) return result; // Safety limit
    }

    int n = static_cast<int>(var_names.size());
    std::vector<int> indices(n, 0);

    for (size_t iter = 0; iter < total; ++iter) {
        VarDict vars;
        Tuple t(n);
        for (int i = 0; i < n; ++i) {
            t[i] = domains[i][indices[i]];
            vars[var_names[i]] = t[i];
        }

        try {
            if (eval_expr(expr, vars))
                result.push_back(std::move(t));
        } catch (...) {}

        // Increment odometer
        for (int i = n - 1; i >= 0; --i) {
            ++indices[i];
            if (indices[i] < static_cast<int>(domains[i].size())) break;
            indices[i] = 0;
        }
    }
    return result;
}

// ── Collect all elements by local tag name ────────────────────────────────────
void collect_elements(const XMLElement* root,
                      const std::string& target,
                      std::vector<const XMLElement*>& out) {
    if (!root) return;
    if (local_name(root->Name()) == target)
        out.push_back(root);
    for (auto c = root->FirstChildElement(); c; c = c->NextSiblingElement())
        collect_elements(c, target, out);
}

} // anonymous namespace

// ═══════════════════════════════════════════════════════════════════════════════
//  Main parser entry point
// ═══════════════════════════════════════════════════════════════════════════════
CSPInstance parse_xcsp2(const std::string& filepath) {
    CSPInstance csp;
    XMLDocument doc;

    if (doc.LoadFile(filepath.c_str()) != XML_SUCCESS) {
        std::cerr << "  [Parser] Error loading XML: " << filepath << "\n";
        return csp;
    }

    auto* root = doc.RootElement();
    if (!root) {
        std::cerr << "  [Parser] Empty XML document.\n";
        return csp;
    }

    // Collect elements
    std::vector<const XMLElement*> dom_nodes, var_nodes, rel_nodes, pred_nodes, ctr_nodes;
    collect_elements(root, "domain",     dom_nodes);
    collect_elements(root, "variable",   var_nodes);
    collect_elements(root, "relation",   rel_nodes);
    collect_elements(root, "predicate",  pred_nodes);
    collect_elements(root, "constraint", ctr_nodes);

    // ── 1. Domains ────────────────────────────────────────────────────────────
    std::unordered_map<std::string, std::vector<int>> domain_map;
    for (auto* d : dom_nodes) {
        std::string id = get_id(d);
        if (id.empty()) continue;
        const char* text = d->GetText();
        if (text)
            domain_map[id] = parse_domain_values(text);
    }

    // ── 2. Variables ──────────────────────────────────────────────────────────
    std::unordered_map<std::string, std::vector<int>> var_domains;
    for (auto* v : var_nodes) {
        std::string name = get_id(v);
        if (name.empty()) continue;
        std::string dom_ref = get_attr(v, "domain");
        std::vector<int> dom;
        if (!dom_ref.empty() && domain_map.count(dom_ref))
            dom = domain_map[dom_ref];
        else {
            const char* text = v->GetText();
            if (text) dom = parse_domain_values(text);
        }
        csp.add_variable(name, dom);
        var_domains[name] = dom;
    }

    // ── 3. Relations ──────────────────────────────────────────────────────────
    struct RelData { std::string semantics; std::vector<Tuple> tuples; };
    std::unordered_map<std::string, RelData> relations;
    for (auto* r : rel_nodes) {
        std::string id = get_id(r);
        if (id.empty()) continue;
        std::string sem = get_attr(r, "semantics", "supports");
        const char* text = r->GetText();
        std::vector<Tuple> tups;
        if (text) tups = parse_tuples(text);
        relations[id] = {sem, tups};
    }

    // ── 4. Predicates ─────────────────────────────────────────────────────────
    std::unordered_map<std::string, std::string> predicates;
    for (auto* p : pred_nodes) {
        std::string id = get_id(p);
        if (id.empty()) continue;
        // Find <expression> child
        for (auto c = p->FirstChildElement(); c; c = c->NextSiblingElement()) {
            if (local_name(c->Name()) == "expression") {
                auto* func = c->FirstChildElement();
                if (func) {
                    // Skip <functional> wrapper if present
                    std::string ftag = local_name(func->Name());
                    if (ftag == "functional") {
                        const char* text = func->GetText();
                        if (text) predicates[id] = std::string(text);
                    } else {
                        predicates[id] = xml_to_expr(func);
                    }
                }
                break;
            }
        }
    }

    // ── 5. Constraints ────────────────────────────────────────────────────────
    int conflicts_cnt = 0, supports_cnt = 0, pred_cnt = 0;

    for (auto* ct : ctr_nodes) {
        std::string name = get_id(ct);
        if (name.empty()) name = "C" + std::to_string(csp.num_constraints());

        std::string scope_str = get_attr(ct, "scope");
        // Parse scope
        std::vector<std::string> scope_names;
        {
            std::replace(scope_str.begin(), scope_str.end(), ',', ' ');
            std::istringstream ss(scope_str);
            std::string tok;
            while (ss >> tok) scope_names.push_back(tok);
        }
        if (scope_names.empty()) continue;

        std::string ref = get_attr(ct, "reference");
        std::string semantics = "supports";
        std::vector<Tuple> tuples;

        if (!ref.empty()) {
            std::string clean_ref = ref;
            if (!clean_ref.empty() && clean_ref[0] == '#')
                clean_ref = clean_ref.substr(1);

            // Try relations
            auto rit = relations.find(clean_ref);
            if (rit == relations.end()) rit = relations.find(ref);

            if (rit != relations.end()) {
                semantics = rit->second.semantics;
                tuples = rit->second.tuples;
            } else {
                // Try predicates
                auto pit = predicates.find(clean_ref);
                if (pit == predicates.end()) pit = predicates.find(ref);

                if (pit != predicates.end()) {
                    std::vector<std::vector<int>> scope_doms;
                    bool ok = true;
                    for (auto& sn : scope_names) {
                        auto dit = var_domains.find(sn);
                        if (dit == var_domains.end()) { ok = false; break; }
                        scope_doms.push_back(dit->second);
                    }
                    if (ok) {
                        tuples = evaluate_predicate(pit->second, scope_names, scope_doms);
                        ++pred_cnt;
                    }
                }
            }
        }

        // Local semantics override
        std::string local_sem = get_attr(ct, "semantics");
        if (!local_sem.empty()) semantics = local_sem;

        // Inline tuples if no reference
        if (ref.empty()) {
            for (auto c = ct->FirstChildElement(); c; c = c->NextSiblingElement()) {
                if (local_name(c->Name()) == "tuples") {
                    const char* text = c->GetText();
                    if (text) tuples = parse_tuples(text);
                    break;
                }
            }
        }

        // Handle conflict semantics → invert to supports
        std::string sem_lower = semantics;
        std::transform(sem_lower.begin(), sem_lower.end(), sem_lower.begin(), ::tolower);

        if (sem_lower == "conflicts" || sem_lower == "conflict") {
            ++conflicts_cnt;
            std::set<Tuple> conflict_set(tuples.begin(), tuples.end());
            std::vector<std::vector<int>> scope_doms;
            bool ok = true;
            for (auto& sn : scope_names) {
                auto dit = var_domains.find(sn);
                if (dit == var_domains.end()) { ok = false; break; }
                scope_doms.push_back(dit->second);
            }
            if (!ok) continue;

            // Generate all combinations and filter out conflicts
            tuples.clear();
            int n = static_cast<int>(scope_names.size());
            std::vector<int> indices(n, 0);
            size_t total = 1;
            for (auto& d : scope_doms) total *= d.size();

            for (size_t iter = 0; iter < total; ++iter) {
                Tuple t(n);
                for (int i = 0; i < n; ++i)
                    t[i] = scope_doms[i][indices[i]];
                if (conflict_set.find(t) == conflict_set.end())
                    tuples.push_back(std::move(t));
                // Increment
                for (int i = n - 1; i >= 0; --i) {
                    ++indices[i];
                    if (indices[i] < static_cast<int>(scope_doms[i].size())) break;
                    indices[i] = 0;
                }
            }
        } else {
            ++supports_cnt;
        }

        if (!tuples.empty()) {
            csp.add_constraint(name, scope_names, tuples);
        }
    }

    std::cout << "  [Parser] " << conflicts_cnt << " conflicts, "
              << supports_cnt << " supports, " << pred_cnt << " predicates.\n";
    return csp;
}

} // namespace hyb
