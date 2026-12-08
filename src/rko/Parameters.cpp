#include "rko/Parameters.h"

#include "util/Text.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <functional>

namespace rko {

namespace {

using util::ParseError;

/// @return The values separated by commas, e.g. "0.1,0.15,0.2" (inverse of parseList).
std::string join(const std::vector<double>& values) {
    std::string text;
    for (double value : values) text += (text.empty() ? "" : ",") + std::format("{}", value);
    return text;
}

/// @return The comma-separated numbers of @p text. @throws ParseError naming @p key if one is invalid or none is given.
std::vector<double> parseList(std::string_view text, std::string_view key) {
    std::vector<double> values;
    for (const std::string& field : util::split(text, ',')) values.push_back(util::parseDouble(field, key));
    if (values.empty()) throw ParseError(std::format("{}: the list is empty", key));
    return values;
}

/// @return @p text as a number in [0, 1]. @throws ParseError naming @p key otherwise.
double parseProbability(std::string_view text, std::string_view key) {
    const double value = util::parseDouble(text, key);
    if (value < 0.0 || value > 1.0) throw ParseError(std::format("{}: {} is not in [0, 1]", key, value));
    return value;
}

/// @return @p text as an integer >= 1. @throws ParseError naming @p key otherwise.
int parsePositive(std::string_view text, std::string_view key) {
    const int value = util::parseInt(text, key);
    if (value < 1) throw ParseError(std::format("{}: must be at least 1", key));
    return value;
}

/// @return true for 1/true/on/yes and false for 0/false/off/no (any case). @throws ParseError otherwise.
bool parseBool(std::string_view text, std::string_view key) {
    const std::string value = util::toLower(util::trim(text));
    if (value == "1" || value == "true" || value == "on" || value == "yes") return true;
    if (value == "0" || value == "false" || value == "off" || value == "no") return false;
    throw ParseError(std::format("{}: expected true/false but found '{}'", key, text));
}

/// One configurable parameter: its name, how to print it and how to set it.
struct Entry {
    std::string_view key;
    std::function<std::string(const Parameters&)> get;
    std::function<void(Parameters&, std::string_view)> set;
};

/// @return The table of every configurable parameter, in the order printed by --list-params.
///         Each setter validates the value before storing it, so a rejected value changes nothing.
const std::vector<Entry>& entries() {
    static const std::vector<Entry> table = {
        {"brkga.q_learning", [](const Parameters& p) { return std::string(p.brkga.qLearning ? "true" : "false"); },
         [](Parameters& p, std::string_view v) { p.brkga.qLearning = parseBool(v, "brkga.q_learning"); }},
        {"brkga.local_search", [](const Parameters& p) { return std::string(p.brkga.localSearch ? "true" : "false"); },
         [](Parameters& p, std::string_view v) { p.brkga.localSearch = parseBool(v, "brkga.local_search"); }},
        {"brkga.p", [](const Parameters& p) { return std::format("{}", p.brkga.populationSize); },
         [](Parameters& p, std::string_view v) {
             const int size = util::parseInt(v, "brkga.p");
             if (size < 2) throw ParseError("brkga.p must be at least 2");
             p.brkga.populationSize = size;
         }},
        {"brkga.pe", [](const Parameters& p) { return std::format("{}", p.brkga.eliteFraction); },
         [](Parameters& p, std::string_view v) { p.brkga.eliteFraction = parseProbability(v, "brkga.pe"); }},
        {"brkga.pm", [](const Parameters& p) { return std::format("{}", p.brkga.mutationRate); },
         [](Parameters& p, std::string_view v) { p.brkga.mutationRate = parseProbability(v, "brkga.pm"); }},
        {"brkga.rhoe", [](const Parameters& p) { return std::format("{}", p.brkga.eliteInheritance); },
         [](Parameters& p, std::string_view v) { p.brkga.eliteInheritance = parseProbability(v, "brkga.rhoe"); }},
        {"brkga.p_states", [](const Parameters& p) { return join(p.brkga.populationStates); },
         [](Parameters& p, std::string_view v) {
             std::vector<double> sizes = parseList(v, "brkga.p_states");
             for (double size : sizes) {
                 if (size < 2) throw ParseError("brkga.p_states: population sizes must be at least 2");
             }
             p.brkga.populationStates = std::move(sizes);
         }},
        {"brkga.pe_states", [](const Parameters& p) { return join(p.brkga.eliteStates); },
         [](Parameters& p, std::string_view v) { p.brkga.eliteStates = parseList(v, "brkga.pe_states"); }},
        {"brkga.pm_states", [](const Parameters& p) { return join(p.brkga.mutationStates); },
         [](Parameters& p, std::string_view v) { p.brkga.mutationStates = parseList(v, "brkga.pm_states"); }},
        {"brkga.rhoe_states", [](const Parameters& p) { return join(p.brkga.inheritanceStates); },
         [](Parameters& p, std::string_view v) { p.brkga.inheritanceStates = parseList(v, "brkga.rhoe_states"); }},
        {"brkga.discount", [](const Parameters& p) { return std::format("{}", p.brkga.discountFactor); },
         [](Parameters& p, std::string_view v) { p.brkga.discountFactor = parseProbability(v, "brkga.discount"); }},
        {"brkga.min_learning_rate", [](const Parameters& p) { return std::format("{}", p.brkga.minLearningRate); },
         [](Parameters& p, std::string_view v) { p.brkga.minLearningRate = parseProbability(v, "brkga.min_learning_rate"); }},
        {"brkga.min_epsilon", [](const Parameters& p) { return std::format("{}", p.brkga.minEpsilon); },
         [](Parameters& p, std::string_view v) { p.brkga.minEpsilon = parseProbability(v, "brkga.min_epsilon"); }},
        {"brkga.stagnation", [](const Parameters& p) { return std::format("{}", p.brkga.stagnationGenerations); },
         [](Parameters& p, std::string_view v) { p.brkga.stagnationGenerations = parsePositive(v, "brkga.stagnation"); }},
        {"brkga.similarity", [](const Parameters& p) { return std::format("{}", p.brkga.similarityThreshold); },
         [](Parameters& p, std::string_view v) { p.brkga.similarityThreshold = util::parseDouble(v, "brkga.similarity"); }},
        {"brkga.rvnd_representatives", [](const Parameters& p) { return std::format("{}", p.brkga.rvndRepresentatives); },
         [](Parameters& p, std::string_view v) { p.brkga.rvndRepresentatives = util::parseInt(v, "brkga.rvnd_representatives"); }},
        {"brkga.shaking_beta_min", [](const Parameters& p) { return std::format("{}", p.brkga.shakingBetaMin); },
         [](Parameters& p, std::string_view v) { p.brkga.shakingBetaMin = parseProbability(v, "brkga.shaking_beta_min"); }},
        {"brkga.shaking_beta_max", [](const Parameters& p) { return std::format("{}", p.brkga.shakingBetaMax); },
         [](Parameters& p, std::string_view v) { p.brkga.shakingBetaMax = parseProbability(v, "brkga.shaking_beta_max"); }},
        {"sa.iterations", [](const Parameters& p) { return std::format("{}", p.sa.iterationsPerTemperature); },
         [](Parameters& p, std::string_view v) { p.sa.iterationsPerTemperature = parsePositive(v, "sa.iterations"); }},
        {"sa.alpha", [](const Parameters& p) { return std::format("{}", p.sa.coolingRate); },
         [](Parameters& p, std::string_view v) {
             const double alpha = util::parseDouble(v, "sa.alpha");
             if (alpha <= 0.0 || alpha >= 1.0) throw ParseError("sa.alpha must be in (0, 1)");
             p.sa.coolingRate = alpha;
         }},
        {"sa.beta_min", [](const Parameters& p) { return std::format("{}", p.sa.betaMin); },
         [](Parameters& p, std::string_view v) { p.sa.betaMin = parseProbability(v, "sa.beta_min"); }},
        {"sa.beta_max", [](const Parameters& p) { return std::format("{}", p.sa.betaMax); },
         [](Parameters& p, std::string_view v) { p.sa.betaMax = parseProbability(v, "sa.beta_max"); }},
        {"sa.t0", [](const Parameters& p) { return std::format("{}", p.sa.initialTemperature); },
         [](Parameters& p, std::string_view v) { p.sa.initialTemperature = util::parseDouble(v, "sa.t0"); }},
        {"sa.t_final", [](const Parameters& p) { return std::format("{}", p.sa.finalTemperature); },
         [](Parameters& p, std::string_view v) { p.sa.finalTemperature = util::parseDouble(v, "sa.t_final"); }},
        {"sa.reannealing", [](const Parameters& p) { return std::format("{}", p.sa.reannealingFactor); },
         [](Parameters& p, std::string_view v) { p.sa.reannealingFactor = parseProbability(v, "sa.reannealing"); }},
        {"ils.beta_min", [](const Parameters& p) { return std::format("{}", p.ils.betaMin); },
         [](Parameters& p, std::string_view v) { p.ils.betaMin = parseProbability(v, "ils.beta_min"); }},
        {"ils.beta_max", [](const Parameters& p) { return std::format("{}", p.ils.betaMax); },
         [](Parameters& p, std::string_view v) { p.ils.betaMax = parseProbability(v, "ils.beta_max"); }},
        {"ils.restart", [](const Parameters& p) { return std::format("{}", p.ils.restartIterations); },
         [](Parameters& p, std::string_view v) { p.ils.restartIterations = parsePositive(v, "ils.restart"); }},
        {"rvnd.neighborhoods",
         [](const Parameters& p) {
             std::string text;
             for (Neighborhood n : p.localSearch.neighborhoods) text += (text.empty() ? "" : ",") + std::string(neighborhoodName(n));
             return text;
         },
         [](Parameters& p, std::string_view v) { p.localSearch.neighborhoods = parseNeighborhoods(v); }},
        {"rvnd.iterations_per_neighborhood",
         [](const Parameters& p) { return std::format("{}", p.localSearch.iterationsPerNeighborhood); },
         [](Parameters& p, std::string_view v) {
             p.localSearch.iterationsPerNeighborhood = parsePositive(v, "rvnd.iterations_per_neighborhood");
         }},
        {"nelder_mead.rho", [](const Parameters& p) { return std::format("{}", p.localSearch.nelderMeadRho); },
         [](Parameters& p, std::string_view v) { p.localSearch.nelderMeadRho = parseProbability(v, "nelder_mead.rho"); }},
        {"nelder_mead.mu", [](const Parameters& p) { return std::format("{}", p.localSearch.nelderMeadMu); },
         [](Parameters& p, std::string_view v) { p.localSearch.nelderMeadMu = parseProbability(v, "nelder_mead.mu"); }},
        {"shaking.moves", [](const Parameters& p) { return shakingMovesName(p.shakingMoves); },
         [](Parameters& p, std::string_view v) { p.shakingMoves = parseShakingMoves(v); }},
        {"pool.size", [](const Parameters& p) { return std::format("{}", p.poolSize); },
         [](Parameters& p, std::string_view v) { p.poolSize = parsePositive(v, "pool.size"); }},
    };
    return table;
}

}  // namespace

void Parameters::set(std::string_view key, std::string_view value) {
    const std::string name = util::toLower(util::trim(key));
    for (const Entry& entry : entries()) {
        if (entry.key == name) {
            entry.set(*this, util::trim(value));
            return;
        }
    }
    throw ParseError(std::format("unknown parameter '{}' (run with --list-params to see all parameters)", key));
}

void Parameters::load(const std::string& path) {
    std::ifstream file(path);
    if (!file) throw ParseError(std::format("cannot open parameter file '{}'", path));
    std::string line;
    int number = 0;
    while (std::getline(file, line)) {
        ++number;
        const std::string_view content = util::trim(std::string_view(line).substr(0, line.find('#')));
        if (content.empty()) continue;
        const std::size_t equals = content.find('=');
        if (equals == std::string_view::npos) {
            throw ParseError(std::format("{}:{}: expected 'key = value'", path, number));
        }
        try {
            set(content.substr(0, equals), content.substr(equals + 1));
        } catch (const ParseError& error) {
            throw ParseError(std::format("{}:{}: {}", path, number, error.what()));
        }
    }
}

std::string Parameters::describe() const {
    std::string text;
    for (const Entry& entry : entries()) text += std::format("{} = {}\n", entry.key, entry.get(*this));
    return text;
}

std::string Parameters::differences(const Parameters& reference) const {
    std::string text;
    for (const Entry& entry : entries()) {
        const std::string value = entry.get(*this);
        if (value == entry.get(reference)) continue;
        if (!text.empty()) text += ';';
        text += std::format("{}={}", entry.key, value);
    }
    return text;
}

std::string_view neighborhoodName(Neighborhood neighborhood) {
    switch (neighborhood) {
        case Neighborhood::Swap: return "swap";
        case Neighborhood::Mirror: return "mirror";
        case Neighborhood::NelderMead: return "nelder-mead";
        case Neighborhood::Farey: return "farey";
    }
    return "unknown";
}

std::vector<Neighborhood> parseNeighborhoods(std::string_view text) {
    std::vector<Neighborhood> result;
    for (const std::string& field : util::split(text, ',')) {
        const std::string name = util::toLower(field);
        if (name == "swap") result.push_back(Neighborhood::Swap);
        else if (name == "mirror" || name == "invert") result.push_back(Neighborhood::Mirror);
        else if (name == "nelder-mead" || name == "nm") result.push_back(Neighborhood::NelderMead);
        else if (name == "farey") result.push_back(Neighborhood::Farey);
        else throw ParseError(std::format("unknown neighbourhood '{}' (use swap, mirror, nelder-mead, farey)", field));
    }
    if (result.empty()) throw ParseError("at least one neighbourhood is needed");
    return result;
}

unsigned parseShakingMoves(std::string_view text) {
    unsigned moves = 0;
    for (const std::string& field : util::split(text, ',')) {
        const std::string name = util::toLower(field);
        if (name == "random") moves |= kRandomMove;
        else if (name == "mirror" || name == "invert") moves |= kMirrorMove;
        else if (name == "swap") moves |= kSwapMove;
        else if (name == "swap-neighbor" || name == "swap_neighbor") moves |= kSwapNeighborMove;
        else if (name == "all") moves |= kAllShakingMoves;
        else throw ParseError(std::format("unknown shaking move '{}' (use random, mirror, swap, swap-neighbor)", field));
    }
    if (moves == 0) throw ParseError("at least one shaking move is needed");
    return moves;
}

std::string shakingMovesName(unsigned moves) {
    std::string text;
    const std::pair<unsigned, std::string_view> names[] = {
        {kRandomMove, "random"}, {kMirrorMove, "mirror"}, {kSwapMove, "swap"}, {kSwapNeighborMove, "swap-neighbor"}};
    for (const auto& [move, name] : names) {
        if ((moves & move) != 0) text += (text.empty() ? "" : ",") + std::string(name);
    }
    return text;
}

}  // namespace rko
