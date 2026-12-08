/**
 * @file Main.cpp
 * @brief Entry point of the `orsp` program: reads an instance, runs the chosen RKO
 *        metaheuristic the requested number of times and reports the results.
 *
 * Exit status: 0 on success, 1 on invalid input (options, parameters or instance file),
 * 2 if --validate found a constraint violation in a best schedule.
 */

#include "app/CommandLine.h"
#include "app/Report.h"
#include "metaheuristics/Solver.h"
#include "problem/GreedyInsertionDecoder.h"
#include "problem/InstanceReader.h"
#include "problem/LowerBounds.h"
#include "problem/ScheduleValidator.h"
#include "rko/Parameters.h"
#include "util/Text.h"

#include <cmath>
#include <cstdio>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>

namespace {

constexpr std::string_view kVersion = "1.0.0";

/**
 * @brief Prints the lower bounds of the instance and writes the relaxed models (--lower-bounds,
 *        --write-lp).
 * @return Exit status 0.
 * @throws util::ParseError if an LP file cannot be written.
 */
int printLowerBounds(const app::CommandLine& line) {
    const orsp::Instance instance = orsp::readInstance(line.instancePath, line.read);
    for (const std::string& warning : instance.warnings) std::cerr << "orsp: warning: " << warning << '\n';
    const bool legacy = !line.decoder.scheduleEquipment && !line.decoder.blockingOccupiesRoom;
    const std::vector<orsp::LowerBound> bounds = orsp::computeLowerBounds(instance, line.decoder);
    const int best = orsp::bestLowerBound(bounds);
    if (!line.quiet) {
        std::cout << std::format("Instance  {}\n", instance.summary());
        std::cout << std::format("Model     {}, availability slots {}\n",
                                 legacy ? "legacy model (original case-study decoder)" : "paper model",
                                 line.decoder.useAvailability ? "on" : "off");
        std::cout << "Lower bounds on the makespan\n";
        for (const orsp::LowerBound& bound : bounds) {
            std::cout << std::format("  {:<24} {:>9.4f} days {:>8} min{}  {}\n", bound.name,
                                     bound.minutes / static_cast<double>(orsp::kMinutesPerDay), bound.minutes,
                                     bound.minutes == best ? " *" : "  ", bound.detail);
        }
    }
    std::string source;
    for (const orsp::LowerBound& bound : bounds) {
        if (bound.minutes == best) source = bound.name;
    }
    std::cout << std::format("Bound     {}: {:.4f} days ({} min), from {}\n", instance.name,
                             best / static_cast<double>(orsp::kMinutesPerDay), best, source);
    if (best >= orsp::AvailabilityList::kClosedTail) {
        std::cerr << "orsp: warning: no schedule fits in the availability slots (see --business-weeks)\n";
    }

    if (!line.lpPrefix.empty()) {
        const auto write = [&](const std::string& suffix, auto&& writer) {
            const std::string path = line.lpPrefix + suffix;
            std::ofstream file(path);
            if (!file) throw util::ParseError(std::format("cannot write '{}'", path));
            if (writer(file)) {
                std::cout << std::format("Model     written to {}\n", path);
            } else {
                file.close();
                std::remove(path.c_str());
            }
        };
        write("-held.lp", [&](std::ostream& out) { return orsp::writeHeldRoomModel(out, instance, line.decoder); });
        write("-or.lp", [&](std::ostream& out) {
            return orsp::writeRoomTypeModel(out, instance, line.decoder, orsp::kOperatingRoom);
        });
    }
    return 0;
}

/**
 * @brief Runs the experiment described by the command line.
 *
 * Reads the instance (printing its warnings), solves it line.runs times with seeds
 * seed, seed + 1, ..., prints one line per run and a summary, optionally validates each best
 * schedule, appends the results file and writes the best schedule.
 * @return Exit status: 0 on success, 2 if a validated schedule violates a constraint.
 */
int run(const app::CommandLine& line) {
    const orsp::Instance instance = orsp::readInstance(line.instancePath, line.read);
    for (const std::string& warning : instance.warnings) std::cerr << "orsp: warning: " << warning << '\n';
    const metaheuristics::SolverOptions& solver = line.solver;
    const bool legacy = !line.decoder.scheduleEquipment && !line.decoder.blockingOccupiesRoom;

    // Settings that change the search and have no column of their own in the results file.
    std::string settings = solver.parameters.differences(rko::Parameters{});
    const auto addSetting = [&settings](const std::string& item) { settings += (settings.empty() ? "" : ";") + item; };
    if (line.decoder.usePriorities) addSetting("priorities=on");
    if (line.read.businessHoursMode == orsp::BusinessHoursMode::Never) {
        addSetting("business-hours=off");
    } else if (!instance.businessHours.empty() && (line.read.businessHoursMode == orsp::BusinessHoursMode::Always ||
                                                   line.read.businessHours != orsp::BusinessHours{})) {
        addSetting("business-hours=" + instance.businessHours);
    }
    if (std::isfinite(solver.stop.target)) addSetting(std::format("target={}", solver.stop.target));

    if (!line.quiet) {
        std::cout << std::format("Instance  {}\n", instance.summary());
        std::cout << std::format("Model     {}, availability slots {}, priorities {}\n",
                                 legacy ? "legacy model (original case-study decoder)" : "paper model",
                                 line.decoder.useAvailability ? "on" : "off",
                                 line.decoder.usePriorities ? "on" : "off");
        std::cout << std::format("Method    {} | {} run(s) of {} s{} | {} thread(s) | seed {}\n",
                                 metaheuristics::methodName(solver.method), line.runs, solver.stop.timeLimit,
                                 solver.stop.maxEvaluations > 0 ? std::format(" or {} evaluations", solver.stop.maxEvaluations) : "",
                                 solver.threads, line.seed);
    }

    const rko::DecoderFactory factory = [&instance, &line] {
        return std::make_unique<orsp::GreedyInsertionDecoder>(instance, line.decoder);
    };
    orsp::GreedyInsertionDecoder decoder(instance, line.decoder);

    std::vector<app::RunRecord> records;
    rko::Solution overallBest;
    int violations = 0;
    for (int r = 0; r < line.runs; ++r) {
        metaheuristics::SolverOptions options = solver;
        options.seed = line.seed + static_cast<std::uint64_t>(r);
        const metaheuristics::SolverResult result = metaheuristics::solve(factory, options);

        app::RunRecord record;
        record.instance = instance.name;
        record.file = line.instancePath;
        record.method = std::string(metaheuristics::methodName(solver.method));
        record.run = r + 1;
        record.seed = options.seed;
        record.threads = solver.threads;
        record.timeLimit = solver.stop.timeLimit;
        record.maxEvaluations = solver.stop.maxEvaluations;
        record.decoder = legacy ? "legacy" : "model";
        record.availability = line.decoder.useAvailability;
        record.settings = settings;
        record.bestDays = result.best.cost;
        record.bestMinutes = decoder.makespan(result.best.keys);
        record.timeToBest = result.timeToBest;
        record.totalTime = result.totalTime;
        record.evaluations = result.evaluations;
        records.push_back(record);

        if (!line.quiet) {
            std::cout << std::format("Run {:>3}  makespan {:.4f} days ({} min)  found at {:.1f} s of {:.1f} s  "
                                     "{} evaluations  seed {}\n",
                                     record.run, record.bestDays, record.bestMinutes, record.timeToBest,
                                     record.totalTime, record.evaluations, record.seed);
        }
        if (record.bestMinutes >= orsp::AvailabilityList::kClosedTail) {
            std::cerr << std::format("orsp: warning: run {} found no schedule inside the availability slots: a "
                                     "surgery needs a room after its last slot. Either the slots end too early "
                                     "(--business-weeks) or some surgery's chain of tasks fits in "
                                     "no opening window; --validate names the surgery\n",
                                     record.run);
        }
        if (line.validate) {
            const orsp::Schedule schedule = decoder.schedule(result.best.keys);
            const std::vector<std::string> problems = orsp::validateSchedule(instance, schedule, line.decoder);
            violations += static_cast<int>(problems.size());
            if (problems.empty()) {
                if (!line.quiet) std::cout << "          schedule validated: all constraints satisfied\n";
            } else {
                std::cout << std::format("          INVALID schedule: {} violation(s)\n", problems.size());
                for (std::size_t k = 0; k < problems.size() && k < 10; ++k) std::cout << "            " << problems[k] << '\n';
            }
        }
        if (result.best.cost < overallBest.cost) overallBest = result.best;
        if (!line.resultsPath.empty()) app::appendResults(line.resultsPath, {record});
    }

    const app::Statistics stats = app::summarize(records);
    std::cout << std::format("Summary   {} {}: best {:.4f}  mean {:.4f}  sd {:.4f} days  "
                             "| mean time to best {:.1f} s ({} run(s))\n",
                             instance.name, metaheuristics::methodName(solver.method), stats.best, stats.mean,
                             stats.standardDeviation, stats.meanTimeToBest, records.size());

    if (!line.schedulePath.empty()) {
        app::writeSchedule(line.schedulePath, instance, decoder.schedule(overallBest.keys));
        if (!line.quiet) std::cout << std::format("Schedule  written to {}\n", line.schedulePath);
    }
    return violations > 0 ? 2 : 0;
}

}  // namespace

/// Entry point: parses the arguments and runs. Errors are printed on stderr, prefixed with "orsp:",
/// and give exit status 1.
int main(int argc, char** argv) {
    try {
        const app::CommandLine line = app::parseCommandLine(std::vector<std::string>(argv + 1, argv + argc));
        if (line.showHelp) {
            std::cout << app::usage();
            return 0;
        }
        if (line.showVersion) {
            std::cout << std::format("orsp {}\n", kVersion);
            return 0;
        }
        if (line.listParameters) {
            std::cout << line.solver.parameters.describe();
            return 0;
        }
        return line.lowerBounds ? printLowerBounds(line) : run(line);
    } catch (const util::ParseError& error) {
        std::cerr << "orsp: " << error.what() << '\n';
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "orsp: error: " << error.what() << '\n';
        return 1;
    }
}
