#include "util/Random.h"

#include <cmath>
#include <limits>

namespace util {

double Random::uniform(double lo, double hi) {
    const double value = lo + (hi - lo) * uniform();
    // lo + (hi - lo) * u can round up to hi for u close to 1; keep the interval half-open.
    return (value < hi || hi <= lo) ? value : std::nextafter(hi, lo);
}

int Random::integer(int lo, int hi) {
    const auto range = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1;
    // Reject the top values of the engine that would make some residues more likely.
    const std::uint64_t limit = std::numeric_limits<std::uint64_t>::max() -
                                std::numeric_limits<std::uint64_t>::max() % range;
    std::uint64_t value = engine_();
    while (value >= limit) value = engine_();
    return static_cast<int>(lo + static_cast<std::int64_t>(value % range));
}

std::uint64_t Random::derive(std::uint64_t base, std::uint64_t stream) {
    std::uint64_t z = base + 0x9E3779B97F4A7C15ull * (stream + 1);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

}  // namespace util
