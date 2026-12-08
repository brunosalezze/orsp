#include "rko/SearchContext.h"

#include <numeric>

namespace rko {

SearchContext::SearchContext(SharedState& shared, std::unique_ptr<Decoder> decoder, const Parameters& parameters,
                             std::uint64_t seed, int worker)
    : shared_(shared),
      decoder_(std::move(decoder)),
      parameters_(parameters),
      rng_(seed),
      worker_(worker),
      numKeys_(decoder_->numKeys()),
      order_(static_cast<std::size_t>(numKeys_)) {
    std::iota(order_.begin(), order_.end(), 0);
}

double SearchContext::evaluate(Solution& solution) {
    solution.cost = decoder_->decode(solution.keys);
    shared_.recordEvaluation(solution);
    return solution.cost;
}

Solution SearchContext::randomSolution() {
    Solution solution;
    solution.keys.resize(static_cast<std::size_t>(numKeys_));
    for (double& key : solution.keys) key = rng_.uniform();
    evaluate(solution);
    return solution;
}

std::vector<int>& SearchContext::shuffledOrder() {
    rng_.shuffle(std::span<int>(order_));
    return order_;
}

}  // namespace rko
