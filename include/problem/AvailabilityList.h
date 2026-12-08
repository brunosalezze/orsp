#pragma once
/**
 * @file AvailabilityList.h
 * @brief Availability slots (AS) of one subject: a room, a surgeon or an equipment unit.
 *
 * Section 3 of the paper models the time line of every subject as a list of available and
 * unavailable intervals ("availability slots"). The list is stored as sorted time points
 *
 *     [a0, b0, a1, b1, ..., a(k-1), b(k-1), ak]          (odd number of points)
 *
 * meaning that the subject is free in every bounded slot [ai, bi) and, after the last point,
 * in the unbounded "tail" slot [ak, +infinity). Times are integer minutes from the start of
 * the planning horizon. Reserving an interval removes it from the free time, splitting a slot
 * in two when needed; free slots shorter than any task are dropped because they can never be
 * used ("shrinking", as in the original code).
 *
 * Business hours, the opening hours of rooms such as operating rooms, are ordinary slots: one per
 * opening window, made by the readers (BusinessHours.h).
 *
 * A list given with an even number of points has no tail: the subject is never free after its
 * last point (for example, after the last week of business hours). It is stored with a tail
 * that starts at kClosedTail, so a task that fits in no slot still gets a start time; the
 * makespan then exceeds kClosedTail minutes, which marks the schedule as unusable, and the
 * schedule validator reports it.
 *
 * Long lists (a year of business hours has 520 points) are loaded on demand: after
 * loadOnDemand(), the working vector holds only the first slots, followed by a placeholder
 * point, and findSlot() appends more slots from the full list when it reaches the placeholder.
 * The decoder resets its lists before every decode and most tasks land in the first weeks, so
 * this avoids copying and shifting slots that are never used. The first fitting slot, and so
 * every result, is the same as with the whole list.
 *
 * The code is a port of the `Schedule` struct of the case-study program (getIDTimeAvailable,
 * addEventList, shrinkList) with these changes, none of which alters a result:
 *  - the shrink threshold is no longer the compile-time constant 60 but the shortest task of
 *    the instance, computed at run time (exact for every instance);
 *  - slots are searched with a binary search on long lists, and long lists are loaded on demand;
 *  - lists may end closed (see above).
 */

#include <cassert>
#include <climits>
#include <memory>
#include <span>
#include <vector>

namespace orsp {

class AvailabilityList {
public:
    /// Sentinel returned by slotEnd() for the unbounded tail slot.
    static constexpr int kInfinity = INT_MAX;

    /// Start of the tail stored for a closed list (even number of points): about 1,900 years,
    /// far beyond any real schedule but small enough that times never overflow an int.
    static constexpr int kClosedTail = 1'000'000'000;

    /// @return true if the points (as read from a file) describe a closed list: an even count.
    static bool isClosed(std::span<const int> points) { return points.size() % 2 == 0; }

    /// Creates the list of a subject that is always available: {0}.
    AvailabilityList() : points_{0} {}

    /**
     * @brief Creates a list from explicit time points.
     * @param points Sorted points: [a0, b0, ..., ak] (odd count: free from ak onwards) or
     *               [a0, b0, ..., ak, bk] (even count: never free after bk). An empty list
     *               means always free. Points must be below kClosedTail.
     */
    explicit AvailabilityList(std::vector<int> points);

    /**
     * @brief Copies the slots of another list without reallocating when possible.
     *
     * Used by the decoder to reset its working lists to the initial state before every decode
     * (vector assignment reuses the existing capacity).
     */
    void assign(const AvailabilityList& other) {
        points_ = other.points_;
        if (pending_ != other.pending_) pending_ = other.pending_;  // avoids reference counting when equal
        next_ = other.next_;
    }

    /**
     * @brief Keeps only the first slots of a long list in the working vector; the others are
     *        loaded by findSlot() when needed.
     *
     * Lists of at most kOnDemandPoints points are left as they are. Call it after
     * dropShortSlots(), on the initial lists that are copied with assign().
     */
    void loadOnDemand();

    /**
     * @brief Finds the first slot that can host a task of @p length minutes starting no earlier
     *        than @p earliest (operator "Search" of the paper; getIDTimeAvailable in the
     *        original code).
     *
     * A slot [a, b) fits when b - max(earliest, a) >= length. Slots are examined in time order
     * and the index of the first fitting one is returned.
     * @param earliest Earliest start time of the task.
     * @param length   Time the task occupies the subject (minutes, > 0).
     * @return Index of the slot's first point; equals tailIndex() when only the tail fits.
     */
    int findSlot(int earliest, int length);

    /// @return Start time a(i) of the slot whose first point has index @p index.
    [[nodiscard]] int slotStart(int index) const { return points_[static_cast<std::size_t>(index)]; }

    /// @return End time b(i) of the slot at @p index, or kInfinity for the tail slot.
    [[nodiscard]] int slotEnd(int index) const {
        return index + 1 < static_cast<int>(points_.size()) ? points_[static_cast<std::size_t>(index) + 1]
                                                             : kInfinity;
    }

    /// @return Earliest start of a task in slot @p index for a task that may not start before @p earliest.
    [[nodiscard]] int startIn(int index, int earliest) const {
        const int a = slotStart(index);
        return earliest > a ? earliest : a;
    }

    /// @return Index of the tail slot (the last point).
    [[nodiscard]] int tailIndex() const { return static_cast<int>(points_.size()) - 1; }

    /// @return Time from which the subject is free forever (start of the tail slot; at least
    ///         kClosedTail for a closed list). Only for lists that are not loaded on demand,
    ///         such as held rooms (one point).
    [[nodiscard]] int tailStart() const {
        assert(pending_ == nullptr);
        return points_.back();
    }

    /**
     * @brief Reserves [start, start + length) inside the slot at @p index (addEventList).
     *
     * If the reservation begins exactly at the slot start, the slot start moves forward;
     * otherwise the slot is split into [a, start) and [start + length, b). Afterwards, the
     * slots touching the reservation are removed when shorter than @p minSlotLength
     * (shrinkList). Precondition: the slot fits the reservation.
     * @param index         Slot index returned by findSlot().
     * @param start         Start of the reservation (>= slot start).
     * @param length        Length of the reservation (>= 0).
     * @param minSlotLength Free slots shorter than this are discarded.
     */
    void reserve(int index, int start, int length, int minSlotLength);

    /**
     * @brief Removes every bounded slot shorter than @p minSlotLength.
     *
     * Applied once to the initial lists, before loadOnDemand(): such slots can never host a task.
     */
    void dropShortSlots(int minSlotLength);

    /// @return The time points loaded so far (for tests).
    [[nodiscard]] std::span<const int> points() const { return points_; }

    /// Lists with more points than this are loaded on demand by loadOnDemand().
    static constexpr std::size_t kOnDemandPoints = 64;
    /// Number of slots loaded at first, and at each later step.
    static constexpr std::size_t kSlotsPerLoad = 4;

private:
    /// Replaces the placeholder point by the next kSlotsPerLoad slots of the full list.
    void loadMore();

    /// Removes the bounded slot whose first point is at @p index when it is shorter than @p minSlotLength.
    /// @return true if the slot was removed.
    bool dropIfShort(int index, int minSlotLength);

    std::vector<int> points_;
    /// The full list when it is loaded on demand (shared by all copies), otherwise null. The
    /// last point of points_ is then a placeholder: the start of the first slot not loaded.
    std::shared_ptr<const std::vector<int>> pending_;
    std::size_t next_ = 0;  ///< index in *pending_ of the first point not loaded
};

}  // namespace orsp
