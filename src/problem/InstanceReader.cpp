#include "problem/InstanceReader.h"

#include "util/Text.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>

namespace orsp {

namespace {

using util::ParseError;

/// The hours a reader applies: with BusinessHoursMode::Always and no room types given, the
/// operating rooms follow them.
BusinessHours hoursToApply(const ReadOptions& options) {
    BusinessHours hours = options.businessHours;
    if (options.businessHoursMode == BusinessHoursMode::Always && hours.roomTypes.empty()) {
        hours.roomTypes = {kOperatingRoom};
    }
    return hours;
}

/// Converts a string of '0'/'1' characters into a vector of flags of the expected length.
std::vector<bool> parseBits(const std::string& bits, std::size_t expected, const std::string& where,
                            std::string_view what) {
    if (bits.size() != expected || bits.find_first_not_of("01") != std::string::npos) {
        throw ParseError(std::format("{}: {} must be {} characters '0'/'1' but is '{}'", where, what, expected, bits));
    }
    std::vector<bool> flags(expected);
    for (std::size_t i = 0; i < expected; ++i) flags[i] = bits[i] == '1';
    return flags;
}

/// Reads "numPoints point..." (an availability list) from the case-study token stream.
std::vector<int> readPoints(util::TokenReader& reader, std::string_view owner) {
    const int count = reader.nextInt(std::format("number of availability points of {}", owner));
    if (count < 1) throw ParseError(std::format("{}: {} has an empty availability list", reader.where(), owner));
    std::vector<int> points(static_cast<std::size_t>(count));
    for (int& point : points) point = reader.nextInt(std::format("availability point of {}", owner));
    return points;
}

}  // namespace

Instance readCaseStudyInstance(std::istream& input, const std::string& name, const ReadOptions& options) {
    util::TokenReader reader(input, name);
    Instance instance;
    instance.name = name;
    instance.format = InstanceFormat::CaseStudy;

    const int numSurgeons = reader.nextInt("number of surgeons");
    const int numSurgeries = reader.nextInt("number of surgeries");
    const int numRooms = reader.nextInt("number of rooms");
    instance.numSurgeryTypes = reader.nextInt("number of surgery types");
    const int numEquipmentTypes = reader.nextInt("number of equipment types");
    if (numSurgeons < 0 || numSurgeries < 1 || numRooms < 1 || instance.numSurgeryTypes < 1 || numEquipmentTypes < 0) {
        throw ParseError(std::format("{}: invalid header", reader.where()));
    }

    std::unordered_map<std::string, int> surgeonIndex;
    for (int s = 0; s < numSurgeons; ++s) {
        Surgeon surgeon;
        surgeon.name = reader.next("surgeon name");
        surgeon.availability = readPoints(reader, "surgeon " + surgeon.name);
        surgeonIndex.emplace(surgeon.name, s);
        instance.surgeons.push_back(std::move(surgeon));
    }
    for (int e = 0; e < numEquipmentTypes; ++e) {
        EquipmentType type;
        type.name = reader.next("equipment name");
        type.units = reader.nextInt("number of units of equipment " + type.name);
        instance.equipment.push_back(std::move(type));
    }
    for (int k = 0; k < numSurgeries; ++k) {
        Surgery surgery;
        surgery.name = reader.next("surgery name");
        surgery.surgeryType = reader.nextInt("surgery type");
        const std::string surgeon = reader.next("surgeon name");
        surgery.priority = reader.nextInt("priority");
        surgery.releaseTime = reader.nextInt("patient availability");
        surgery.numEvents = reader.nextInt("number of tasks");
        surgery.firstEvent = static_cast<int>(instance.events.size());
        auto it = surgeonIndex.find(surgeon);
        if (it == surgeonIndex.end()) {
            // The original reader returned -1 here and the decoder then read surgeons[-1]
            // (undefined behaviour). An undeclared surgeon is taken as always available.
            instance.warnings.push_back(std::format("{}: surgery {} refers to surgeon {}, who is not declared; "
                                                    "assuming this surgeon is always available",
                                                    reader.where(), surgery.name, surgeon));
            Surgeon added;
            added.name = surgeon;
            it = surgeonIndex.emplace(surgeon, static_cast<int>(instance.surgeons.size())).first;
            instance.surgeons.push_back(std::move(added));
        }
        surgery.surgeon = it->second;
        if (surgery.surgeryType < 0 || surgery.surgeryType >= instance.numSurgeryTypes) {
            throw ParseError(std::format("{}: surgery {} has invalid type {}", reader.where(), surgery.name, surgery.surgeryType));
        }
        for (int i = 0; i < surgery.numEvents; ++i) {
            Event event;
            event.surgery = k;
            event.name = reader.next("task name");
            event.roomType = reader.nextInt("room type");
            event.duration = reader.nextInt("duration");
            event.blockingLimit = reader.nextInt("blocking limit");
            event.transferTime = reader.nextInt("transfer time");
            event.postTime = reader.nextInt("post time");
            const std::vector<bool> bits = parseBits(reader.next("equipment flags"),
                                                     static_cast<std::size_t>(numEquipmentTypes), reader.where(),
                                                     "equipment flags");
            for (int f = 0; f < numEquipmentTypes; ++f) {
                if (bits[static_cast<std::size_t>(f)]) event.equipment.push_back(f);
            }
            instance.events.push_back(std::move(event));
        }
        // The patient returns to the bed of the first task, which stays reserved meanwhile.
        const Event& first = instance.events[static_cast<std::size_t>(surgery.firstEvent)];
        if (first.roomType == kBed) surgery.heldRoomType = kBed;
        instance.surgeries.push_back(std::move(surgery));
    }
    for (int r = 0; r < numRooms; ++r) {
        Room room;
        room.name = reader.next("room name");
        room.type = reader.nextInt("room type");
        if (room.type == kOperatingRoom) {
            room.surgeryTypes = parseBits(reader.next("surgery types of operating room " + room.name),
                                          static_cast<std::size_t>(instance.numSurgeryTypes), reader.where(),
                                          "surgery types of operating room " + room.name);
        }
        if (room.type == kBed) {
            room.availability = {reader.nextInt("availability of bed " + room.name)};
        } else {
            room.availability = readPoints(reader, "room " + room.name);
        }
        instance.rooms.push_back(std::move(room));
    }
    if (!reader.atEnd()) throw ParseError(std::format("{}: unexpected data after the last room", reader.where()));
    // Case-study files have no business-hours records: their rooms follow business hours only
    // when asked for.
    if (options.businessHoursMode == BusinessHoursMode::Always) {
        applyBusinessHours(instance, hoursToApply(options), std::vector<bool>(instance.rooms.size(), true));
    }
    instance.finalize();
    return instance;
}

namespace {

/// Splits a task identifier such as "J12_03" into its job ("J12") and task number (3).
std::pair<std::string, int> splitTaskId(const std::string& id, const std::string& where) {
    const std::size_t underscore = id.find('_');
    if (id.empty() || id[0] != 'J' || underscore == std::string::npos) {
        throw ParseError(std::format("{}: invalid task identifier '{}'", where, id));
    }
    return {id.substr(0, underscore), util::parseInt(id.substr(underscore + 1), where)};
}

/// Extracts the room type from a machine name such as "M2_07" (group 2 -> type 1).
int machineType(const std::string& machine, const std::string& where) {
    const std::size_t underscore = machine.find('_');
    if (machine.size() < 2 || machine[0] != 'M' || underscore == std::string::npos) {
        throw ParseError(std::format("{}: invalid machine name '{}'", where, machine));
    }
    const int group = util::parseInt(machine.substr(1, underscore - 1), where);
    if (group < 1 || group > kNumRoomTypes) {
        throw ParseError(std::format("{}: machine group {} is not between 1 and {}", where, group, kNumRoomTypes));
    }
    return group - 1;
}

struct LiteratureTask {
    int number = 0;
    Event event;
};

}  // namespace

Instance readLiteratureInstance(std::istream& input, const std::string& name, const ReadOptions& options) {
    Instance instance;
    instance.name = name;
    instance.format = InstanceFormat::Literature;
    instance.numSurgeryTypes = 1;

    std::vector<std::string> jobNames;                          // in order of first appearance
    std::unordered_map<std::string, std::vector<LiteratureTask>> jobTasks;
    std::unordered_map<std::string, int> roomIndex;
    std::map<std::string, std::pair<std::string, std::string>> captures;  // job -> (held task, from task)
    std::vector<bool> hasAvailability;                                    // per room: AVAILABILITY record read
    std::vector<std::pair<std::string, std::string>> businessStarts;      // (task or machine, where)

    // Returns the task with identifier `id`, which must have been declared by a J record.
    auto findTask = [&](const std::string& id, const std::string& where) -> Event& {
        const auto [job, number] = splitTaskId(id, where);
        const auto it = jobTasks.find(job);
        if (it != jobTasks.end()) {
            for (LiteratureTask& task : it->second) {
                if (task.number == number) return task.event;
            }
        }
        throw ParseError(std::format("{}: unknown task {}", where, id));
    };

    std::string line;
    int lineNumber = 0;
    std::vector<std::vector<std::string>> deferred;  // non-J records, processed after all tasks
    std::vector<std::string> deferredWhere;
    while (std::getline(input, line)) {
        ++lineNumber;
        const std::string where = std::format("{}:{}", name, lineNumber);
        std::vector<std::string> fields = util::split(line, ',');
        if (fields.empty() || fields[0] == "+" || fields[0].starts_with('#')) continue;
        if (fields.size() >= 4 && fields[2] == "BLOCKING") {
            const auto [job, number] = splitTaskId(fields[1], where);
            if (job != fields[0]) throw ParseError(std::format("{}: task {} does not belong to job {}", where, fields[1], fields[0]));
            if (fields.size() < 6 || fields.size() % 2 != 0) {
                throw ParseError(std::format("{}: expected machine/duration pairs after the blocking limit", where));
            }
            LiteratureTask task;
            task.number = number;
            task.event.name = fields[1].substr(fields[1].find('_') + 1);
            task.event.blockingLimit = util::parseInt(fields[3], where);
            task.event.roomType = machineType(fields[4], where);
            task.event.duration = util::parseInt(fields[5], where);
            for (std::size_t f = 4; f + 1 < fields.size(); f += 2) {
                const std::string& machine = fields[f];
                if (machineType(machine, where) != task.event.roomType) {
                    throw ParseError(std::format("{}: task {} mixes machines of different groups", where, fields[1]));
                }
                if (util::parseInt(fields[f + 1], where) != task.event.duration) {
                    throw ParseError(std::format("{}: machine-dependent durations are not supported (task {})", where, fields[1]));
                }
                auto [it, inserted] = roomIndex.try_emplace(machine, static_cast<int>(instance.rooms.size()));
                if (inserted) {
                    Room room;
                    room.name = machine;
                    room.type = task.event.roomType;
                    instance.rooms.push_back(std::move(room));
                }
                task.event.eligibleRooms.push_back(it->second);
            }
            if (!jobTasks.contains(job)) jobNames.push_back(job);
            jobTasks[job].push_back(std::move(task));
            continue;
        }
        const std::string& kind = fields[0];
        if (kind == "BUSINESS_START") {  // BUSINESS_START,task or machine,number (the number is not used)
            if (fields.size() < 2) throw ParseError(std::format("{}: incomplete BUSINESS_START record", where));
            businessStarts.emplace_back(fields[1], where);
            continue;
        }
        if (kind == "OVERLAP" || kind == "POST_SETUP" || kind == "CAPTURE" || kind == "AVAILABILITY") {
            if (fields.size() < 3) throw ParseError(std::format("{}: incomplete {} record", where, kind));
            deferred.push_back(std::move(fields));
            deferredWhere.push_back(where);
        } else if (kind == "SYNCHRONIZE" || kind == "GROUP") {
            continue;  // not part of the model used in the paper
        } else {
            throw ParseError(std::format("{}: unknown record '{}'", where, kind));
        }
    }

    for (std::size_t d = 0; d < deferred.size(); ++d) {
        const std::vector<std::string>& fields = deferred[d];
        const std::string& where = deferredWhere[d];
        const std::string& kind = fields[0];
        if (kind == "OVERLAP") {
            findTask(fields[1], where).transferTime = util::parseInt(fields[2], where);
        } else if (kind == "POST_SETUP") {
            findTask(fields[1], where).postTime = util::parseInt(fields[2], where);
        } else if (kind == "AVAILABILITY") {  // AVAILABILITY,machine,point,point,...
            const auto room = roomIndex.find(fields[1]);
            if (room == roomIndex.end()) throw ParseError(std::format("{}: unknown machine {}", where, fields[1]));
            hasAvailability.resize(instance.rooms.size());
            if (hasAvailability[static_cast<std::size_t>(room->second)]) {
                throw ParseError(std::format("{}: second AVAILABILITY record for machine {}", where, fields[1]));
            }
            hasAvailability[static_cast<std::size_t>(room->second)] = true;
            std::vector<int>& points = instance.rooms[static_cast<std::size_t>(room->second)].availability;
            points.clear();
            for (std::size_t f = 2; f < fields.size(); ++f) points.push_back(util::parseInt(fields[f], where));
        } else {  // CAPTURE,held task,from task
            const auto heldJob = splitTaskId(fields[1], where).first;
            const auto fromJob = splitTaskId(fields[2], where).first;
            if (heldJob != fromJob) throw ParseError(std::format("{}: CAPTURE must refer to tasks of one job", where));
            findTask(fields[1], where);
            findTask(fields[2], where);
            captures[heldJob] = {fields[1], fields[2]};
        }
    }

    // Business hours: the rooms named by BUSINESS_START records, directly (a machine) or as the
    // rooms of a task. The original files flag the admission and surgery tasks of every job, and
    // both follow business hours, as in the program that produced the paper's results
    // (ReadOptions::businessHours.roomTypes can narrow this, e.g. to the operating rooms).
    std::vector<bool> businessRooms(instance.rooms.size(), options.businessHoursMode == BusinessHoursMode::Always);
    for (const auto& [id, where] : businessStarts) {
        if (id.starts_with('M')) {
            const auto room = roomIndex.find(id);
            if (room == roomIndex.end()) throw ParseError(std::format("{}: unknown machine {}", where, id));
            businessRooms[static_cast<std::size_t>(room->second)] = true;
        } else {
            for (int r : findTask(id, where).eligibleRooms) businessRooms[static_cast<std::size_t>(r)] = true;
        }
    }

    if (jobNames.empty()) throw ParseError(std::format("{}: no tasks found", name));
    for (const std::string& job : jobNames) {
        std::vector<LiteratureTask>& tasks = jobTasks[job];
        std::ranges::sort(tasks, {}, &LiteratureTask::number);
        Surgery surgery;
        surgery.name = job;
        surgery.firstEvent = static_cast<int>(instance.events.size());
        surgery.numEvents = static_cast<int>(tasks.size());
        const int k = static_cast<int>(instance.surgeries.size());
        if (const auto capture = captures.find(job); capture != captures.end()) {
            const int heldNumber = splitTaskId(capture->second.first, name).second;
            const int fromNumber = splitTaskId(capture->second.second, name).second;
            if (fromNumber != tasks.front().number) {
                throw ParseError(std::format("{}: job {} captures a room from a task other than its first one", name, job));
            }
            for (const LiteratureTask& task : tasks) {
                if (task.number == heldNumber) surgery.heldRoomType = task.event.roomType;
            }
        }
        for (LiteratureTask& task : tasks) {
            task.event.surgery = k;
            instance.events.push_back(std::move(task.event));
        }
        instance.surgeries.push_back(std::move(surgery));
    }

    if (options.businessHoursMode != BusinessHoursMode::Never) {
        applyBusinessHours(instance, hoursToApply(options), businessRooms);
    }
    instance.finalize();
    return instance;
}

Instance readInstance(const std::filesystem::path& path, const ReadOptions& options) {
    std::ifstream file(path);
    if (!file) throw util::ParseError(std::format("cannot open instance file '{}'", path.string()));
    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string content = buffer.str();
    const std::string name = path.filename().replace_extension().string();
    // Literature files are comma separated; case-study files contain only numbers and names.
    // Comment lines (#), which only literature files may contain, are skipped.
    bool literature = false;
    std::istringstream lines(content);
    for (std::string line; std::getline(lines, line);) {
        if (util::trim(line).empty()) continue;
        literature = line.starts_with('#') || line.find(',') != std::string::npos;
        break;
    }
    std::istringstream input(content);
    return literature ? readLiteratureInstance(input, name, options) : readCaseStudyInstance(input, name, options);
}

}  // namespace orsp
