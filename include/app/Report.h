#pragma once
/**
 * @file Report.h
 * @brief Output files of the `orsp` program: per-run results and the best schedule, as CSV.
 *
 * Replaces Output.h of the original programs, which wrote fixed-name text files into
 * ../Results; file names are now chosen on the command line.
 */

#include "problem/GreedyInsertionDecoder.h"
#include "problem/Instance.h"

#include <cstdint>
#include <string>
#include <vector>

namespace app {

/// One line of the results file.
struct RunRecord {
    std::string instance;      ///< instance name
    std::string file;          ///< instance path as given on the command line
    std::string method;
    int run = 0;               ///< 1-based run number
    std::uint64_t seed = 0;    ///< seed of this run (rerun it with --seed <seed> --runs 1)
    int threads = 1;
    double timeLimit = 0.0;
    long long maxEvaluations = 0;
    std::string decoder;       ///< "model" or "legacy"
    bool availability = true;
    std::string settings;      ///< other settings that differ from the defaults ("key=value;...")
    double bestDays = 0.0;
    int bestMinutes = 0;
    double timeToBest = 0.0;
    double totalTime = 0.0;
    long long evaluations = 0;
};

/**
 * @brief Appends records to a CSV file, writing the header first if the file is new or empty.
 * @throws std::runtime_error if the file cannot be written.
 */
void appendResults(const std::string& path, const std::vector<RunRecord>& records);

/**
 * @brief Writes a schedule as CSV: one row per task with its surgery, room, times (minutes),
 *        blocking time, surgeon, equipment units and the room held during the stay.
 * @throws std::runtime_error if the file cannot be written.
 */
void writeSchedule(const std::string& path, const orsp::Instance& instance, const orsp::Schedule& schedule);

/// Summary statistics of the best costs of several runs.
struct Statistics {
    double best = 0.0;
    double mean = 0.0;
    double standardDeviation = 0.0;  ///< sample standard deviation (0 for a single run)
    double meanTimeToBest = 0.0;
    double meanTotalTime = 0.0;
};

/// @return Statistics of @p records (which must not be empty).
Statistics summarize(const std::vector<RunRecord>& records);

}  // namespace app
