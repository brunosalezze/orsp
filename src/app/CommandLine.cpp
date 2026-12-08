#include "app/CommandLine.h"

#include "util/Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>

namespace app {

namespace {

using util::ParseError;

/// Walks through the argument list, giving access to option values.
class ArgumentReader {
public:
    explicit ArgumentReader(const std::vector<std::string>& arguments) : arguments_(arguments) {}

    [[nodiscard]] bool done() const { return index_ >= arguments_.size(); }
    const std::string& next() { return arguments_[index_++]; }

    /// @return The value of @p option, given as "--option value" or "--option=value".
    std::string value(const std::string& option, const std::optional<std::string>& inlineValue) {
        if (inlineValue) return *inlineValue;
        if (done()) throw ParseError(std::format("option {} needs a value", option));
        return next();
    }

private:
    const std::vector<std::string>& arguments_;
    std::size_t index_ = 0;
};

/// @return @p text as a positive, finite number of seconds. @throws ParseError naming @p option otherwise.
double parseSeconds(const std::string& text, const std::string& option) {
    const double value = util::parseDouble(text, option);
    if (!(value > 0.0) || !std::isfinite(value)) throw ParseError(std::format("{} must be a positive number", option));
    return value;
}

/// @return @p text as an integer >= 1. @throws ParseError naming @p option otherwise.
int parseCount(const std::string& text, const std::string& option) {
    const int value = util::parseInt(text, option);
    if (value < 1) throw ParseError(std::format("{} must be at least 1", option));
    return value;
}

constexpr std::array<std::string_view, 7> kDayNames{"mon", "tue", "wed", "thu", "fri", "sat", "sun"};

/// @return The weekday (0 = Monday) named by the first three letters of @p text, or -1.
int weekday(std::string_view text) {
    const std::string name = util::toLower(std::string(util::trim(text)).substr(0, 3));
    for (std::size_t d = 0; d < kDayNames.size(); ++d) {
        if (name == kDayNames[d]) return static_cast<int>(d);
    }
    return -1;
}

/// @return "HH:MM" (00:00 to 24:00) in minutes after midnight. @throws ParseError naming @p option otherwise.
int parseClock(std::string_view text, const std::string& option) {
    const std::string clock(util::trim(text));
    const std::size_t colon = clock.find(':');
    int hours = -1;
    int minutes = -1;
    if (colon != std::string::npos && colon >= 1 && colon <= 2 && clock.size() == colon + 3 &&
        clock.find_first_not_of("0123456789:") == std::string::npos) {
        hours = std::stoi(clock.substr(0, colon));
        minutes = std::stoi(clock.substr(colon + 1));
    }
    if (hours < 0 || minutes < 0 || minutes > 59 || hours * 60 + minutes > orsp::kMinutesPerDay) {
        throw ParseError(std::format("{}: invalid time '{}': use HH:MM", option, clock));
    }
    return hours * 60 + minutes;
}

/// Sets the opening days from "mon-fri", "mon,wed,fri" or "mon-fri,sun" (a range may wrap: "sat-mon").
void parseDays(std::string_view text, orsp::BusinessHours& hours, const std::string& option) {
    hours.days.fill(false);
    for (const std::string& part : util::split(text, ',')) {
        const std::size_t dash = part.find('-');
        const int first = weekday(part.substr(0, dash));
        const int last = dash == std::string::npos ? first : weekday(part.substr(dash + 1));
        if (first < 0 || last < 0) {
            throw ParseError(std::format("{}: invalid days '{}': use names such as mon-fri or mon,wed", option, text));
        }
        for (int d = first;; d = (d + 1) % 7) {
            hours.days[static_cast<std::size_t>(d)] = true;
            if (d == last) break;
        }
    }
}

/// Applies "--business-hours DAYS HH:MM-HH:MM", e.g. "mon-fri 08:00-17:00".
void parseBusinessHours(const std::string& text, orsp::BusinessHours& hours, const std::string& option) {
    const std::string spec(util::trim(text));
    const std::size_t space = spec.find(' ');
    const std::size_t dash = spec.find('-', space == std::string::npos ? 0 : space);
    if (space == std::string::npos || dash == std::string::npos) {
        throw ParseError(std::format("{}: expected days and hours, such as \"mon-fri 08:00-17:00\", but found '{}'",
                                     option, text));
    }
    parseDays(spec.substr(0, space), hours, option);
    hours.open = parseClock(std::string_view(spec).substr(space + 1, dash - space - 1), option);
    hours.close = parseClock(std::string_view(spec).substr(dash + 1), option);
}

/// Applies "--business-start 'DAY HH:MM'": the weekday and clock time of time 0.
void parseBusinessStart(const std::string& text, orsp::BusinessHours& hours, const std::string& option) {
    const std::string spec(util::trim(text));
    const std::size_t space = spec.find(' ');
    const int day = space == std::string::npos ? -1 : weekday(spec.substr(0, space));
    if (day < 0) throw ParseError(std::format("{}: expected a weekday and a time, such as \"mon 08:00\"", option));
    hours.startDay = day;
    hours.startClock = parseClock(std::string_view(spec).substr(space + 1), option);
}

/// Applies "--business-rooms or,icu": the room types that follow business hours.
void parseBusinessRooms(const std::string& text, orsp::BusinessHours& hours, const std::string& option) {
    hours.roomTypes.clear();
    for (const std::string& name : util::split(text, ',')) {
        int type = -1;
        for (int t = 0; t < orsp::kNumRoomTypes; ++t) {
            if (util::toLower(std::string(util::trim(name))) == orsp::roomTypeName(t)) type = t;
        }
        if (type < 0) throw ParseError(std::format("{}: invalid room type '{}': use bed, or, icu, ward", option, name));
        if (!std::ranges::contains(hours.roomTypes, type)) hours.roomTypes.push_back(type);
    }
    std::ranges::sort(hours.roomTypes);
}

/// Applies one "key=value" assignment of --param to the solver parameters.
/// @throws ParseError if the text has no '=' or the key or value is invalid.
void setParameter(CommandLine& line, const std::string& assignment) {
    const std::size_t equals = assignment.find('=');
    if (equals == std::string::npos) throw ParseError(std::format("--param expects key=value but found '{}'", assignment));
    line.solver.parameters.set(assignment.substr(0, equals), assignment.substr(equals + 1));
}

}  // namespace

CommandLine parseCommandLine(const std::vector<std::string>& arguments) {
    CommandLine line;
    ArgumentReader reader(arguments);
    while (!reader.done()) {
        std::string option = reader.next();
        std::optional<std::string> inlineValue;
        if (option.starts_with("--")) {
            const std::size_t equals = option.find('=');
            if (equals != std::string::npos) {
                inlineValue = option.substr(equals + 1);
                option.resize(equals);
            }
        } else if (!option.starts_with("-")) {
            if (!line.instancePath.empty()) throw ParseError(std::format("unexpected argument '{}'", option));
            line.instancePath = option;  // the instance can also be given without -i
            continue;
        }
        auto value = [&] { return reader.value(option, inlineValue); };

        if (option == "-h" || option == "--help") line.showHelp = true;
        else if (option == "--version") line.showVersion = true;
        else if (option == "-i" || option == "--instance") line.instancePath = value();
        else if (option == "-m" || option == "--method") line.solver.method = metaheuristics::parseMethod(value());
        else if (option == "-t" || option == "--time") line.solver.stop.timeLimit = parseSeconds(value(), option);
        else if (option == "-r" || option == "--runs") line.runs = parseCount(value(), option);
        else if (option == "-s" || option == "--seed") {
            const std::string text = value();
            try {
                line.seed = std::stoull(text);
            } catch (const std::exception&) {
                throw ParseError(std::format("{}: '{}' is not a non-negative integer", option, text));
            }
        } else if (option == "-j" || option == "--threads") line.solver.threads = parseCount(value(), option);
        else if (option == "--max-evals") {
            const std::string text = value();
            try {
                line.solver.stop.maxEvaluations = std::stoll(text);
            } catch (const std::exception&) {
                throw ParseError(std::format("{}: '{}' is not an integer", option, text));
            }
            if (line.solver.stop.maxEvaluations < 1) throw ParseError("--max-evals must be at least 1");
        } else if (option == "--target") line.solver.stop.target = util::parseDouble(value(), option);
        else if (option == "-p" || option == "--param") setParameter(line, value());
        else if (option == "--params") line.solver.parameters.load(value());
        else if (option == "--list-params") line.listParameters = true;
        else if (option == "--shaking") line.solver.parameters.set("shaking.moves", value());
        else if (option == "--local-search") line.solver.parameters.set("rvnd.neighborhoods", value());
        else if (option == "--no-local-search") line.solver.parameters.brkga.localSearch = false;
        else if (option == "--no-availability") line.decoder.useAvailability = false;
        else if (option == "--priorities") line.decoder.usePriorities = true;
        else if (option == "--business-hours") {
            parseBusinessHours(value(), line.read.businessHours, option);
            line.read.businessHoursMode = orsp::BusinessHoursMode::Always;
        } else if (option == "--no-business-hours") line.read.businessHoursMode = orsp::BusinessHoursMode::Never;
        else if (option == "--business-start") parseBusinessStart(value(), line.read.businessHours, option);
        else if (option == "--business-weeks") line.read.businessHours.weeks = parseCount(value(), option);
        else if (option == "--business-after") {
            const std::string after = value();
            if (after != "closed" && after != "open") throw ParseError(std::format("{} must be closed or open", option));
            line.read.businessHours.openAfter = after == "open";
        } else if (option == "--business-rooms") parseBusinessRooms(value(), line.read.businessHours, option);
        else if (option == "--legacy-decoder") {
            const bool availability = line.decoder.useAvailability;
            const bool priorities = line.decoder.usePriorities;
            line.decoder = orsp::DecoderOptions::legacy();
            line.decoder.useAvailability = availability;
            line.decoder.usePriorities = priorities;
        } else if (option == "-o" || option == "--results") line.resultsPath = value();
        else if (option == "--schedule") line.schedulePath = value();
        else if (option == "--validate") line.validate = true;
        else if (option == "--lower-bounds") line.lowerBounds = true;
        else if (option == "--write-lp") {
            line.lpPrefix = value();
            line.lowerBounds = true;
        }
        else if (option == "-q" || option == "--quiet") line.quiet = true;
        else throw ParseError(std::format("unknown option '{}' (see --help)", option));

        if (inlineValue && (option == "--help" || option == "--version" || option == "--list-params" ||
                            option == "--no-local-search" || option == "--no-availability" || option == "--priorities" ||
                            option == "--no-business-hours" || option == "--lower-bounds" ||
                            option == "--legacy-decoder" || option == "--validate" || option == "--quiet")) {
            throw ParseError(std::format("option {} takes no value", option));
        }
    }
    line.solver.seed = line.seed;
    line.read.businessHours.validate();
    if (!line.showHelp && !line.showVersion && !line.listParameters && line.instancePath.empty()) {
        throw ParseError("no instance given (use --instance FILE, or --help)");
    }
    return line;
}

std::string usage() {
    return R"(Usage: orsp --instance FILE [options]

Solves an Integrated Operating Room Scheduling Problem instance with a Random-Key
Optimizer metaheuristic and prints the best makespan found (in days).

Instance and model
  -i, --instance FILE      instance file: case-study format (instances/case-study) or
                           literature format (instances/literature)
      --no-availability    ignore availability slots of rooms, surgeons and patients,
                           business hours included (the paper's "No AS" case-study scenario)
      --priorities         schedule surgeries with higher priority first
      --legacy-decoder     decode exactly like the original case-study program (no
                           equipment booking, rooms released while a patient is blocked)

Business hours (become availability slots of the rooms when the instance is read)
      --business-hours "DAYS HH:MM-HH:MM"
                           give business hours to every instance, e.g. "mon-fri 08:00-17:00";
                           without it, only rooms named by BUSINESS_START records follow them
                           (the admission rooms and ORs of the literature business-hours set),
                           Monday to Friday 08:00-17:00
      --no-business-hours  ignore BUSINESS_START records
      --business-start "DAY HH:MM"
                           weekday and clock time of time 0 (default "mon 08:00")
      --business-weeks N   weeks of business hours (default 52)
      --business-after closed|open
                           rooms after the last week: closed for good (default) or always free
      --business-rooms LIST
                           room types that may follow them: bed (literature: admission), or,
                           icu, ward; default: those the records name, or with
                           --business-hours, or ("--business-rooms or": ORs only)

Method and stopping rule
  -m, --method NAME        brkga-ql (default), brkga (fixed parameters), sa, ils
  -t, --time SECONDS       time limit of each run (default 60)
      --max-evals N        also stop after N decoder calls (reproducible runs)
      --target VALUE       also stop when a makespan <= VALUE days is found (TTT plots)
  -r, --runs N             independent runs (default 1)
  -s, --seed N             base random seed (default 1); run r uses seed N + r - 1
  -j, --threads N          cooperating search threads per run (default 1; RKO v1.0 used 9)

Parameters (defaults are the paper's values; see --list-params)
  -p, --param KEY=VALUE    set one parameter, e.g. --param sa.alpha=0.97
      --params FILE        read "key = value" lines from FILE (e.g. config/paper.ini)
      --list-params        print all parameters with their current values and exit
      --shaking LIST       shaking moves: random,mirror,swap,swap-neighbor (ablation)
      --local-search LIST  RVND neighbourhoods: swap,mirror,nelder-mead,farey (ablation)
      --no-local-search    BRKGA without the clustering and RVND phase (ablation)

Lower bounds (no search; they hold for the model chosen above)
      --lower-bounds       print lower bounds on the makespan (held rooms = the paper's
                           Bed model, rooms by type = its OR model, surgeons, equipment,
                           single surgery), computed in milliseconds, and exit
      --write-lp PREFIX    also write the paper's two relaxed models as MIPs in LP format,
                           PREFIX-held.lp and PREFIX-or.lp, for a MIP solver (e.g. gurobi_cl)

Output
  -o, --results FILE       append one CSV row per run to FILE
      --schedule FILE      write the best schedule found as CSV (see scripts/plot_schedule.py)
      --validate           check every best schedule with the independent validator
  -q, --quiet              print only the summary
  -h, --help               show this help
      --version            show the version
)";
}

}  // namespace app
