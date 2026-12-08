/**
 * @file SimulatedAnnealing.cpp
 * @brief Simulated Annealing of the paper (Algorithm "Simulated Annealing").
 *
 * Differences from SA.h of RKO v1.0, all following the paper:
 *  - after each temperature the CURRENT solution is improved by RVND (A <- RVND(A)); RKO v1.0
 *    applied only Nelder-Mead to a copy, so the result never guided the annealing;
 *  - a neighbour with the same cost is accepted directly (Delta E <= 0); RKO accepted it
 *    through the Metropolis test, whose probability is 1, so the behaviour is the same.
 * The Q-learning control of RKO v1.0's SA is not used by the paper and was not ported.
 */

#include "metaheuristics/Metaheuristics.h"
#include "rko/LocalSearch.h"
#include "rko/Operators.h"

#include <cmath>

namespace metaheuristics {

void runSimulatedAnnealing(rko::SearchContext& context) {
    const rko::SaParameters& parameters = context.parameters().sa;
    util::Random& rng = context.rng();

    rko::Solution current = context.randomSolution();
    rko::Solution best = current;
    rko::Solution neighbor;

    bool reannealing = false;
    while (!context.stop()) {
        double temperature = parameters.initialTemperature * (reannealing ? parameters.reannealingFactor : 1.0);
        while (temperature > parameters.finalTemperature && !context.stop()) {
            for (int iteration = 0; iteration < parameters.iterationsPerTemperature && !context.stop(); ++iteration) {
                neighbor = current;
                rko::shake(context, neighbor, parameters.betaMin, parameters.betaMax);
                context.evaluate(neighbor);
                const double delta = neighbor.cost - current.cost;
                if (delta <= 0.0) {
                    std::swap(current, neighbor);
                    if (current.cost < best.cost) {
                        best = current;
                        context.offerToPool(best);
                    }
                } else if (rng.uniform() < std::exp(-delta / temperature)) {
                    std::swap(current, neighbor);
                }
            }
            temperature *= parameters.coolingRate;

            rko::rvnd(context, current);
            if (current.cost < best.cost) {
                best = current;
                context.offerToPool(best);
            }
        }
        reannealing = true;
    }
}

}  // namespace metaheuristics
