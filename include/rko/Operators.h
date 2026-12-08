#pragma once
/**
 * @file Operators.h
 * @brief Problem-independent random-key operators of RKO: shaking and blending
 *        (paper, Section 4.1 and Algorithms "Shaking method" and "Blending method").
 */

#include "rko/SearchContext.h"
#include "rko/Solution.h"

#include <vector>

namespace rko {

/**
 * @brief Perturbs a solution with random moves (ShakeSolution of RKO).
 *
 * Draws a rate beta uniformly in [betaMin, betaMax] and applies floor(beta * n) + 1 moves.
 * Each move is drawn uniformly among the moves enabled in Parameters::shakingMoves:
 *  - Random: key i receives a new uniform value in [0, 1);
 *  - Mirror: key i receives its complement 1 - key i;
 *  - Swap: keys i and j (both random) exchange values;
 *  - Swap neighbor: keys i and i + 1 exchange values.
 *
 * Only the keys change: the caller must evaluate the solution afterwards.
 * @param context Worker context (random numbers and parameters).
 * @param solution Solution changed in place; its cost becomes stale.
 */
void shake(SearchContext& context, Solution& solution, double betaMin, double betaMax);

/**
 * @brief Blending of two solutions (uniform crossover with mutation and complement).
 *
 * For every key i, with probability @p mu the child receives a new random key; otherwise it
 * inherits a[i] with probability @p rho, or else b[i] (factor = +1) or 1 - b[i] (factor = -1).
 * BRKGA uses it as its crossover (factor +1, rho = rho_e, mu = mu); Nelder-Mead uses it with
 * rho = 0.5 and mu = 0.02 to build its simplex points.
 *
 * @param[out] child Receives the new keys (resized as needed; cost and flags are reset).
 */
void blend(SearchContext& context, const Solution& a, const Solution& b, int factor, double rho, double mu,
           Solution& child);

}  // namespace rko
