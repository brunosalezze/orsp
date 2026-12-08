#include "metaheuristics/Metaheuristics.h"

#include "util/Text.h"

#include <format>

namespace metaheuristics {

std::string_view methodName(Method method) {
    switch (method) {
        case Method::BrkgaQl: return "brkga-ql";
        case Method::Brkga: return "brkga";
        case Method::SimulatedAnnealing: return "sa";
        case Method::IteratedLocalSearch: return "ils";
    }
    return "unknown";
}

Method parseMethod(std::string_view name) {
    const std::string lower = util::toLower(util::trim(name));
    if (lower == "brkga-ql" || lower == "brkgaql" || lower == "brkga_ql") return Method::BrkgaQl;
    if (lower == "brkga") return Method::Brkga;
    if (lower == "sa") return Method::SimulatedAnnealing;
    if (lower == "ils") return Method::IteratedLocalSearch;
    throw util::ParseError(std::format("unknown method '{}' (use brkga-ql, brkga, sa or ils)", name));
}

void runMethod(Method method, rko::SearchContext& context) {
    switch (method) {
        case Method::BrkgaQl: runBrkga(context, true); break;
        case Method::Brkga: runBrkga(context, false); break;
        case Method::SimulatedAnnealing: runSimulatedAnnealing(context); break;
        case Method::IteratedLocalSearch: runIteratedLocalSearch(context); break;
    }
}

}  // namespace metaheuristics
