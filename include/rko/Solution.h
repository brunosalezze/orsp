#pragma once
/**
 * @file Solution.h
 * @brief Random-key solution handled by all RKO components.
 */

#include <limits>
#include <vector>

namespace rko {

/**
 * @brief A vector of random keys and the cost of the solution it encodes.
 *
 * Port of TSol of the original codes. The case-study program stored an extra key that chose
 * between two decoders; both decoders were identical, so the extra key was removed. The field
 * `similar` of RKO was never used and was removed too.
 */
struct Solution {
    std::vector<double> keys;                                  ///< n random keys in [0, 1)
    double cost = std::numeric_limits<double>::infinity();     ///< decoded cost (makespan in days)

    // Bookkeeping of the clustering-based local search of BRKGA-QL.
    int community = 0;       ///< community found by label propagation (label)
    bool promising = false;  ///< best not-yet-searched member of its community
    bool searched = false;   ///< RVND was already applied to it (flag)
};

/// Orders solutions by increasing cost (sortByFitness of the original codes).
inline bool byCost(const Solution& a, const Solution& b) { return a.cost < b.cost; }

}  // namespace rko
