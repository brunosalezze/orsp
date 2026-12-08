#include "rko/LocalSearch.h"

#include "rko/Operators.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace rko {

namespace {

/// Farey sequence of order 7 (paper, Section 4.1.6), as exact fractions.
constexpr std::array<double, 19> kFarey7 = {0.0,       1.0 / 7.0, 1.0 / 6.0, 1.0 / 5.0, 1.0 / 4.0, 2.0 / 7.0, 1.0 / 3.0,
                                            2.0 / 5.0, 3.0 / 7.0, 1.0 / 2.0, 4.0 / 7.0, 3.0 / 5.0, 2.0 / 3.0, 5.0 / 7.0,
                                            3.0 / 4.0, 4.0 / 5.0, 5.0 / 6.0, 6.0 / 7.0, 1.0};

/// Evaluates the solution after a move; keeps the move if it lowers @p bestCost.
/// @return true if the move was kept.
bool acceptIfBetter(SearchContext& context, Solution& solution, double& bestCost) {
    const double cost = context.evaluate(solution);
    if (cost < bestCost) {
        bestCost = cost;
        return true;
    }
    return false;
}

/// Sorts the three simplex points by cost (best first).
void sortSimplex(Solution& x1, Solution& x2, Solution& x3) {
    if (x1.cost > x2.cost) std::swap(x1, x2);
    if (x1.cost > x3.cost) std::swap(x1, x3);
    if (x2.cost > x3.cost) std::swap(x2, x3);
}

}  // namespace

void swapSearch(SearchContext& context, Solution& solution) {
    const std::vector<int>& order = context.shuffledOrder();
    std::vector<double>& keys = solution.keys;
    const std::size_t n = keys.size();
    double bestCost = solution.cost;
    for (std::size_t i = 0; i + 1 < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            if (context.stop()) {
                solution.cost = bestCost;
                return;
            }
            double& a = keys[static_cast<std::size_t>(order[i])];
            double& b = keys[static_cast<std::size_t>(order[j])];
            std::swap(a, b);
            if (!acceptIfBetter(context, solution, bestCost)) std::swap(a, b);
        }
    }
    solution.cost = bestCost;
}

void mirrorSearch(SearchContext& context, Solution& solution) {
    const std::vector<int>& order = context.shuffledOrder();
    double bestCost = solution.cost;
    for (int index : order) {
        if (context.stop()) break;
        double& key = solution.keys[static_cast<std::size_t>(index)];
        const double old = key;
        key = util::mirrorKey(old);
        if (!acceptIfBetter(context, solution, bestCost)) key = old;
    }
    solution.cost = bestCost;
}

void fareySearch(SearchContext& context, Solution& solution) {
    const std::vector<int>& order = context.shuffledOrder();
    util::Random& rng = context.rng();
    double bestCost = solution.cost;
    for (int index : order) {
        double& key = solution.keys[static_cast<std::size_t>(index)];
        for (std::size_t j = 0; j + 1 < kFarey7.size(); ++j) {
            if (context.stop()) {
                solution.cost = bestCost;
                return;
            }
            const double old = key;
            key = rng.uniform(kFarey7[j], kFarey7[j + 1]);
            if (!acceptIfBetter(context, solution, bestCost)) key = old;
        }
    }
    solution.cost = bestCost;
}

void nelderMeadSearch(SearchContext& context, Solution& solution) {
    Solution x1 = solution;
    Solution x2;
    Solution x3;
    if (!context.shared().pool().sampleTwo(context.rng(), x2, x3)) return;

    const double rho = context.parameters().localSearch.nelderMeadRho;
    const double mu = context.parameters().localSearch.nelderMeadMu;
    Solution best = solution;
    Solution x0, xr, xe, xc;

    // Builds a point by blending, evaluates it and remembers it if it is the best so far.
    auto point = [&](const Solution& a, const Solution& b, int factor, Solution& out) {
        blend(context, a, b, factor, rho, mu, out);
        context.evaluate(out);
        if (out.cost < best.cost) best = out;
    };

    sortSimplex(x1, x2, x3);
    point(x1, x2, 1, x0);  // centroid

    const int n = static_cast<int>(solution.keys.size());
    const int maxIterations = std::max(1, static_cast<int>(n * std::exp(-2.0)));
    for (int iteration = 0; iteration < maxIterations && !context.stop(); ++iteration) {
        bool shrink = false;
        point(x0, x3, -1, xr);  // reflection
        if (xr.cost < x1.cost) {
            point(xr, x0, -1, xe);  // expansion
            x3 = xe.cost < xr.cost ? xe : xr;
        } else if (xr.cost < x2.cost) {
            x3 = xr;
        } else if (xr.cost < x3.cost) {
            point(xr, x0, 1, xc);  // outside contraction
            if (xc.cost < xr.cost) x3 = xc;
            else shrink = true;
        } else {
            point(x0, x3, 1, xc);  // inside contraction
            if (xc.cost < x3.cost) x3 = xc;
            else shrink = true;
        }
        if (shrink) {
            point(x1, x2, 1, x2);
            point(x1, x3, 1, x3);
        }
        sortSimplex(x1, x2, x3);
        point(x1, x2, 1, x0);  // new centroid
    }

    if (best.cost < solution.cost) {
        solution.keys = std::move(best.keys);
        solution.cost = best.cost;
    }
}

void searchNeighborhood(SearchContext& context, Neighborhood neighborhood, Solution& solution) {
    switch (neighborhood) {
        case Neighborhood::Swap: swapSearch(context, solution); break;
        case Neighborhood::Mirror: mirrorSearch(context, solution); break;
        case Neighborhood::NelderMead: nelderMeadSearch(context, solution); break;
        case Neighborhood::Farey: fareySearch(context, solution); break;
    }
}

void rvnd(SearchContext& context, Solution& solution) {
    const LocalSearchParameters& parameters = context.parameters().localSearch;
    const std::vector<Neighborhood>& all = parameters.neighborhoods;
    std::vector<Neighborhood> list = all;
    const int maxIterations = parameters.iterationsPerNeighborhood * static_cast<int>(all.size());
    for (int iteration = 0; iteration < maxIterations && !list.empty() && !context.stop(); ++iteration) {
        const double before = solution.cost;
        const auto position = static_cast<std::size_t>(context.rng().integer(0, static_cast<int>(list.size()) - 1));
        searchNeighborhood(context, list[position], solution);
        if (solution.cost < before) {
            list = all;
        } else {
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(position));
        }
    }
    solution.searched = true;
}

void createInitialPool(SearchContext& context) {
    ElitePool& pool = context.shared().pool();
    for (int i = 0; i < pool.capacity() && !context.stop(); ++i) {
        Solution solution = context.randomSolution();
        fareySearch(context, solution);
        if (!pool.insert(solution)) {
            // Same cost as a member (or the pool is full of better ones): diversify once.
            shake(context, solution, 0.1, 0.3);
            context.evaluate(solution);
            pool.insert(solution);
        }
    }
}

}  // namespace rko
