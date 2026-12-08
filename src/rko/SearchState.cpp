#include "rko/SearchState.h"

#include <algorithm>

namespace rko {

bool ElitePool::insert(const Solution& solution) {
    const std::lock_guard lock(mutex_);
    const bool full = static_cast<int>(solutions_.size()) >= capacity_;
    if (full && !(solution.cost < solutions_.back().cost)) return false;
    if (std::ranges::any_of(solutions_, [&](const Solution& member) { return member.cost == solution.cost; })) {
        return false;
    }
    if (full) solutions_.pop_back();
    const auto position = std::ranges::upper_bound(solutions_, solution, byCost);
    Solution member;
    member.keys = solution.keys;
    member.cost = solution.cost;
    solutions_.insert(position, std::move(member));
    return true;
}

bool ElitePool::sampleTwo(util::Random& rng, Solution& first, Solution& second) const {
    const std::lock_guard lock(mutex_);
    const int size = static_cast<int>(solutions_.size());
    if (size < 2) return false;
    const int i = rng.integer(0, size - 1);
    int j = rng.integer(0, size - 2);
    if (j >= i) ++j;  // a different member, uniformly (the original re-drew until different)
    first = solutions_[static_cast<std::size_t>(i)];
    second = solutions_[static_cast<std::size_t>(j)];
    return true;
}

int ElitePool::size() const {
    const std::lock_guard lock(mutex_);
    return static_cast<int>(solutions_.size());
}

SharedState::SharedState(int numKeys, const StopCriteria& criteria, int poolSize)
    : numKeys_(numKeys), criteria_(criteria), pool_(poolSize) {}

bool SharedState::shouldStop() const {
    if (stop_.load(std::memory_order_relaxed)) return true;
    const bool done = (criteria_.maxEvaluations > 0 && evaluations() >= criteria_.maxEvaluations) ||
                      elapsed() >= criteria_.timeLimit;
    if (done) stop_.store(true, std::memory_order_relaxed);
    return done;
}

double SharedState::progress() const {
    double fraction = criteria_.timeLimit > 0.0 ? elapsed() / criteria_.timeLimit : 1.0;
    if (criteria_.maxEvaluations > 0) {
        fraction = std::max(fraction, static_cast<double>(evaluations()) / static_cast<double>(criteria_.maxEvaluations));
    }
    return std::clamp(fraction, 0.0, 1.0);
}

void SharedState::recordEvaluation(const Solution& solution) {
    evaluations_.fetch_add(1, std::memory_order_relaxed);
    if (!(solution.cost < bestCost_.load(std::memory_order_relaxed))) return;
    const std::lock_guard lock(bestMutex_);
    if (!(solution.cost < best_.cost)) return;  // another worker was faster
    best_.keys = solution.keys;
    best_.cost = solution.cost;
    bestTime_ = elapsed();
    bestCost_.store(solution.cost, std::memory_order_relaxed);
    if (solution.cost <= criteria_.target) requestStop();
}

Solution SharedState::best() const {
    const std::lock_guard lock(bestMutex_);
    return best_;
}

double SharedState::bestTime() const {
    const std::lock_guard lock(bestMutex_);
    return bestTime_;
}

}  // namespace rko
