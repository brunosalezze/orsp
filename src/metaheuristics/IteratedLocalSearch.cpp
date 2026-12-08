/**
 * @file IteratedLocalSearch.cpp
 * @brief Iterated Local Search of the paper (Algorithm "Iterated Local Search"), port of ILS.h
 *        of RKO v1.0 with its offline parameters (the Q-learning control was not used).
 */

#include "metaheuristics/Metaheuristics.h"
#include "rko/LocalSearch.h"
#include "rko/Operators.h"

namespace metaheuristics {

void runIteratedLocalSearch(rko::SearchContext& context) {
    const rko::IlsParameters& parameters = context.parameters().ils;

    rko::Solution best = context.randomSolution();
    rko::rvnd(context, best);
    rko::Solution candidate;

    long long iteration = 0;
    long long lastImprovement = 0;
    while (!context.stop()) {
        ++iteration;
        candidate = best;
        rko::shake(context, candidate, parameters.betaMin, parameters.betaMax);
        context.evaluate(candidate);
        rko::rvnd(context, candidate);

        if (candidate.cost < best.cost) {
            std::swap(best, candidate);
            lastImprovement = iteration;
            context.offerToPool(best);
        }

        // History: restart from a random solution after a long stagnation (RKO v1.0).
        if (iteration - lastImprovement > parameters.restartIterations) {
            best = context.randomSolution();
            lastImprovement = iteration;
        }
    }
}

}  // namespace metaheuristics
