#include "rko/Operators.h"

#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <utility>

namespace rko {

void shake(SearchContext& context, Solution& solution, double betaMin, double betaMax) {
    util::Random& rng = context.rng();
    std::vector<double>& keys = solution.keys;
    const int n = static_cast<int>(keys.size());
    if (n == 0) return;

    // The enabled moves, so that each one is drawn with the same probability.
    std::array<ShakingMove, 4> moves{};
    int numMoves = 0;
    for (ShakingMove move : {kRandomMove, kMirrorMove, kSwapMove, kSwapNeighborMove}) {
        if ((context.parameters().shakingMoves & move) != 0) moves[static_cast<std::size_t>(numMoves++)] = move;
    }
    if (numMoves == 0) return;

    const double beta = rng.uniform(betaMin, betaMax);
    const int intensity = static_cast<int>(n * beta) + 1;
    for (int k = 0; k < intensity; ++k) {
        const ShakingMove move = moves[static_cast<std::size_t>(rng.integer(0, numMoves - 1))];
        switch (move) {
            case kRandomMove:
                keys[static_cast<std::size_t>(rng.integer(0, n - 1))] = rng.uniform();
                break;
            case kMirrorMove: {
                double& key = keys[static_cast<std::size_t>(rng.integer(0, n - 1))];
                key = util::mirrorKey(key);
                break;
            }
            case kSwapMove: {
                const int i = rng.integer(0, n - 1);
                const int j = rng.integer(0, n - 1);
                std::swap(keys[static_cast<std::size_t>(i)], keys[static_cast<std::size_t>(j)]);
                break;
            }
            case kSwapNeighborMove:
                if (n >= 2) {
                    const auto i = static_cast<std::size_t>(rng.integer(0, n - 2));
                    std::swap(keys[i], keys[i + 1]);
                }
                break;
            default:
                break;
        }
    }
    solution.searched = false;
}

void blend(SearchContext& context, const Solution& a, const Solution& b, int factor, double rho, double mu,
           Solution& child) {
    util::Random& rng = context.rng();
    const std::size_t n = a.keys.size();
    child.keys.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (rng.uniform() < mu) {
            child.keys[i] = rng.uniform();
        } else if (rng.uniform() < rho) {
            child.keys[i] = a.keys[i];
        } else {
            child.keys[i] = factor == 1 ? b.keys[i] : util::mirrorKey(b.keys[i]);
        }
    }
    child.cost = std::numeric_limits<double>::infinity();
    child.community = 0;
    child.promising = false;
    child.searched = false;
}

}  // namespace rko
