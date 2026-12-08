#pragma once
/**
 * @file Random.h
 * @brief Portable pseudo-random number generator shared by every randomized component.
 *
 * The three original code bases used different generators: `std::rand() % 10000` in the
 * case-study BRKGA-QL (only 10 000 distinct values), a single global `std::mt19937` written by
 * all OpenMP threads at once in RKO (a data race), and an unseeded `std::rand()` in RKO's RVND.
 * In this project every search worker owns its own Random object with an explicit seed, so
 * threads never share generator state and a run can be repeated from its seed.
 *
 * The engine is `std::mt19937_64`, whose output sequence is fixed by the C++ standard. The
 * distributions are implemented here instead of using `std::uniform_*_distribution` (their
 * output is implementation-defined), so the same seed gives the same numbers with GCC, Clang
 * and MSVC.
 */

#include <cstdint>
#include <random>
#include <span>
#include <utility>

namespace util {

/// Largest double strictly below 1.0. Random keys always lie in [0, kMaxKey].
inline constexpr double kMaxKey = 0x1.fffffffffffffp-1;

/**
 * @brief Clamps a value into the random-key interval [0, 1).
 * @param value Any double.
 * @return `value` if it is in [0, 1); 0 for negative values; kMaxKey for values >= 1.
 */
constexpr double clampKey(double value) {
    if (value < 0.0) return 0.0;
    if (value >= 1.0) return kMaxKey;
    return value;
}

/**
 * @brief Complement of a random key ("mirror" / "invert" move of the paper).
 *
 * Returns 1 - key, kept inside [0, 1). The originals guarded the case key = 0 (which would give
 * 1.0) with three different magic constants (0.9999, 0.99999 and 0.9999999); a single exact
 * rule is used here.
 * @param key A random key in [0, 1).
 * @return The mirrored key in [0, 1).
 */
constexpr double mirrorKey(double key) { return clampKey(1.0 - key); }

/**
 * @brief Seedable random number generator with portable distributions.
 */
class Random {
public:
    /**
     * @brief Creates a generator.
     * @param seed Any 64-bit value; equal seeds give equal sequences on every platform.
     */
    explicit Random(std::uint64_t seed = 0) : engine_(seed) {}

    /// Re-seeds the generator (same effect as constructing it again with @p seed).
    void seed(std::uint64_t seed) { engine_.seed(seed); }

    /// @return 64 uniformly distributed random bits.
    std::uint64_t bits() { return engine_(); }

    /**
     * @brief Uniform double in [0, 1).
     *
     * Uses the 53 most significant bits of one engine output, the standard way of building an
     * IEEE double with every representable multiple of 2^-53 equally likely.
     */
    double uniform() { return static_cast<double>(engine_() >> 11) * 0x1.0p-53; }

    /**
     * @brief Uniform double in [lo, hi).
     * @param lo Lower bound (inclusive).
     * @param hi Upper bound (exclusive); must be >= lo.
     * @return lo + (hi - lo) * U, with U uniform in [0, 1). Rounding can never return @p hi
     *         when hi > lo: the result is clamped just below it.
     */
    double uniform(double lo, double hi);

    /**
     * @brief Uniform integer in the closed interval [lo, hi].
     *
     * Unbiased: values of the engine that would favour some residues are rejected.
     * @param lo Smallest value that can be returned.
     * @param hi Largest value that can be returned; must be >= lo.
     */
    int integer(int lo, int hi);

    /**
     * @brief Shuffles a sequence in place (Fisher-Yates), using integer() for portability.
     * @param values Elements to permute; every permutation is equally likely.
     */
    template <class T>
    void shuffle(std::span<T> values) {
        for (std::size_t i = values.size(); i > 1; --i) {
            const auto j = static_cast<std::size_t>(integer(0, static_cast<int>(i) - 1));
            std::swap(values[i - 1], values[j]);
        }
    }

    /**
     * @brief Derives an independent seed from a base seed and a stream identifier.
     *
     * Used to give each run and each worker thread its own reproducible stream:
     * seed(run r, worker w) = derive(derive(base, r), w). Based on the SplitMix64 finaliser.
     * @param base   Seed chosen by the user (or drawn from the clock).
     * @param stream Identifier of the derived stream.
     * @return A well-mixed 64-bit seed.
     */
    static std::uint64_t derive(std::uint64_t base, std::uint64_t stream);

private:
    std::mt19937_64 engine_;
};

}  // namespace util
