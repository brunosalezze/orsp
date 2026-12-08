#pragma once
/**
 * @file SearchState.h
 * @brief State shared by all search workers of one run: stopping rule, best solution, elite pool.
 *
 * RKO runs one or more metaheuristic workers in parallel (threads). They cooperate through
 * an elite pool of diverse good solutions (used by the Nelder-Mead local search) and share
 * the best solution found. The original code kept these as global variables protected by
 * `#pragma omp critical`, while the best solution was also written outside the critical
 * section (a data race); here every shared object is owned by SharedState and protected by
 * its own mutex or atomic.
 */

#include "rko/Solution.h"
#include "util/Random.h"
#include "util/Stopwatch.h"

#include <atomic>
#include <limits>
#include <mutex>
#include <vector>

namespace rko {

/// When a run stops. Every criterion that is set applies; the first one reached ends the run.
struct StopCriteria {
    double timeLimit = 60.0;        ///< wall-clock seconds
    long long maxEvaluations = 0;   ///< number of decoder calls; 0 means no limit
    double target = -std::numeric_limits<double>::infinity();  ///< stop once the best cost <= target (TTT plots)
};

/**
 * @brief Pool of the best distinct solutions found by all workers (pool of RKO).
 *
 * Solutions are kept sorted by cost; two solutions with the same cost are considered equal,
 * which keeps the pool diverse (UpdatePoolSolutions of RKO).
 */
class ElitePool {
public:
    /// Creates an empty pool that holds at most @p capacity solutions.
    explicit ElitePool(int capacity) : capacity_(capacity) {}

    /**
     * @brief Offers a solution to the pool.
     *
     * The solution enters when the pool is not full or when it is better than the worst member,
     * provided no member has exactly the same cost. The worst member then leaves the pool.
     * @return true if the solution was inserted.
     */
    bool insert(const Solution& solution);

    /**
     * @brief Copies two different random members of the pool (Nelder-Mead simplex vertices).
     * @return false if the pool has fewer than two members.
     */
    bool sampleTwo(util::Random& rng, Solution& first, Solution& second) const;

    /// @return Number of solutions in the pool.
    [[nodiscard]] int size() const;

    /// @return Maximum number of solutions in the pool.
    [[nodiscard]] int capacity() const { return capacity_; }

private:
    mutable std::mutex mutex_;
    std::vector<Solution> solutions_;
    int capacity_;
};

class SharedState {
public:
    /**
     * @param numKeys  Size of the random-key vectors.
     * @param criteria Stopping rule of the run; the clock starts now.
     * @param poolSize Capacity of the elite pool.
     */
    SharedState(int numKeys, const StopCriteria& criteria, int poolSize);

    /// @return true once any stopping criterion has been reached (and from then on).
    [[nodiscard]] bool shouldStop() const;

    /// Makes every worker stop at its next check.
    void requestStop() { stop_.store(true, std::memory_order_relaxed); }

    /// @return Seconds since the run started.
    [[nodiscard]] double elapsed() const { return clock_.seconds(); }

    /// @return Fraction of the budget already used, in [0, 1] (time, or evaluations if that limit is tighter).
    [[nodiscard]] double progress() const;

    /**
     * @brief Records one decoder call: counts it and keeps the solution if it is the best so far.
     *
     * Called by SearchContext::evaluate() for every decoded solution, so the best solution and
     * the time it was found are exact even when the metaheuristic later discards the solution.
     */
    void recordEvaluation(const Solution& solution);

    /// @return A copy of the best solution found by any worker.
    [[nodiscard]] Solution best() const;

    /// @return Cost of the best solution (lock-free read).
    [[nodiscard]] double bestCost() const { return bestCost_.load(std::memory_order_relaxed); }

    /// @return Seconds from the start of the run until the best solution was found.
    [[nodiscard]] double bestTime() const;

    /// @return Number of solutions decoded so far by all workers.
    [[nodiscard]] long long evaluations() const { return evaluations_.load(std::memory_order_relaxed); }

    /// @return Number of random keys n of a solution.
    [[nodiscard]] int numKeys() const { return numKeys_; }

    /// @return The elite pool shared by all workers (internally synchronised).
    ElitePool& pool() { return pool_; }

private:
    int numKeys_;
    StopCriteria criteria_;
    util::Stopwatch clock_;
    mutable std::atomic<bool> stop_{false};
    std::atomic<long long> evaluations_{0};
    std::atomic<double> bestCost_{std::numeric_limits<double>::infinity()};
    mutable std::mutex bestMutex_;
    Solution best_;
    double bestTime_ = 0.0;
    ElitePool pool_;
};

}  // namespace rko
