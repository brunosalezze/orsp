#pragma once
/**
 * @file CommandLine.h
 * @brief Command-line options of the `orsp` program (replaces testScenario.csv and the
 *        compile-time #defines of the original programs).
 */

#include "metaheuristics/Solver.h"
#include "problem/GreedyInsertionDecoder.h"
#include "problem/InstanceReader.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace app {

struct CommandLine {
    std::string instancePath;                 ///< instance file (case-study or literature format)
    orsp::ReadOptions read;                   ///< business hours the reader turns into slots
    metaheuristics::SolverOptions solver;     ///< method, stopping rule, parameters, threads
    orsp::DecoderOptions decoder;             ///< model switches of the decoder
    int runs = 1;                             ///< independent runs (run r uses seed derive(seed, r))
    std::uint64_t seed = 1;                   ///< base seed of the runs
    std::string resultsPath;                  ///< CSV file that receives one row per run (appended)
    std::string schedulePath;                 ///< CSV file that receives the best schedule
    bool validate = false;                    ///< check every best schedule with the validator
    bool quiet = false;                       ///< print only the final summary
    bool showHelp = false;
    bool showVersion = false;
    bool listParameters = false;              ///< print every parameter and its value, then exit
    bool lowerBounds = false;                 ///< print the lower bounds of the instance, then exit
    std::string lpPrefix;                     ///< write the relaxed models to PREFIX-held.lp, PREFIX-or.lp
};

/**
 * @brief Parses the arguments of main().
 *
 * Options are applied in order, so `--params file --param key=value` overrides the file.
 * @throws util::ParseError with a message for the user on any invalid option.
 */
CommandLine parseCommandLine(const std::vector<std::string>& arguments);

/// @return The text printed by --help.
std::string usage();

}  // namespace app
