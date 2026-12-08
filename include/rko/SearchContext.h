#pragma once
/**
 * @file SearchContext.h
 * @brief Everything one search worker (thread) needs: its decoder, its random generator, the
 *        parameters and access to the shared state of the run.
 *
 * All RKO components (shaking, blending, local searches) and metaheuristics receive a
 * SearchContext instead of reading global variables as in the original code.
 */

#include "rko/Decoder.h"
#include "rko/Parameters.h"
#include "rko/SearchState.h"
#include "rko/Solution.h"
#include "util/Random.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace rko {

class SearchContext {
public:
    /**
     * @param shared     State shared with the other workers of the run.
     * @param decoder    Decoder owned by this worker.
     * @param parameters Parameters of the run (shared, read only).
     * @param seed       Seed of this worker's random generator.
     * @param worker     Worker number (0 .. threads-1), used in messages.
     */
    SearchContext(SharedState& shared, std::unique_ptr<Decoder> decoder, const Parameters& parameters,
                  std::uint64_t seed, int worker);

    /**
     * @brief Decodes a solution and stores its cost (Decoder of the original codes).
     *
     * Also counts the evaluation and updates the run's best solution when needed.
     * @param solution Solution whose keys are decoded; its cost field is overwritten.
     * @return The cost.
     */
    double evaluate(Solution& solution);

    /// @return true when the run must stop (time limit, evaluation limit, target or another worker).
    [[nodiscard]] bool stop() const { return shared_.shouldStop(); }

    /// @return A new solution with uniform random keys in [0, 1), already evaluated
    ///         (CreateInitialSolutions of the original codes).
    Solution randomSolution();

    /// Offers a solution to the elite pool (UpdatePoolSolutions of RKO).
    void offerToPool(const Solution& solution) { shared_.pool().insert(solution); }

    /// @return A permutation of 0..n-1 in random order, used as visiting order by local searches.
    std::vector<int>& shuffledOrder();

    /// @return Number of random keys n of a solution.
    [[nodiscard]] int numKeys() const { return numKeys_; }

    /// @return The parameters of the run (shared, read-only).
    [[nodiscard]] const Parameters& parameters() const { return parameters_; }

    /// @return Index of this worker (thread) in the run, from 0.
    [[nodiscard]] int worker() const { return worker_; }

    /// @return This worker's random generator (never shared with other threads).
    util::Random& rng() { return rng_; }

    /// @return The state shared by all workers of the run: best solution, pool, stopping rule.
    SharedState& shared() { return shared_; }

private:
    SharedState& shared_;
    std::unique_ptr<Decoder> decoder_;
    const Parameters& parameters_;
    util::Random rng_;
    int worker_;
    int numKeys_;
    std::vector<int> order_;
};

}  // namespace rko
