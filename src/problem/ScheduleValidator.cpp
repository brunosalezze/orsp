#include "problem/ScheduleValidator.h"

#include <algorithm>
#include <format>

namespace orsp {

namespace {

struct Booking {
    int start;
    int end;
    int task;  ///< global task index, for messages
};

/// @return true if [start, end) lies inside one free slot of the initial availability (a list
///         with an even number of points has no free tail: see AvailabilityList).
bool insideAvailability(const std::vector<int>& points, int start, int end) {
    const std::size_t bounded = points.size() - points.size() % 2;  // points of the bounded slots
    if (points.size() % 2 == 1 && start >= points.back()) return true;
    for (std::size_t i = 0; i < bounded; i += 2) {
        if (points[i] <= start && end <= points[i + 1]) return true;
    }
    return false;
}

/// Sorts the bookings of one resource and reports overlaps.
void checkOverlaps(std::vector<Booking>& bookings, const std::string& resource, const Instance& instance,
                   std::vector<std::string>& errors) {
    std::ranges::sort(bookings, {}, &Booking::start);
    for (std::size_t b = 1; b < bookings.size(); ++b) {
        if (bookings[b].start < bookings[b - 1].end) {
            const Event& first = instance.events[static_cast<std::size_t>(bookings[b - 1].task)];
            const Event& second = instance.events[static_cast<std::size_t>(bookings[b].task)];
            errors.push_back(std::format("{} is double booked: task {} of surgery {} [{}, {}) and task {} of surgery {} [{}, {})",
                                         resource, first.name, instance.surgeries[static_cast<std::size_t>(first.surgery)].name,
                                         bookings[b - 1].start, bookings[b - 1].end, second.name,
                                         instance.surgeries[static_cast<std::size_t>(second.surgery)].name, bookings[b].start,
                                         bookings[b].end));
        }
    }
}

}  // namespace

std::vector<std::string> validateSchedule(const Instance& instance, const Schedule& schedule,
                                          const DecoderOptions& options) {
    std::vector<std::string> errors;
    const std::size_t numSurgeries = instance.surgeries.size();
    if (schedule.tasks.size() != instance.events.size() || schedule.heldRoom.size() != numSurgeries) {
        errors.emplace_back("schedule size does not match the instance");
        return errors;
    }
    std::vector<bool> seen(numSurgeries, false);
    for (const int k : schedule.sequence) {
        if (k < 0 || static_cast<std::size_t>(k) >= numSurgeries || seen[static_cast<std::size_t>(k)]) {
            errors.emplace_back("the sequence is not a permutation of the surgeries");
            break;
        }
        seen[static_cast<std::size_t>(k)] = true;
    }
    if (schedule.sequence.size() != numSurgeries) errors.emplace_back("the sequence does not contain every surgery");

    std::vector<std::vector<Booking>> roomBookings(instance.rooms.size());
    std::vector<std::vector<Booking>> surgeonBookings(instance.surgeons.size());
    std::vector<std::vector<Booking>> unitBookings(static_cast<std::size_t>(instance.numEquipmentUnits()));
    std::vector<int> unitType;
    for (std::size_t f = 0; f < instance.equipment.size(); ++f) {
        unitType.insert(unitType.end(), static_cast<std::size_t>(instance.equipment[f].units), static_cast<int>(f));
    }

    int makespan = 0;
    for (std::size_t k = 0; k < numSurgeries; ++k) {
        const Surgery& surgery = instance.surgeries[k];
        const std::string who = "surgery " + surgery.name;
        const int held = schedule.heldRoom[k];
        int heldUntil = -1;
        const int first = surgery.firstEvent;
        const ScheduledTask& firstTask = schedule.tasks[static_cast<std::size_t>(first)];
        if (options.useAvailability && firstTask.start < surgery.releaseTime) {
            errors.push_back(std::format("{} starts at {} before its release time {}", who, firstTask.start, surgery.releaseTime));
        }
        if (surgery.heldRoomType >= 0 && std::ranges::find(surgery.heldRoomCandidates, held) == surgery.heldRoomCandidates.end()) {
            errors.push_back(std::format("{} holds an invalid room", who));
            continue;
        }
        for (int i = 0; i < surgery.numEvents; ++i) {
            const auto t = static_cast<std::size_t>(first + i);
            const Event& event = instance.events[t];
            const ScheduledTask& task = schedule.tasks[t];
            const std::string what = std::format("task {} of {}", event.name, who);
            const bool inHeldRoom = surgery.heldRoomType >= 0 && event.roomType == surgery.heldRoomType;
            if (inHeldRoom ? task.room != held : std::ranges::find(event.eligibleRooms, task.room) == event.eligibleRooms.end()) {
                errors.push_back(what + " is in a wrong room");
                continue;
            }
            if (task.end != task.start + event.duration) errors.push_back(what + " has a wrong end time");
            if (task.blocking < 0 || task.blocking > event.blockingLimit) {
                errors.push_back(std::format("{} blocks its room for {} minutes (limit {})", what, task.blocking, event.blockingLimit));
            }
            if (i + 1 < surgery.numEvents) {
                const ScheduledTask& next = schedule.tasks[t + 1];
                if (next.start != task.end + task.blocking + event.transferTime) {
                    errors.push_back(what + " is not followed by the next task after blocking and transfer");
                }
            } else if (task.blocking != 0) {
                errors.push_back(what + " is the last task but has blocking time");
            }
            makespan = std::max(makespan, task.end);

            const int busyUntil = task.end + event.postTime;
            if (inHeldRoom) {
                heldUntil = std::max(heldUntil, busyUntil);
            } else {
                const int roomEnd = busyUntil + (options.blockingOccupiesRoom ? task.blocking : 0);
                roomBookings[static_cast<std::size_t>(task.room)].push_back({task.start, roomEnd, static_cast<int>(t)});
                if (options.useAvailability &&
                    !insideAvailability(instance.rooms[static_cast<std::size_t>(task.room)].availability,
                                        task.start, roomEnd)) {
                    errors.push_back(std::format("{} uses room {} outside its availability [{}, {})", what,
                                                 instance.rooms[static_cast<std::size_t>(task.room)].name, task.start, roomEnd));
                }
            }
            if (event.needsSurgeon) {
                const auto s = static_cast<std::size_t>(surgery.surgeon);
                surgeonBookings[s].push_back({task.start, busyUntil, static_cast<int>(t)});
                if (options.useAvailability && !insideAvailability(instance.surgeons[s].availability, task.start, busyUntil)) {
                    errors.push_back(std::format("{} uses surgeon {} outside the surgeon's availability", what, instance.surgeons[s].name));
                }
            }
            if (options.scheduleEquipment) {
                if (task.equipmentUnits.size() != event.equipment.size()) {
                    errors.push_back(what + " does not have one unit of each required equipment type");
                    continue;
                }
                for (std::size_t q = 0; q < event.equipment.size(); ++q) {
                    const int unit = task.equipmentUnits[q];
                    if (unit < 0 || static_cast<std::size_t>(unit) >= unitType.size() ||
                        unitType[static_cast<std::size_t>(unit)] != event.equipment[q]) {
                        errors.push_back(what + " uses a unit of the wrong equipment type");
                        continue;
                    }
                    unitBookings[static_cast<std::size_t>(unit)].push_back({task.start, busyUntil, static_cast<int>(t)});
                }
            }
        }
        if (held >= 0) {
            roomBookings[static_cast<std::size_t>(held)].push_back({firstTask.start, heldUntil, first});
            if (options.useAvailability &&
                !insideAvailability(instance.rooms[static_cast<std::size_t>(held)].availability, firstTask.start, heldUntil)) {
                errors.push_back(std::format("{} holds room {} outside its availability", who,
                                             instance.rooms[static_cast<std::size_t>(held)].name));
            }
        }
    }
    if (makespan != schedule.makespan) {
        errors.push_back(std::format("reported makespan {} differs from the last task end {}", schedule.makespan, makespan));
    }
    for (std::size_t r = 0; r < roomBookings.size(); ++r) {
        checkOverlaps(roomBookings[r], "room " + instance.rooms[r].name, instance, errors);
    }
    for (std::size_t s = 0; s < surgeonBookings.size(); ++s) {
        checkOverlaps(surgeonBookings[s], "surgeon " + instance.surgeons[s].name, instance, errors);
    }
    for (std::size_t u = 0; u < unitBookings.size(); ++u) {
        checkOverlaps(unitBookings[u],
                      std::format("unit {} of equipment {}", u, instance.equipment[static_cast<std::size_t>(unitType[u])].name),
                      instance, errors);
    }
    return errors;
}

}  // namespace orsp
