#pragma once
/**
 * @file Parameters.h
 * @brief Parameters of the RKO components and metaheuristics, with the paper's values as defaults.
 *
 * The originals read parameters from ParametersOffline.txt / ParametersOnline.txt (RKO) or
 * hard-coded them as global arrays (case-study BRKGA-QL). Here all parameters live in one
 * structure with documented defaults taken from Section 5.1 of the paper, and any of them can
 * be overridden at run time with `--param key=value` or a parameter file (config/paper.ini
 * lists every key).
 */

#include <string>
#include <string_view>
#include <vector>

namespace rko {

/// Moves of the shaking procedure (Section 4.1.1). Several can be combined with bitwise or.
enum ShakingMove : unsigned {
    kRandomMove = 1u << 0,        ///< key i <- U(0,1)
    kMirrorMove = 1u << 1,        ///< key i <- 1 - key i ("invert")
    kSwapMove = 1u << 2,          ///< swap keys i and j
    kSwapNeighborMove = 1u << 3,  ///< swap keys i and i+1
    kAllShakingMoves = kRandomMove | kMirrorMove | kSwapMove | kSwapNeighborMove,
};

/// Neighbourhoods of the RVND local search (Section 4.1.3).
enum class Neighborhood { Swap, Mirror, NelderMead, Farey };

struct LocalSearchParameters {
    /// Neighbourhoods used by RVND (all four in the paper; a single one for the LS ablation).
    std::vector<Neighborhood> neighborhoods{Neighborhood::Swap, Neighborhood::Mirror, Neighborhood::NelderMead,
                                            Neighborhood::Farey};
    /// An RVND call explores at most this many neighbourhoods per neighbourhood in the list
    /// (5 x 4 = 20 explorations with the four neighbourhoods, as in RKO).
    int iterationsPerNeighborhood = 5;
    double nelderMeadRho = 0.5;  ///< inheritance probability of the blending inside Nelder-Mead
    double nelderMeadMu = 0.02;  ///< mutation probability of the blending inside Nelder-Mead
};

struct BrkgaParameters {
    bool qLearning = true;    ///< false: "BRKGA without Q-learning" (fixed parameters below)
    bool localSearch = true;  ///< false: no clustering/RVND phase ("without QL and RVND" ablation)

    // Fixed parameters, used when qLearning is false (offline tuning of the paper).
    int populationSize = 1597;      ///< |P|
    double eliteFraction = 0.20;    ///< p_e
    double mutationRate = 0.03;     ///< mu
    double eliteInheritance = 0.70; ///< rho_e

    // Q-learning states of each parameter (paper, Table "Possible parameter states").
    std::vector<double> populationStates{233, 377, 610, 987, 1597, 2584};
    std::vector<double> eliteStates{0.10, 0.15, 0.20, 0.25, 0.30};
    std::vector<double> mutationStates{0.01, 0.02, 0.03, 0.04, 0.05};
    std::vector<double> inheritanceStates{0.55, 0.60, 0.65, 0.70, 0.75, 0.80};
    double discountFactor = 0.8;     ///< lambda^df
    double minLearningRate = 0.1;    ///< lambda^lf decreases linearly from 1 to this value
    double minEpsilon = 0.1;         ///< epsilon decreases exponentially from 1 to this value

    int stagnationGenerations = 10;  ///< local search also runs after this many generations without improvement
    double similarityThreshold = 0.6;  ///< Pearson correlation above which two elite individuals are linked
    /// Number of community representatives (best first) improved with RVND; the others get
    /// one Nelder-Mead search (RKO: 1). A large value applies RVND to every representative.
    int rvndRepresentatives = 1;
    double shakingBetaMin = 0.10;    ///< shaking of the elite individuals that are not community representatives
    double shakingBetaMax = 0.30;
};

struct SaParameters {
    int iterationsPerTemperature = 200;  ///< SA_max
    double coolingRate = 0.99;           ///< alpha
    double betaMin = 0.05;               ///< shaking intensity interval
    double betaMax = 0.20;
    double initialTemperature = 1e6;     ///< T0
    double finalTemperature = 1e-4;      ///< a cooling cycle ends below this temperature (RKO)
    double reannealingFactor = 0.3;      ///< later cycles restart from T0 times this factor (RKO)
};

struct IlsParameters {
    double betaMin = 0.10;
    double betaMax = 0.20;
    int restartIterations = 1000;  ///< restart from a random solution after this many iterations without improvement (RKO)
};

struct Parameters {
    BrkgaParameters brkga;
    SaParameters sa;
    IlsParameters ils;
    LocalSearchParameters localSearch;
    unsigned shakingMoves = kAllShakingMoves;  ///< moves used by every shaking (one move in the ablation)
    int poolSize = 20;                         ///< elite pool shared by all workers (RKO)

    /**
     * @brief Sets one parameter from text, e.g. set("sa.alpha", "0.97").
     * @param key   Parameter name; Parameters::describe() lists all of them.
     * @param value Value in text form; lists are comma separated.
     * @throws util::ParseError for unknown keys or invalid values.
     */
    void set(std::string_view key, std::string_view value);

    /**
     * @brief Reads "key = value" lines from a file ('#' starts a comment).
     * @throws util::ParseError if the file cannot be read or contains an invalid line.
     */
    void load(const std::string& path);

    /// @return Every parameter as "key = value" lines (the format accepted by load()).
    [[nodiscard]] std::string describe() const;

    /**
     * @brief Lists the parameters whose value differs from those of @p reference.
     * @return "key=value" items separated by ';', in the order of describe(); empty if none differ.
     *         Results files store this text, so that runs with different settings stay apart.
     */
    [[nodiscard]] std::string differences(const Parameters& reference) const;
};

/// @return The name used on the command line for a neighbourhood ("swap", "mirror", ...).
std::string_view neighborhoodName(Neighborhood neighborhood);

/// Parses a comma-separated list of neighbourhood names. @throws util::ParseError.
std::vector<Neighborhood> parseNeighborhoods(std::string_view text);

/// Parses a comma-separated list of shaking moves ("random,mirror,swap,swap-neighbor"). @throws util::ParseError.
unsigned parseShakingMoves(std::string_view text);

/// @return The comma-separated names of the moves in @p moves.
std::string shakingMovesName(unsigned moves);

}  // namespace rko
