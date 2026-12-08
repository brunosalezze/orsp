#pragma once
/**
 * @file LocalSearch.h
 * @brief Problem-independent local searches of RKO and the RVND that combines them
 *        (paper, Sections 4.1.3 to 4.1.7 and the Appendix).
 *
 * Every search works in place: on return the solution holds the best keys found and their
 * cost, which is never worse than the cost on entry. All of them check the stopping rule
 * after every evaluation, so a run never exceeds its time limit by more than one decode
 * (the original searches only checked it between neighbourhoods).
 *
 * The searches keep only one copy of the keys: a rejected move is undone instead of copying
 * the whole best solution back (same result, less memory traffic).
 */

#include "rko/SearchContext.h"
#include "rko/Solution.h"

namespace rko {

/**
 * @brief Swap local search: tries to exchange every pair of keys, visiting the positions in
 *        random order and keeping each exchange that lowers the cost (n(n-1)/2 evaluations).
 * @param solution Evaluated solution, improved in place.
 */
void swapSearch(SearchContext& context, Solution& solution);

/**
 * @brief Mirror local search: replaces every key, in random order, by its complement 1 - key,
 *        keeping the changes that lower the cost (n evaluations).
 */
void mirrorSearch(SearchContext& context, Solution& solution);

/**
 * @brief Farey local search: for every key (random order) and every interval between two
 *        consecutive terms of the Farey sequence of order 7, tries a uniform value in that
 *        interval, keeping the changes that lower the cost (18 n evaluations).
 */
void fareySearch(SearchContext& context, Solution& solution);

/**
 * @brief Nelder-Mead local search on a simplex made of the solution and two different random
 *        members of the elite pool, using blending (rho = 0.5, mu = 0.02) to compute the
 *        centroid, reflection, expansion, contraction and shrink points.
 *
 * Runs max(1, floor(n e^-2)) iterations and keeps the best point evaluated if it is better
 * than the solution. Does nothing when the pool has fewer than two members.
 */
void nelderMeadSearch(SearchContext& context, Solution& solution);

/**
 * @brief Randomized Variable Neighbourhood Descent over the neighbourhoods listed in the
 *        parameters (all four in the paper).
 *
 * Repeatedly picks a random neighbourhood from the list and searches it; an improvement
 * restores the full list, a failure removes that neighbourhood. Stops when the list is empty
 * or after iterationsPerNeighborhood x (number of neighbourhoods) searches.
 * Marks the solution as searched.
 */
void rvnd(SearchContext& context, Solution& solution);

/// Searches one neighbourhood (dispatches to the functions above).
void searchNeighborhood(SearchContext& context, Neighborhood neighborhood, Solution& solution);

/**
 * @brief Fills the elite pool with improved random solutions (CretePoolSolutions of RKO).
 *
 * Creates Parameters::poolSize random solutions and improves each with the Farey local
 * search; a solution whose cost is already in the pool is shaken (beta in [0.1, 0.3]) once
 * to diversify the pool. Stops early if the run must stop.
 */
void createInitialPool(SearchContext& context);

}  // namespace rko
