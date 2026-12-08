#include "app/Report.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <numeric>
#include <stdexcept>

namespace app {

namespace {

/// Quotes a CSV field when it contains a separator, a quote or a line break.
std::string csv(const std::string& field) {
    if (field.find_first_of(",\"\n") == std::string::npos) return field;
    std::string quoted = "\"";
    for (char c : field) {
        if (c == '"') quoted += '"';
        quoted += c;
    }
    return quoted + '"';
}

/// Opens @p path for writing with @p mode, creating missing parent directories.
/// @throws std::runtime_error if the file cannot be opened.
std::ofstream openForWriting(const std::string& path, std::ios::openmode mode) {
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent);
    std::ofstream file(path, mode);
    if (!file) throw std::runtime_error(std::format("cannot write '{}'", path));
    return file;
}

}  // namespace

void appendResults(const std::string& path, const std::vector<RunRecord>& records) {
    std::error_code error;
    const bool fresh = !std::filesystem::exists(path, error) || std::filesystem::file_size(path, error) == 0;
    std::ofstream file = openForWriting(path, std::ios::app);
    if (fresh) {
        file << "instance,file,method,run,seed,threads,time_limit,max_evals,decoder,availability,"
                "best_days,best_minutes,time_to_best,total_time,evaluations,settings\n";
    }
    for (const RunRecord& r : records) {
        file << std::format("{},{},{},{},{},{},{},{},{},{},{:.6f},{},{:.3f},{:.3f},{},{}\n", csv(r.instance),
                            csv(r.file), r.method, r.run, r.seed, r.threads, r.timeLimit, r.maxEvaluations, r.decoder,
                            r.availability ? 1 : 0, r.bestDays, r.bestMinutes, r.timeToBest, r.totalTime, r.evaluations,
                            csv(r.settings));
    }
    if (!file) throw std::runtime_error(std::format("cannot write '{}'", path));
}

void writeSchedule(const std::string& path, const orsp::Instance& instance, const orsp::Schedule& schedule) {
    // First global unit index of each equipment type, to print units as type#k.
    std::vector<int> unitBegin(instance.equipment.size() + 1, 0);
    for (std::size_t f = 0; f < instance.equipment.size(); ++f) unitBegin[f + 1] = unitBegin[f] + instance.equipment[f].units;

    std::ofstream file = openForWriting(path, std::ios::trunc);
    file << "order,surgery,task,room_type,room,start,end,blocking,surgeon,equipment,held_room\n";
    for (std::size_t position = 0; position < schedule.sequence.size(); ++position) {
        const int s = schedule.sequence[position];
        const orsp::Surgery& surgery = instance.surgeries[static_cast<std::size_t>(s)];
        const int held = schedule.heldRoom.empty() ? -1 : schedule.heldRoom[static_cast<std::size_t>(s)];
        const std::string heldName = held >= 0 ? instance.rooms[static_cast<std::size_t>(held)].name : "";
        for (int e = surgery.firstEvent; e < surgery.firstEvent + surgery.numEvents; ++e) {
            const orsp::Event& event = instance.events[static_cast<std::size_t>(e)];
            const orsp::ScheduledTask& task = schedule.tasks[static_cast<std::size_t>(e)];
            std::string equipment;
            for (std::size_t q = 0; q < task.equipmentUnits.size() && q < event.equipment.size(); ++q) {
                const auto type = static_cast<std::size_t>(event.equipment[q]);
                if (!equipment.empty()) equipment += ';';
                equipment += std::format("{}#{}", instance.equipment[type].name, task.equipmentUnits[q] - unitBegin[type] + 1);
            }
            const std::string surgeon = event.needsSurgeon && surgery.surgeon >= 0
                                            ? instance.surgeons[static_cast<std::size_t>(surgery.surgeon)].name
                                            : "";
            file << std::format("{},{},{},{},{},{},{},{},{},{},{}\n", position + 1, csv(surgery.name), csv(event.name),
                                orsp::roomTypeName(event.roomType),
                                csv(instance.rooms[static_cast<std::size_t>(task.room)].name), task.start, task.end,
                                task.blocking, csv(surgeon), csv(equipment), csv(heldName));
        }
    }
    if (!file) throw std::runtime_error(std::format("cannot write '{}'", path));
}

Statistics summarize(const std::vector<RunRecord>& records) {
    Statistics stats;
    const double count = static_cast<double>(records.size());
    stats.best = std::ranges::min(records, {}, &RunRecord::bestDays).bestDays;
    for (const RunRecord& r : records) {
        stats.mean += r.bestDays / count;
        stats.meanTimeToBest += r.timeToBest / count;
        stats.meanTotalTime += r.totalTime / count;
    }
    if (records.size() > 1) {
        double squares = 0.0;
        for (const RunRecord& r : records) squares += (r.bestDays - stats.mean) * (r.bestDays - stats.mean);
        stats.standardDeviation = std::sqrt(squares / (count - 1.0));
    }
    return stats;
}

}  // namespace app
