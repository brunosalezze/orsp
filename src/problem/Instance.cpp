#include "problem/Instance.h"

#include "util/Text.h"

#include <algorithm>
#include <format>

namespace orsp {

std::string_view roomTypeName(int type) {
    switch (type) {
        case kBed: return "bed";
        case kOperatingRoom: return "or";
        case kIcu: return "icu";
        case kWard: return "ward";
        default: return "unknown";
    }
}

std::vector<int> Instance::roomsPerType() const {
    std::vector<int> count(kNumRoomTypes, 0);
    for (const Room& room : rooms) ++count[static_cast<std::size_t>(room.type)];
    return count;
}

int Instance::shortestTask() const {
    int shortest = AvailabilityList::kInfinity;
    for (const Event& event : events) shortest = std::min(shortest, event.useTime());
    return events.empty() ? 0 : shortest;
}

int Instance::numEquipmentUnits() const {
    int units = 0;
    for (const EquipmentType& type : equipment) units += type.units;
    return units;
}

int Instance::closedFrom() const {
    int earliest = -1;
    for (const Room& room : rooms) {
        if (!AvailabilityList::isClosed(room.availability)) continue;
        const int end = room.availability.back();
        if (earliest < 0 || end < earliest) earliest = end;
    }
    return earliest;
}

namespace {

/// Throws util::ParseError("instance: message") when @p condition is false (checks of finalize()).
void require(bool condition, const std::string& instance, const std::string& message) {
    if (!condition) throw util::ParseError(std::format("{}: {}", instance, message));
}

void checkAvailability(const std::vector<int>& points, const std::string& instance,
                       const std::string& owner) {
    require(!points.empty(), instance, std::format("availability list of {} is empty", owner));
    require(std::ranges::is_sorted(points), instance,
            std::format("availability list of {} is not sorted", owner));
    require(points.front() >= 0 && points.back() < AvailabilityList::kClosedTail, instance,
            std::format("availability list of {} has a time outside [0, {})", owner, AvailabilityList::kClosedTail));
}

/// @return The longest time a task can stay in a subject with this list (INT_MAX if it ever
///         becomes free forever).
int longestSlot(const std::vector<int>& points) {
    if (!AvailabilityList::isClosed(points)) return AvailabilityList::kInfinity;
    int longest = 0;
    for (std::size_t i = 0; i + 1 < points.size(); i += 2) longest = std::max(longest, points[i + 1] - points[i]);
    return longest;
}

}  // namespace

void Instance::finalize() {
    require(!surgeries.empty(), name, "no surgeries");
    for (const Room& room : rooms) {
        require(room.type >= 0 && room.type < kNumRoomTypes, name,
                std::format("room {} has invalid type {}", room.name, room.type));
        checkAvailability(room.availability, name, "room " + room.name);
    }
    for (const Surgeon& surgeon : surgeons) checkAvailability(surgeon.availability, name, "surgeon " + surgeon.name);
    for (const EquipmentType& type : equipment) {
        require(type.units >= 1, name, std::format("equipment {} has no units", type.name));
    }

    for (std::size_t k = 0; k < surgeries.size(); ++k) {
        Surgery& surgery = surgeries[k];
        require(surgery.numEvents >= 1, name, std::format("surgery {} has no tasks", surgery.name));
        require(surgery.surgeon < static_cast<int>(surgeons.size()), name,
                std::format("surgery {} refers to an unknown surgeon", surgery.name));
        int surgeonTasks = 0;
        std::vector<int> nonHeldTypes;
        std::vector<int> equipmentUses;
        for (int i = 0; i < surgery.numEvents; ++i) {
            Event& event = events[static_cast<std::size_t>(surgery.firstEvent + i)];
            const std::string task = std::format("task {} of surgery {}", event.name, surgery.name);
            require(event.surgery == static_cast<int>(k), name, task + " is not linked to its surgery");
            require(event.roomType >= 0 && event.roomType < kNumRoomTypes, name, task + " has an invalid room type");
            require(event.duration >= 0 && event.postTime >= 0 && event.transferTime >= 0 &&
                        event.blockingLimit >= 0,
                    name, task + " has a negative time");
            if (event.eligibleRooms.empty()) {
                for (std::size_t r = 0; r < rooms.size(); ++r) {
                    const Room& room = rooms[r];
                    if (room.type != event.roomType) continue;
                    if (room.type == kOperatingRoom && !room.surgeryTypes.empty()) {
                        const auto type = static_cast<std::size_t>(surgery.surgeryType);
                        if (type >= room.surgeryTypes.size() || !room.surgeryTypes[type]) continue;
                    }
                    event.eligibleRooms.push_back(static_cast<int>(r));
                }
            }
            require(!event.eligibleRooms.empty(), name, task + " has no compatible room");
            int longest = 0;
            for (int r : event.eligibleRooms) {
                const Room& room = rooms[static_cast<std::size_t>(r)];
                require(room.type == event.roomType, name, task + " lists a room of another type");
                longest = std::max(longest, longestSlot(room.availability));
            }
            require(event.useTime() <= longest, name,
                    std::format("{} needs {} minutes, longer than every availability slot of its rooms", task,
                                event.useTime()));
            event.needsSurgeon = event.roomType == kOperatingRoom && surgery.surgeon >= 0;
            surgeonTasks += event.needsSurgeon ? 1 : 0;
            require(event.roomType != surgery.heldRoomType || (!event.needsSurgeon && event.equipment.empty()), name,
                    task + " takes place in the held room and cannot need a surgeon or equipment");
            if (event.roomType != surgery.heldRoomType) nonHeldTypes.push_back(event.roomType);
            for (int f : event.equipment) {
                require(f >= 0 && f < static_cast<int>(equipment.size()), name, task + " requires unknown equipment");
                equipmentUses.push_back(f);
            }
        }
        // The greedy insertion books all resources of a surgery only after placing all its tasks,
        // so one surgery must not need the same resource for two different tasks.
        require(surgeonTasks <= 1, name,
                std::format("surgery {} needs its surgeon in more than one task", surgery.name));
        std::ranges::sort(nonHeldTypes);
        require(std::ranges::adjacent_find(nonHeldTypes) == nonHeldTypes.end(), name,
                std::format("surgery {} visits the same room type twice", surgery.name));
        std::ranges::sort(equipmentUses);
        require(std::ranges::adjacent_find(equipmentUses) == equipmentUses.end(), name,
                std::format("surgery {} needs the same equipment type in two tasks", surgery.name));

        if (surgery.heldRoomType >= 0) {
            const Event* firstHeld = nullptr;
            for (int i = 0; i < surgery.numEvents && firstHeld == nullptr; ++i) {
                const Event& event = events[static_cast<std::size_t>(surgery.firstEvent + i)];
                if (event.roomType == surgery.heldRoomType) firstHeld = &event;
            }
            require(firstHeld != nullptr, name,
                    std::format("surgery {} holds a room type it never uses", surgery.name));
            if (surgery.heldRoomCandidates.empty()) surgery.heldRoomCandidates = firstHeld->eligibleRooms;
            for (int r : surgery.heldRoomCandidates) {
                const Room& room = rooms[static_cast<std::size_t>(r)];
                require(room.availability.size() == 1, name,
                        std::format("room {} is held during whole stays, so its availability must be a single "
                                    "time from which it is free (business hours cannot apply to it)",
                                    room.name));
            }
        }
    }
}

std::string Instance::summary() const {
    const std::vector<int> perType = roomsPerType();
    const int closed = closedFrom();
    return std::format("{} ({}): {} surgeries, {} surgeons, rooms bed/or/icu/ward = {}/{}/{}/{}{}, "
                       "{} equipment types ({} units){}",
                       name, format == InstanceFormat::CaseStudy ? "case study" : "literature", surgeries.size(),
                       surgeons.size(),
                       perType[0], perType[1], perType[2], perType[3],
                       closed < 0 ? std::string() : std::format(" (some closed from day {})", closed / kMinutesPerDay),
                       equipment.size(), numEquipmentUnits(),
                       businessHours.empty() ? std::string() : "; business hours: " + businessHours);
}

}  // namespace orsp
