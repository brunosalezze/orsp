#pragma once
/**
 * @file GreedyInsertionDecoder.h
 * @brief Decoder of the IORSP: random keys -> surgery order -> greedy insertion schedule.
 *
 * Implements Algorithms "Decoder" and "Greed Insertion" of the paper (Section 4.2):
 *  1. surgeries are sorted by their random keys (optionally by priority first);
 *  2. each surgery, in that order, is inserted at the earliest time at which all its tasks can
 *     be performed: for every task the decoder searches the compatible rooms, the surgeon and
 *     the equipment for the earliest common free time (availability slots); if the patient
 *     would wait in a room longer than the task's blocking limit, the whole surgery is
 *     delayed and inserted again;
 *  3. the makespan (end of the last task of all surgeries) is the cost, in days.
 *
 * The greedy insertion always succeeds because every subject eventually becomes free forever
 * (the tail slot of its availability list).
 */

#include "problem/AvailabilityList.h"
#include "problem/Instance.h"
#include "rko/Decoder.h"

#include <span>
#include <vector>

namespace orsp {

/**
 * @brief Run-time switches of the decoder (compile-time #defines in the original code).
 */
struct DecoderOptions {
    /// Use the availability slots of rooms, surgeons and patients ("With AS" in the paper).
    /// When false, every subject is always available ("No AS").
    bool useAvailability = true;

    /// Schedule surgeries with larger priority values first, keeping the random-key order
    /// among equal priorities (WITH_PRIORITIES in the original; off in the paper's tests).
    bool usePriorities = false;

    /// Reserve one unit of every equipment type a task requires (model of the paper).
    /// The original program read the equipment data but never scheduled it.
    bool scheduleEquipment = true;

    /// Keep a room reserved while its patient waits there for the next room (blocking).
    /// The original program released the room at the end of the task, so a blocked patient
    /// could share the room with the next patient.
    bool blockingOccupiesRoom = true;

    /// @return The behaviour of the program that produced the case-study results of the
    ///         paper (no equipment scheduling, rooms released during blocking).
    static DecoderOptions legacy() {
        DecoderOptions options;
        options.scheduleEquipment = false;
        options.blockingOccupiesRoom = false;
        return options;
    }
};

/// Placement of one task in a decoded schedule.
struct ScheduledTask {
    int room = -1;                    ///< room index (Instance::rooms)
    int start = 0;                    ///< minutes from the start of the horizon
    int end = 0;                      ///< start + duration
    int blocking = 0;                 ///< time the patient waits in the room after the task
    std::vector<int> equipmentUnits;  ///< unit used for each required equipment type
};

/// A complete decoded solution.
struct Schedule {
    std::vector<int> sequence;         ///< surgeries in the order they were inserted
    std::vector<ScheduledTask> tasks;  ///< indexed like Instance::events
    std::vector<int> heldRoom;         ///< room held by each surgery during its stay, -1 if none
    int makespan = 0;                  ///< minutes
};

class GreedyInsertionDecoder final : public rko::Decoder {
public:
    /**
     * @brief Prepares the decoder for one instance.
     *
     * Builds the initial availability lists of every room, surgeon and equipment unit once;
     * each decode only copies them (no memory allocation after the first decode).
     * @param instance Instance to decode; must outlive the decoder.
     * @param options  Model switches.
     */
    explicit GreedyInsertionDecoder(const Instance& instance, DecoderOptions options = {});

    /// @return Number of surgeries (one random key each).
    [[nodiscard]] int numKeys() const override { return instance_.numSurgeries(); }

    /// @return Makespan of the schedule encoded by @p keys, in days (paper's objective).
    [[nodiscard]] double decode(std::span<const double> keys) override;

    /// @return Makespan of the schedule encoded by @p keys, in minutes.
    [[nodiscard]] int makespan(std::span<const double> keys);

    /// @return The full schedule encoded by @p keys (for output and validation).
    [[nodiscard]] Schedule schedule(std::span<const double> keys);

    /// @return The instance this decoder schedules.
    [[nodiscard]] const Instance& instance() const { return instance_; }

    /// @return The model switches this decoder was created with.
    [[nodiscard]] const DecoderOptions& options() const { return options_; }

private:
    /// Decodes @p keys; fills @p out when it is not null. @return The makespan in minutes.
    int run(std::span<const double> keys, Schedule* out);

    /// Restores the availability lists to their initial state.
    void reset();

    /// Fills sequence_ with the surgeries sorted by (priority, key, index).
    void sortSurgeries(std::span<const double> keys);

    /**
     * @brief Greedy insertion of one surgery (Algorithm "Greed Insertion").
     * @param surgery Index of the surgery.
     * @param out     Schedule to record the placement in, or null.
     * @return End time of the surgery's last task.
     */
    int insert(int surgery, Schedule* out);

    /// Earliest start >= @p start at which unit lists of equipment type @p type can host
    /// @p length minutes; stores the chosen unit in @p unit.
    int searchEquipment(int type, int start, int length, int& unit);

    const Instance& instance_;
    DecoderOptions options_;
    int minSlotLength_ = 0;  ///< shorter free slots are discarded (shortest task of the instance)

    std::vector<AvailabilityList> initialRooms_, initialSurgeons_, initialUnits_;
    std::vector<AvailabilityList> rooms_, surgeons_, units_;  ///< working copies
    std::vector<int> unitBegin_;  ///< units of equipment type f are [unitBegin_[f], unitBegin_[f+1])

    struct SortEntry {
        int priority;
        double key;
        int surgery;
    };
    std::vector<SortEntry> sortBuffer_;
    std::vector<int> sequence_;

    // Work space of insert(), sized for the surgery with most tasks.
    int maxEquipmentPerTask_ = 0;
    std::vector<int> start_, end_, blocking_, room_, roomSlot_, unitChoice_;
};

}  // namespace orsp
