#pragma once
/**
 * @file Solver.h
 * @brief Runs one optimisation: builds the shared state, the elite pool and the workers.
 *
 * RKO v1.0 always ran nine OpenMP threads of the chosen metaheuristic that shared the elite
 * pool and the best solution. Here the number of workers is a parameter (default 1, which
 * makes runs with an evaluation limit fully reproducible); with more workers each one runs
 * its own copy of the metaheuristic with its own decoder and random stream, and they
 * cooperate through the elite pool exactly as in RKO.
 */

#include "metaheuristics/Metaheuristics.h"
#include "rko/Decoder.h"
#include "rko/Parameters.h"
#include "rko/SearchState.h"
#include "rko/Solution.h"

#include <cstdint>

namespace metaheuristics {

struct SolverOptions {
    Method method = Method::BrkgaQl;
    rko::StopCriteria stop;      ///< time limit, evaluation limit, target
    rko::Parameters parameters;  ///< parameters of all components
    int threads = 1;             ///< number of cooperating workers
    std::uint64_t seed = 1;      ///< worker w uses the seed util::Random::derive(seed, w)
};

struct SolverResult {
    rko::Solution best;          ///< best solution found by any worker
    double timeToBest = 0.0;     ///< seconds from the start until the best solution was found
    double totalTime = 0.0;      ///< seconds of the whole run (including the initial pool)
    long long evaluations = 0;   ///< number of decoder calls
};

/**
 * @brief Optimises with the given method until the stopping rule is met.
 * @param factory Creates one decoder per worker (decoders are not shared between threads).
 * @param options Method, stopping rule, parameters, workers and seed.
 * @return The best solution and run statistics.
 * @throws Any exception thrown by a worker (rethrown after all workers stopped).
 */
SolverResult solve(const rko::DecoderFactory& factory, const SolverOptions& options);

}  // namespace metaheuristics
