#include "problem/GreedyInsertionDecoder.h"

#include <algorithm>
#include <climits>
#include <format>
#include <stdexcept>

namespace orsp {

GreedyInsertionDecoder::GreedyInsertionDecoder(const Instance& instance, DecoderOptions options)
    : instance_(instance), options_(options), minSlotLength_(instance.shortestTask()) {
    for (const Room& room : instance.rooms) {
        if (options_.useAvailability) initialRooms_.emplace_back(room.availability);
        else initialRooms_.emplace_back();
    }
    for (const Surgeon& surgeon : instance.surgeons) {
        if (options_.useAvailability) initialSurgeons_.emplace_back(surgeon.availability);
        else initialSurgeons_.emplace_back();
    }
    unitBegin_.push_back(0);
    for (const EquipmentType& type : instance.equipment) {
        for (int u = 0; u < type.units; ++u) initialUnits_.emplace_back();
        unitBegin_.push_back(static_cast<int>(initialUnits_.size()));
    }
    // Free slots shorter than every task can never be used (shrinkList of the original code,
    // which used the fixed threshold SRNK_THRESHOLD = 60).
    for (auto* lists : {&initialRooms_, &initialSurgeons_, &initialUnits_}) {
        for (AvailabilityList& list : *lists) {
            list.dropShortSlots(minSlotLength_);
            list.loadOnDemand();  // long lists, such as a year of business hours: see AvailabilityList
        }
    }
    rooms_ = initialRooms_;
    surgeons_ = initialSurgeons_;
    units_ = initialUnits_;

    int maxTasks = 0;
    for (const Surgery& surgery : instance.surgeries) maxTasks = std::max(maxTasks, surgery.numEvents);
    for (const Event& event : instance.events) {
        maxEquipmentPerTask_ = std::max(maxEquipmentPerTask_, static_cast<int>(event.equipment.size()));
    }
    for (auto* buffer : {&start_, &end_, &blocking_, &room_, &roomSlot_}) buffer->resize(static_cast<std::size_t>(maxTasks));
    unitChoice_.resize(static_cast<std::size_t>(maxTasks * maxEquipmentPerTask_));
    sortBuffer_.resize(static_cast<std::size_t>(instance.numSurgeries()));
    sequence_.resize(static_cast<std::size_t>(instance.numSurgeries()));
}

double GreedyInsertionDecoder::decode(std::span<const double> keys) {
    return static_cast<double>(run(keys, nullptr)) / kMinutesPerDay;
}

int GreedyInsertionDecoder::makespan(std::span<const double> keys) { return run(keys, nullptr); }

Schedule GreedyInsertionDecoder::schedule(std::span<const double> keys) {
    Schedule schedule;
    schedule.tasks.resize(instance_.events.size());
    schedule.heldRoom.assign(instance_.surgeries.size(), -1);
    schedule.makespan = run(keys, &schedule);
    schedule.sequence = sequence_;
    return schedule;
}

int GreedyInsertionDecoder::run(std::span<const double> keys, Schedule* out) {
    if (static_cast<int>(keys.size()) != numKeys()) {
        throw std::invalid_argument(std::format("decoder expects {} keys but received {}", numKeys(), keys.size()));
    }
    reset();
    sortSurgeries(keys);
    int makespan = 0;
    for (const int surgery : sequence_) makespan = std::max(makespan, insert(surgery, out));
    return makespan;
}

void GreedyInsertionDecoder::reset() {
    for (std::size_t r = 0; r < rooms_.size(); ++r) rooms_[r].assign(initialRooms_[r]);
    for (std::size_t s = 0; s < surgeons_.size(); ++s) surgeons_[s].assign(initialSurgeons_[s]);
    for (std::size_t u = 0; u < units_.size(); ++u) units_[u].assign(initialUnits_[u]);
}

void GreedyInsertionDecoder::sortSurgeries(std::span<const double> keys) {
    for (std::size_t k = 0; k < sortBuffer_.size(); ++k) {
        const int priority = options_.usePriorities ? instance_.surgeries[k].priority : 0;
        sortBuffer_[k] = {priority, keys[k], static_cast<int>(k)};
    }
    // Higher priority first, then increasing key; the surgery index breaks ties so that the
    // order never depends on the sorting algorithm of the standard library.
    std::ranges::sort(sortBuffer_, [](const SortEntry& a, const SortEntry& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        if (a.key != b.key) return a.key < b.key;
        return a.surgery < b.surgery;
    });
    for (std::size_t i = 0; i < sortBuffer_.size(); ++i) sequence_[i] = sortBuffer_[i].surgery;
}

int GreedyInsertionDecoder::searchEquipment(int type, int start, int length, int& unit) {
    int best = INT_MAX;
    for (int u = unitBegin_[static_cast<std::size_t>(type)]; u < unitBegin_[static_cast<std::size_t>(type) + 1]; ++u) {
        AvailabilityList& list = units_[static_cast<std::size_t>(u)];
        const int candidate = list.startIn(list.findSlot(start, length), start);
        if (candidate < best) {
            best = candidate;
            unit = u;
        }
    }
    return best;
}

int GreedyInsertionDecoder::insert(int surgeryIndex, Schedule* out) {
    const Surgery& surgery = instance_.surgeries[static_cast<std::size_t>(surgeryIndex)];
    const int numTasks = surgery.numEvents;
    const Event* events = &instance_.events[static_cast<std::size_t>(surgery.firstEvent)];
    const bool holdsRoom = surgery.heldRoomType >= 0;

    int minStart = options_.useAvailability ? surgery.releaseTime : 0;  // sigma^min of the paper
    int heldRoom = -1;
    for (bool feasible = false; !feasible;) {
        feasible = true;
        for (int i = 0; i < numTasks; ++i) {
            const Event& event = events[i];
            const auto t = static_cast<std::size_t>(i);
            const int length = event.useTime();
            int start = minStart;

            if (holdsRoom && i == 0) {
                // The held room (bed or ward) must be free from the arrival of the patient until
                // the end of the stay, whose length is not known yet; only the tail slot of a room
                // (free forever) qualifies. The room whose tail starts first is chosen.
                int best = INT_MAX;
                for (const int r : surgery.heldRoomCandidates) {
                    const int candidate = std::max(start, rooms_[static_cast<std::size_t>(r)].tailStart());
                    if (candidate < best) {
                        best = candidate;
                        heldRoom = r;
                    }
                }
                start = best;
            }

            if (holdsRoom && event.roomType == surgery.heldRoomType) {
                room_[t] = heldRoom;  // the patient goes back to its own bed/ward: no search
                roomSlot_[t] = -1;
            } else {
                // Search room, surgeon and equipment until all of them are free at `start`.
                // Each search can only delay the start, so the loop ends after a few rounds.
                const bool sharedResources = event.needsSurgeon || !event.equipment.empty();
                int previous = 0;
                do {
                    previous = start;
                    if (event.needsSurgeon) {
                        AvailabilityList& surgeon = surgeons_[static_cast<std::size_t>(surgery.surgeon)];
                        start = surgeon.startIn(surgeon.findSlot(start, length), start);
                    }
                    if (options_.scheduleEquipment) {
                        for (std::size_t q = 0; q < event.equipment.size(); ++q) {
                            int& unit = unitChoice_[static_cast<std::size_t>(i * maxEquipmentPerTask_) + q];
                            start = searchEquipment(event.equipment[q], start, length, unit);
                        }
                    }
                    int best = INT_MAX;
                    for (const int r : event.eligibleRooms) {
                        AvailabilityList& room = rooms_[static_cast<std::size_t>(r)];
                        const int slot = room.findSlot(start, length);
                        const int candidate = room.startIn(slot, start);
                        if (candidate < best) {
                            best = candidate;
                            room_[t] = r;
                            roomSlot_[t] = slot;
                        }
                    }
                    start = best;
                } while (sharedResources && start != previous);
            }

            start_[t] = start;
            end_[t] = start + event.duration;
            blocking_[t] = 0;
            if (i > 0) {
                // The patient waits in the previous room from minStart (end + transfer) to start.
                const int waited = start - minStart;
                blocking_[t - 1] = waited;
                const Event& before = events[i - 1];
                bool violated = waited > before.blockingLimit;
                if (!violated && options_.blockingOccupiesRoom && waited > 0 && roomSlot_[t - 1] >= 0) {
                    // The previous room stays occupied while the patient waits, then is cleaned.
                    const AvailabilityList& previousRoom = rooms_[static_cast<std::size_t>(room_[t - 1])];
                    const long long needed = static_cast<long long>(end_[t - 1]) + waited + before.postTime;
                    violated = previousRoom.slotEnd(roomSlot_[t - 1]) < needed;
                }
                if (violated) {
                    // Delay the first task by the waiting time and insert the surgery again.
                    minStart = start_[0] + waited;
                    feasible = false;
                    break;
                }
            }
            minStart = end_[t] + event.transferTime;
        }
    }

    // Book every resource (addSurgery of the original code).
    int heldUntil = 0;
    for (int i = 0; i < numTasks; ++i) {
        const Event& event = events[i];
        const auto t = static_cast<std::size_t>(i);
        const int start = start_[t];
        const int length = event.useTime();
        if (out != nullptr) {
            ScheduledTask& task = out->tasks[static_cast<std::size_t>(surgery.firstEvent + i)];
            task.room = room_[t];
            task.start = start;
            task.end = end_[t];
            task.blocking = blocking_[t];
            task.equipmentUnits.clear();
            if (options_.scheduleEquipment) {
                for (std::size_t q = 0; q < event.equipment.size(); ++q) {
                    task.equipmentUnits.push_back(unitChoice_[static_cast<std::size_t>(i * maxEquipmentPerTask_) + q]);
                }
            }
        }
        if (holdsRoom && event.roomType == surgery.heldRoomType) {
            heldUntil = std::max(heldUntil, end_[t] + event.postTime);
            continue;
        }
        const int roomLength = length + (options_.blockingOccupiesRoom ? blocking_[t] : 0);
        AvailabilityList& room = rooms_[static_cast<std::size_t>(room_[t])];
        room.reserve(room.findSlot(start, roomLength), start, roomLength, minSlotLength_);
        if (event.needsSurgeon) {
            AvailabilityList& surgeon = surgeons_[static_cast<std::size_t>(surgery.surgeon)];
            surgeon.reserve(surgeon.findSlot(start, length), start, length, minSlotLength_);
        }
        if (options_.scheduleEquipment) {
            for (std::size_t q = 0; q < event.equipment.size(); ++q) {
                AvailabilityList& unit =
                    units_[static_cast<std::size_t>(unitChoice_[static_cast<std::size_t>(i * maxEquipmentPerTask_) + q])];
                unit.reserve(unit.findSlot(start, length), start, length, minSlotLength_);
            }
        }
    }
    if (holdsRoom) {
        AvailabilityList& room = rooms_[static_cast<std::size_t>(heldRoom)];
        room.reserve(room.tailIndex(), start_[0], heldUntil - start_[0], minSlotLength_);
        if (out != nullptr) out->heldRoom[static_cast<std::size_t>(surgeryIndex)] = heldRoom;
    }
    return end_[static_cast<std::size_t>(numTasks) - 1];
}

}  // namespace orsp
