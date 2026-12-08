#pragma once
/**
 * @file Decoder.h
 * @brief Interface between the problem-independent Random-Key Optimizer and a problem.
 *
 * RKO searches the continuous space [0,1)^n. The only problem-specific component is the
 * decoder, a deterministic function that maps a vector of n random keys to a solution of the
 * problem and returns its cost (Section 4 of the paper). Every metaheuristic (the rko and
 * metaheuristics modules) works only through this interface, so the same solver can be reused
 * for other problems by implementing a new Decoder.
 */

#include <functional>
#include <memory>
#include <span>

namespace rko {

class Decoder {
public:
    /// Decoders are owned and destroyed through this interface (std::unique_ptr<Decoder>).
    virtual ~Decoder() = default;

    /// @return Number of random keys n of a solution.
    [[nodiscard]] virtual int numKeys() const = 0;

    /**
     * @brief Decodes a random-key vector.
     * @param keys n keys in [0, 1).
     * @return Cost of the encoded solution (smaller is better).
     *
     * Implementations may keep internal work space, so one Decoder object must not be used by
     * two threads at the same time: each search worker creates its own decoder.
     */
    [[nodiscard]] virtual double decode(std::span<const double> keys) = 0;
};

/// Creates one decoder per search worker (thread).
using DecoderFactory = std::function<std::unique_ptr<Decoder>()>;

}  // namespace rko
