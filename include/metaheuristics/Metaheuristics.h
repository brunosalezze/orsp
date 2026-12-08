#pragma once
/**
 * @file Metaheuristics.h
 * @brief The three RKO metaheuristics of the paper (Section 4.3). Each one runs in one worker
 *        thread until the run's stopping rule is met; all results go through the
 *        SearchContext (best solution, elite pool, evaluation counter).
 */

#include "rko/SearchContext.h"

#include <string_view>

namespace metaheuristics {

/// Metaheuristic run by the workers.
enum class Method {
    BrkgaQl,             ///< BRKGA with Q-learning parameter control (paper's BRKGA-QL)
    Brkga,               ///< the same BRKGA with the fixed parameters of the paper ("BRKGA without Q-learning")
    SimulatedAnnealing,  ///< SA with shaking, Metropolis acceptance and RVND after each temperature
    IteratedLocalSearch, ///< ILS with shaking and RVND
};

/// @return The command-line name of a method ("brkga-ql", "brkga", "sa", "ils").
std::string_view methodName(Method method);

/// Parses a method name (case-insensitive). @throws util::ParseError for unknown names.
Method parseMethod(std::string_view name);

/**
 * @brief BRKGA-QL (paper, Algorithm "BRKGA-QL"), port of BRKGA_QL.cpp (case study) and
 *        BRKGA_CS.h (RKO v1.0).
 *
 * Each generation keeps the elite set, creates the other individuals by blending one elite
 * and one non-elite parent (rho = rho_e, mu = mu, factor = 1) and sorts the population. With
 * Q-learning, every parameter (|P|, p_e, mu, rho_e) has its own Q-table whose actions are the
 * parameter values; an epsilon-greedy policy picks the values of each generation, and the
 * tables are updated when the best fitness improves. After an improvement, or after
 * Parameters::brkga.stagnationGenerations generations without one, the elite set is clustered
 * (Pearson correlation graph + label propagation): community representatives are improved by
 * RVND (the best ones) or Nelder-Mead, and the other elite individuals are shaken. The
 * population restarts (keeping its best individual) after n generations without improvement.
 */
void runBrkga(rko::SearchContext& context, bool qLearning);

/**
 * @brief Simulated Annealing (paper, Algorithm "Simulated Annealing"), port of SA.h (RKO v1.0).
 *
 * At each temperature, SA_max neighbours are created by shaking the current solution and
 * accepted by the Metropolis criterion; then the temperature is multiplied by alpha and the
 * current solution is improved by RVND. When the temperature falls below T_final the
 * annealing restarts from T0 x reannealing factor.
 */
void runSimulatedAnnealing(rko::SearchContext& context);

/**
 * @brief Iterated Local Search (paper, Algorithm "Iterated Local Search"), port of ILS.h
 *        (RKO v1.0): shake the best solution, apply RVND, keep the result if it is better.
 *        After Parameters::ils.restartIterations iterations without improvement the search
 *        restarts from a new random solution.
 */
void runIteratedLocalSearch(rko::SearchContext& context);

/// Runs @p method in the calling thread until the run stops.
void runMethod(Method method, rko::SearchContext& context);

}  // namespace metaheuristics
