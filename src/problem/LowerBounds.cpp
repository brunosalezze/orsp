#include "problem/LowerBounds.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <numeric>
#include <ostream>

namespace orsp {

namespace {

using Minutes = std::int64_t;
constexpr Minutes kForever = std::numeric_limits<Minutes>::max();
constexpr Minutes kClosed = AvailabilityList::kClosedTail;

/// @return ceil(a / b) for b > 0 and any sign of a.
Minutes ceilDiv(Minutes a, Minutes b) { return a >= 0 ? (a + b - 1) / b : -((-a) / b); }

/// A bound as an int: at least 0 and at most kClosedTail (which still bounds every makespan a
/// schedule needing a room after its last slot gets).
int clampBound(Minutes value) { return static_cast<int>(std::clamp<Minutes>(value, 0, kClosed)); }

/// Times of the tasks that every bound uses (see LowerBounds.h for the notation).
struct TaskTimes {
    std::vector<Minutes> head;  ///< earliest start of each task (Instance::events order)
    std::vector<Minutes> tail;  ///< minimum time from the end of the task to the end of its surgery
    std::vector<Minutes> chainEnd;  ///< per surgery: earliest end when scheduled alone
};

/// Earliest start >= @p earliest of an interval of @p length inside @p list (kClosedTail and
/// beyond when it fits in no slot).
Minutes earliestFit(AvailabilityList& list, Minutes earliest, Minutes length) {
    if (earliest >= kClosed) return earliest;
    const int slot = list.findSlot(static_cast<int>(earliest), static_cast<int>(length));
    return list.startIn(slot, static_cast<int>(earliest));
}

/// Minimum time a patient holds its room (from the start of its first task to the end of the
/// last task in the held room) plus the cleaning of the held room; also the index of that task.
std::pair<Minutes, int> heldStay(const Instance& instance, const Surgery& surgery) {
    int last = -1;
    for (int i = 0; i < surgery.numEvents; ++i) {
        if (instance.events[static_cast<std::size_t>(surgery.firstEvent + i)].roomType == surgery.heldRoomType) last = i;
    }
    Minutes stay = 0;
    for (int i = 0; i <= last; ++i) {
        const Event& event = instance.events[static_cast<std::size_t>(surgery.firstEvent + i)];
        stay += event.duration + (i < last ? event.transferTime : event.postTime);
    }
    return {stay, last};
}

/// Heads (through the availability slots of each task's own rooms and surgeon, ignoring all
/// other patients and the blocking limits) and tails of every task.
TaskTimes taskTimes(const Instance& instance, const DecoderOptions& options) {
    TaskTimes times;
    times.head.assign(instance.events.size(), 0);
    times.tail.assign(instance.events.size(), 0);
    std::vector<AvailabilityList> rooms;
    std::vector<AvailabilityList> surgeons;
    if (options.useAvailability) {
        for (const Room& room : instance.rooms) rooms.emplace_back(room.availability);
        for (const Surgeon& surgeon : instance.surgeons) surgeons.emplace_back(surgeon.availability);
    }
    for (const Surgery& surgery : instance.surgeries) {
        const auto first = static_cast<std::size_t>(surgery.firstEvent);
        Minutes start = options.useAvailability ? surgery.releaseTime : 0;
        if (options.useAvailability && surgery.heldRoomType >= 0) {
            // The held room must be free for the whole stay from the first task on.
            const Minutes stay = heldStay(instance, surgery).first;
            Minutes best = kForever;
            for (const int r : surgery.heldRoomCandidates) {
                best = std::min(best, earliestFit(rooms[static_cast<std::size_t>(r)], start, stay));
            }
            if (best != kForever) start = best;
        }
        for (int i = 0; i < surgery.numEvents; ++i) {
            const Event& event = instance.events[first + static_cast<std::size_t>(i)];
            if (options.useAvailability && event.roomType != surgery.heldRoomType) {
                // The earliest time at which the surgeon and some eligible room are both free
                // for the task: each search can only delay the start.
                const Minutes length = event.useTime();
                for (Minutes previous = -1; previous != start && start < kClosed;) {
                    previous = start;
                    if (event.needsSurgeon) {
                        start = earliestFit(surgeons[static_cast<std::size_t>(surgery.surgeon)], start, length);
                    }
                    Minutes best = kForever;
                    for (const int r : event.eligibleRooms) {
                        best = std::min(best, earliestFit(rooms[static_cast<std::size_t>(r)], start, length));
                    }
                    start = best;
                }
            }
            times.head[first + static_cast<std::size_t>(i)] = start;
            start += event.duration + (i + 1 < surgery.numEvents ? event.transferTime : 0);
        }
        times.chainEnd.push_back(start);
        Minutes after = 0;
        for (int i = surgery.numEvents - 1; i >= 0; --i) {
            const Event& event = instance.events[first + static_cast<std::size_t>(i)];
            times.tail[first + static_cast<std::size_t>(i)] = after;
            after += event.duration + (i > 0 ? instance.events[first + static_cast<std::size_t>(i) - 1].transferTime : 0);
        }
    }
    return times;
}

/// The tasks that compete for one kind of resource: their earliest starts, busy times and
/// tails minus cleaning (tau), as in LowerBounds.h.
struct Workload {
    std::vector<Minutes> head;
    std::vector<Minutes> work;
    std::vector<Minutes> tau;
    void add(Minutes h, Minutes w, Minutes t) {
        head.push_back(h);
        work.push_back(w);
        tau.push_back(t);
    }
    [[nodiscard]] bool empty() const { return work.empty(); }
    [[nodiscard]] Minutes total() const { return std::accumulate(work.begin(), work.end(), Minutes{0}); }
    [[nodiscard]] Minutes minTau() const { return *std::ranges::min_element(tau); }
};

/// @return min over u in 1..min(m, n) of ceil((u smallest heads + total work + u smallest taus) / u):
///         m machines, each between the head of its first task and the tail of its last one.
Minutes machinesBound(const Workload& load, int machines) {
    std::vector<Minutes> heads = load.head;
    std::vector<Minutes> taus = load.tau;
    std::ranges::sort(heads);
    std::ranges::sort(taus);
    const Minutes total = load.total();
    Minutes best = kForever;
    Minutes sumHeads = 0;
    Minutes sumTaus = 0;
    const std::size_t used = std::min(static_cast<std::size_t>(machines), heads.size());
    for (std::size_t u = 1; u <= used; ++u) {
        sumHeads += heads[u - 1];
        sumTaus += taus[u - 1];
        best = std::min(best, ceilDiv(sumHeads + total + sumTaus, static_cast<Minutes>(u)));
    }
    return best;
}

/// Free time of some resources from time `from` on, in pieces that can hold at least one task.
struct FreeTime {
    std::vector<std::pair<Minutes, Minutes>> pieces;  ///< finite [start, end)
    std::vector<Minutes> tails;                       ///< starts of the slots that never end
    Minutes firstTail = kForever;                     ///< the earliest of them

    FreeTime(const std::vector<const std::vector<int>*>& lists, Minutes from, Minutes shortest) {
        for (const std::vector<int>* points : lists) {
            const std::size_t bounded = points->size() - points->size() % 2;
            for (std::size_t i = 0; i < bounded; i += 2) {
                const Minutes start = std::max<Minutes>((*points)[i], from);
                const Minutes end = (*points)[i + 1];
                if (end - start >= shortest) pieces.emplace_back(start, end);
            }
            if (points->size() % 2 == 1) tails.push_back(std::max<Minutes>(points->back(), from));
        }
        std::ranges::sort(pieces);
        if (!tails.empty()) firstTail = *std::ranges::min_element(tails);
    }

    /// @return Free time in pieces before `until`, counting a cut piece only if a task fits in it.
    [[nodiscard]] Minutes capacity(Minutes until, Minutes shortest) const {
        Minutes sum = 0;
        for (const Minutes tail : tails) sum += tail < until ? until - tail : 0;
        for (const auto& [start, end] : pieces) {
            if (start >= until) break;
            const Minutes length = std::min(end, until) - start;
            if (length >= shortest) sum += length;
        }
        return sum;
    }
};

/// Bounds of a workload on resources with availability slots: the time by which the free time
/// can hold all the work, and the start of the last free window the work needs.
/// @return {capacity bound, window bound}, each kClosed when the slots cannot hold the work.
std::pair<Minutes, Minutes> availabilityBounds(const Workload& load, const std::vector<const std::vector<int>*>& lists) {
    const Minutes from = *std::ranges::min_element(load.head);
    const Minutes shortest = *std::ranges::min_element(load.work);
    const Minutes total = load.total();
    const Minutes tau = load.minTau();
    const FreeTime free(lists, from, shortest);

    // Capacity: the smallest time C by which the free time can hold all the work.
    Minutes capacityBound = kClosed;
    Minutes high = free.firstTail != kForever ? free.firstTail + total : from;
    for (const auto& piece : free.pieces) high = std::max(high, piece.second);
    if (free.capacity(high, shortest) >= total) {
        Minutes low = from;
        while (low < high) {
            const Minutes middle = low + (high - low) / 2;
            if (free.capacity(middle, shortest) >= total) {
                high = middle;
            } else {
                low = middle + 1;
            }
        }
        capacityBound = low + tau;
    }

    // Windows: tasks never span two pieces, so the work needs at least N pieces (bin packing
    // with the longest piece as bin size), unless some of it goes in a slot that never ends.
    Minutes windowBound = kClosed;
    Minutes lastStart = free.firstTail;
    if (!free.pieces.empty()) {
        Minutes longest = 0;
        for (const auto& [start, end] : free.pieces) longest = std::max(longest, end - start);
        std::vector<int> items;
        for (const Minutes w : load.work) items.push_back(static_cast<int>(w));
        const auto needed = static_cast<std::size_t>(binPackingBound(items, static_cast<int>(std::min<Minutes>(longest, kClosed))));
        if (needed >= 1 && needed <= free.pieces.size()) lastStart = std::min(lastStart, free.pieces[needed - 1].first);
    }
    if (lastStart != kForever) windowBound = lastStart + shortest + tau;
    return {capacityBound, windowBound};
}

/// @return The bound of a workload on `machines` identical resources (with their availability
///         lists when `lists` is not empty), and how it was obtained.
std::pair<Minutes, std::string> resourceBound(const Workload& load, int machines,
                                              const std::vector<const std::vector<int>*>& lists) {
    Minutes best = machinesBound(load, machines);
    std::string how = "one task after another";
    if (!lists.empty()) {
        const auto [capacity, windows] = availabilityBounds(load, lists);
        if (capacity > best) {
            best = capacity;
            how = "free time in the availability slots";
        }
        if (windows > best) {
            best = windows;
            how = "free windows of the availability slots";
        }
    }
    return {best, how};
}

/// A set of times as sorted, disjoint closed intervals [first, second]; second is kForever
/// when the interval never ends.
using Times = std::vector<std::pair<Minutes, Minutes>>;

/// @return @p set sorted, with overlapping and adjacent intervals merged.
Times normalized(Times set) {
    std::ranges::sort(set);
    Times merged;
    for (const auto& interval : set) {
        if (!merged.empty() && (merged.back().second == kForever || interval.first <= merged.back().second + 1)) {
            merged.back().second = std::max(merged.back().second, interval.second);
        } else {
            merged.push_back(interval);
        }
    }
    return merged;
}

/// @return The intersection of two normalized sets.
Times intersected(const Times& a, const Times& b) {
    Times out;
    for (std::size_t i = 0, j = 0; i < a.size() && j < b.size();) {
        const Minutes low = std::max(a[i].first, b[j].first);
        const Minutes high = std::min(a[i].second, b[j].second);
        if (low <= high) out.emplace_back(low, high);
        (a[i].second < b[j].second) ? ++i : ++j;
    }
    return out;
}

/// @return The starts s for which [s, s + length) lies inside one slot of @p points.
Times fittingStarts(const std::vector<int>& points, Minutes length) {
    Times out;
    const std::size_t bounded = points.size() - points.size() % 2;
    for (std::size_t i = 0; i < bounded; i += 2) {
        if (points[i + 1] - points[i] >= length) out.emplace_back(points[i], points[i + 1] - length);
    }
    if (points.size() % 2 == 1) out.emplace_back(points.back(), kForever);
    return out;
}

/// @return The starts of the first task of @p surgery from which the whole chain of tasks fits
///         the availability slots of its rooms and surgeon and the blocking limits, with the held
///         room free for the whole stay (other patients ignored).
Times firstTaskStarts(const Instance& instance, const Surgery& surgery, Minutes stay) {
    Times next{{0, kForever}};  // starts of task i + 1 that complete the chain
    for (int i = surgery.numEvents - 1; i >= 0; --i) {
        const Event& event = instance.events[static_cast<std::size_t>(surgery.firstEvent + i)];
        Times own{{0, kForever}};
        if (event.roomType != surgery.heldRoomType) {
            Times rooms;
            for (const int r : event.eligibleRooms) {
                std::ranges::copy(fittingStarts(instance.rooms[static_cast<std::size_t>(r)].availability, event.useTime()),
                                  std::back_inserter(rooms));
            }
            own = normalized(std::move(rooms));
            if (event.needsSurgeon) {
                const Surgeon& surgeon = instance.surgeons[static_cast<std::size_t>(surgery.surgeon)];
                own = intersected(own, normalized(fittingStarts(surgeon.availability, event.useTime())));
            }
        }
        if (i + 1 < surgery.numEvents) {
            // Task i + 1 starts d + transfer + blocking after task i, blocking in [0, limit].
            const Minutes gap = event.duration + event.transferTime;
            Times reach;
            for (const auto& [low, high] : next) {
                reach.emplace_back(low - gap - event.blockingLimit, high == kForever ? kForever : high - gap);
            }
            own = intersected(own, normalized(std::move(reach)));
        }
        next = std::move(own);
    }
    Times held;
    for (const int r : surgery.heldRoomCandidates) {
        std::ranges::copy(fittingStarts(instance.rooms[static_cast<std::size_t>(r)].availability, stay), std::back_inserter(held));
    }
    return intersected(intersected(next, normalized(std::move(held))), Times{{surgery.releaseTime, kForever}});
}

/// One stay in a held room for the start-windows bound.
struct WindowedStay {
    Times starts;   ///< feasible starts of the stay (of the surgery's first task)
    Minutes stay;   ///< minimum time the room is booked, cleaning included
    Minutes until;  ///< minimum time from the start of the stay to the end of the surgery
};

/**
 * Held rooms when stays can only start at some times (business hours of the admission rooms and
 * operating rooms): after a stay, its room stays empty until the next stay can start.
 *
 * On a room, consecutive stays k and k' start at s and s' >= s + stay_k with s' a feasible start
 * of some stay (G, the union of all start sets), so s' - s >= eff_k = min over the feasible s of
 * (next point of G from s + stay_k) - s. The room's last stay only needs `until`. A schedule of
 * makespan C uses only starts s <= C - until; on u rooms its makespan is at least
 * (sum of the u smallest first starts + sum of eff over the stays that are not last + sum of
 * `until` over the u last stays) / u, minimized over the choice of the last stays (a stay whose
 * starts all leave no time for a successor before C must be one of them) and over u. The bound
 * B(C) only decreases as C grows, so the smallest C with B(C) <= C is a lower bound.
 * @return The bound, or kClosed when no makespan below kClosed passes.
 */
Minutes startWindowsBound(const std::vector<WindowedStay>& stays, int machines) {
    const std::size_t n = stays.size();
    const auto evaluate = [&](Minutes limit) -> Minutes {  // B(limit), kForever when infeasible
        std::vector<Times> starts(n);
        Times all;
        for (std::size_t k = 0; k < n; ++k) {
            starts[k] = intersected(stays[k].starts, Times{{0, limit - stays[k].until}});
            if (starts[k].empty()) return kForever;
            all.insert(all.end(), starts[k].begin(), starts[k].end());
        }
        const Times next = normalized(std::move(all));
        std::vector<Minutes> eff(n, kForever);
        std::vector<Minutes> heads(n);
        std::vector<Minutes> saving(n);  // what counting a stay as last saves, largest first
        for (std::size_t k = 0; k < n; ++k) {
            for (const auto& [low, high] : starts[k]) {
                const Minutes from = low + stays[k].stay;
                const auto g = std::ranges::lower_bound(next, from, {}, &std::pair<Minutes, Minutes>::second);
                if (g == next.end()) continue;
                if (high == kForever || g->first <= high + stays[k].stay) {
                    eff[k] = stays[k].stay;
                    break;
                }
                eff[k] = std::min(eff[k], g->first - high);
            }
            heads[k] = starts[k].front().first;
            saving[k] = eff[k] == kForever ? kForever : std::max<Minutes>(eff[k] - stays[k].until, 0);
        }
        std::ranges::sort(heads);
        std::ranges::sort(saving, std::greater{});
        const auto forced = static_cast<std::size_t>(std::ranges::count(eff, kForever));
        const std::size_t most = std::min(n, static_cast<std::size_t>(machines));
        if (forced > most) return kForever;
        Minutes work = 0;  // sum of eff with the u last stays counted as `until`
        for (std::size_t k = 0; k < n; ++k) work += eff[k] == kForever ? stays[k].until : eff[k];
        Minutes sumHeads = 0;
        Minutes best = kForever;
        for (std::size_t u = 1; u <= most; ++u) {
            sumHeads += heads[u - 1];
            if (saving[u - 1] != kForever) work -= saving[u - 1];
            if (u >= forced) best = std::min(best, ceilDiv(sumHeads + work, static_cast<Minutes>(u)));
        }
        return best;
    };
    Minutes low = 0;
    Minutes high = kClosed;
    if (evaluate(high) > high) return kClosed;
    while (low < high) {
        const Minutes middle = low + (high - low) / 2;
        if (evaluate(middle) <= middle) {
            high = middle;
        } else {
            low = middle + 1;
        }
    }
    return low;
}

}  // namespace

int binPackingBound(const std::vector<int>& items, int capacity) {
    if (items.empty()) return 0;
    if (capacity <= 0 || std::ranges::any_of(items, [capacity](int item) { return item > capacity; })) {
        return static_cast<int>(items.size()) + 1;
    }
    std::vector<int> alphas{0};
    for (const int item : items) {
        if (2 * static_cast<Minutes>(item) <= capacity) alphas.push_back(item);
    }
    std::ranges::sort(alphas);
    alphas.erase(std::ranges::unique(alphas).begin(), alphas.end());
    Minutes best = 0;
    for (const int alpha : alphas) {
        Minutes large = 0;   // items > capacity - alpha: each needs a bin of its own
        Minutes medium = 0;  // capacity - alpha >= item > capacity / 2: one per bin, with free space
        Minutes mediumSum = 0;
        Minutes smallSum = 0;  // capacity / 2 >= item >= alpha
        for (const int item : items) {
            if (item > capacity - alpha) {
                ++large;
            } else if (2 * static_cast<Minutes>(item) > capacity) {
                ++medium;
                mediumSum += item;
            } else if (item >= alpha) {
                smallSum += item;
            }
        }
        const Minutes spare = medium * capacity - mediumSum;
        best = std::max(best, large + medium + std::max<Minutes>(0, ceilDiv(smallSum - spare, capacity)));
    }
    return static_cast<int>(best);
}

int parallelMachineBound(std::vector<int> jobs, int machines) {
    if (jobs.empty() || machines < 1) return 0;
    std::ranges::sort(jobs, std::greater<>());
    const auto m = static_cast<std::size_t>(machines);
    const Minutes total = std::accumulate(jobs.begin(), jobs.end(), Minutes{0});
    Minutes low = std::max<Minutes>(ceilDiv(total, machines), jobs.front());
    // Among the k*m + 1 longest jobs, some machine gets k + 1: at least the k + 1 shortest of them.
    for (std::size_t k = 1; k * m < jobs.size(); ++k) {
        Minutes sum = 0;
        for (std::size_t j = k * m - k; j <= k * m; ++j) sum += jobs[j];
        low = std::max(low, sum);
    }
    // Smallest C that bin packing does not prove infeasible. Every C with binPackingBound > m
    // is a proof that the makespan exceeds C, so the search is valid even where the bound is
    // not monotone in C.
    Minutes high = total;
    while (low < high) {
        const Minutes middle = low + (high - low) / 2;
        if (binPackingBound(jobs, static_cast<int>(middle)) > machines) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return static_cast<int>(low);
}

std::vector<LowerBound> computeLowerBounds(const Instance& instance, const DecoderOptions& options) {
    const TaskTimes times = taskTimes(instance, options);
    std::vector<LowerBound> bounds;

    // Held rooms (the paper's Bed model): P||Cmax over the stays, rooms ready at their first
    // free time and not before the earliest release.
    for (int type = 0; type < kNumRoomTypes; ++type) {
        std::vector<int> stays;
        Minutes delta = kForever;
        Minutes release = kForever;
        std::vector<bool> isCandidate(instance.rooms.size(), false);
        for (const Surgery& surgery : instance.surgeries) {
            if (surgery.heldRoomType != type) continue;
            const auto [stay, last] = heldStay(instance, surgery);
            const Event& held = instance.events[static_cast<std::size_t>(surgery.firstEvent + last)];
            stays.push_back(static_cast<int>(stay));
            delta = std::min(delta, times.tail[static_cast<std::size_t>(surgery.firstEvent + last)] - held.postTime);
            release = std::min<Minutes>(release, options.useAvailability ? surgery.releaseTime : 0);
            for (const int r : surgery.heldRoomCandidates) isCandidate[static_cast<std::size_t>(r)] = true;
        }
        if (stays.empty()) continue;
        std::vector<Minutes> ready;
        for (std::size_t r = 0; r < instance.rooms.size(); ++r) {
            if (!isCandidate[r]) continue;
            const Minutes first = options.useAvailability ? instance.rooms[r].availability.front() : 0;
            ready.push_back(std::max(first, release));
        }
        std::ranges::sort(ready);
        const auto machines = static_cast<int>(ready.size());
        Minutes value = 0;
        std::string how;
        if (ready.front() == ready.back()) {
            value = ready.front() + parallelMachineBound(stays, machines);
            how = "P||Cmax with the bin-packing bound";
        } else {
            // Rooms free from different times: the free time of the rooms must hold every stay.
            const Minutes total = std::accumulate(stays.begin(), stays.end(), Minutes{0});
            Minutes sumReady = 0;
            value = kForever;
            for (std::size_t u = 1; u <= ready.size(); ++u) {  // the u rooms free first take all
                sumReady += ready[u - 1];
                if (u == ready.size() || ready[u] * static_cast<Minutes>(u) - sumReady >= total) {
                    value = ceilDiv(sumReady + total, static_cast<Minutes>(u));
                    break;
                }
            }
            value = std::max(value, ready.front() + *std::ranges::max_element(stays));
            how = "free time of the rooms";
        }
        bounds.push_back({"held rooms (Bed model)", clampBound(value + delta),
                          std::format("{} stays in {} {} rooms; {}", stays.size(), machines, roomTypeName(type), how)});

        // With availability slots, stays may only start at some times (business hours).
        if (!options.useAvailability) continue;
        std::vector<WindowedStay> windowed;
        bool restricted = false;
        for (const Surgery& surgery : instance.surgeries) {
            if (surgery.heldRoomType != type) continue;
            const auto [stay, last] = heldStay(instance, surgery);
            const Event& held = instance.events[static_cast<std::size_t>(surgery.firstEvent + last)];
            const Minutes until = stay - held.postTime + times.tail[static_cast<std::size_t>(surgery.firstEvent + last)];
            windowed.push_back({firstTaskStarts(instance, surgery, stay), stay, until});
            restricted = restricted || windowed.back().starts.size() > 1;
        }
        if (restricted) {
            bounds.push_back({"held rooms, start times", clampBound(startWindowsBound(windowed, machines)),
                              std::format("{} stays in {} {} rooms; each room waits for the next feasible start",
                                          windowed.size(), machines, roomTypeName(type))});
        }
    }

    // Rooms of each type (the paper's OR model, for every type), outside held rooms. The tasks
    // whose eligible rooms all lie in a set S (e.g. the operating rooms accepting one surgery
    // type) can only use the rooms of S: each distinct set of eligible rooms gives a bound.
    for (int type = 0; type < kNumRoomTypes; ++type) {
        std::vector<std::size_t> tasks;
        std::vector<std::vector<int>> sets;
        for (const Surgery& surgery : instance.surgeries) {
            for (int i = 0; i < surgery.numEvents; ++i) {
                const auto t = static_cast<std::size_t>(surgery.firstEvent + i);
                const Event& event = instance.events[t];
                if (event.roomType != type || event.roomType == surgery.heldRoomType) continue;
                tasks.push_back(t);
                std::vector<int> eligible = event.eligibleRooms;
                std::ranges::sort(eligible);
                if (!std::ranges::contains(sets, eligible)) sets.push_back(std::move(eligible));
            }
        }
        if (tasks.empty()) continue;
        std::vector<int> all;
        for (std::size_t r = 0; r < instance.rooms.size(); ++r) {
            if (instance.rooms[r].type == type) all.push_back(static_cast<int>(r));
        }
        if (!std::ranges::contains(sets, all)) sets.push_back(all);
        LowerBound best{std::format("rooms: {}{}", roomTypeName(type), type == kOperatingRoom ? " (OR model)" : ""), -1, ""};
        for (const std::vector<int>& set : sets) {
            Workload load;
            for (const std::size_t t : tasks) {
                const Event& event = instance.events[t];
                const bool inside = std::ranges::all_of(event.eligibleRooms, [&set](int r) { return std::ranges::contains(set, r); });
                if (inside) load.add(times.head[t], event.useTime(), times.tail[t] - event.postTime);
            }
            if (load.empty()) continue;
            std::vector<const std::vector<int>*> lists;
            if (options.useAvailability) {
                for (const int r : set) lists.push_back(&instance.rooms[static_cast<std::size_t>(r)].availability);
            }
            const auto [value, how] = resourceBound(load, static_cast<int>(set.size()), lists);
            if (clampBound(value) > best.minutes) {
                best.minutes = clampBound(value);
                best.detail = std::format("{} tasks in {} of the {} rooms; {}", load.work.size(), set.size(), all.size(), how);
            }
        }
        bounds.push_back(best);
    }

    // Surgeons, one at a time: the busiest gives the bound.
    {
        LowerBound best{"surgeons", -1, ""};
        for (std::size_t s = 0; s < instance.surgeons.size(); ++s) {
            Workload load;
            for (const Surgery& surgery : instance.surgeries) {
                if (surgery.surgeon != static_cast<int>(s)) continue;
                for (int i = 0; i < surgery.numEvents; ++i) {
                    const auto t = static_cast<std::size_t>(surgery.firstEvent + i);
                    const Event& event = instance.events[t];
                    if (event.needsSurgeon) load.add(times.head[t], event.useTime(), times.tail[t] - event.postTime);
                }
            }
            if (load.empty()) continue;
            std::vector<const std::vector<int>*> lists;
            if (options.useAvailability) lists.push_back(&instance.surgeons[s].availability);
            const auto [value, how] = resourceBound(load, 1, lists);
            if (clampBound(value) > best.minutes) {
                best = {"surgeons", clampBound(value),
                        std::format("surgeon {}, {} surgeries; {}", instance.surgeons[s].name, load.work.size(), how)};
            }
        }
        if (best.minutes >= 0) bounds.push_back(best);
    }

    // Equipment types, the units of one type at a time (only when equipment is scheduled).
    if (options.scheduleEquipment) {
        LowerBound best{"equipment", -1, ""};
        for (std::size_t f = 0; f < instance.equipment.size(); ++f) {
            Workload load;
            for (std::size_t t = 0; t < instance.events.size(); ++t) {
                const Event& event = instance.events[t];
                if (std::ranges::contains(event.equipment, static_cast<int>(f))) {
                    load.add(times.head[t], event.useTime(), times.tail[t] - event.postTime);
                }
            }
            if (load.empty()) continue;
            const auto [value, how] = resourceBound(load, instance.equipment[f].units, {});
            if (clampBound(value) > best.minutes) {
                best = {"equipment", clampBound(value),
                        std::format("{} ({} units), {} tasks; {}", instance.equipment[f].name, instance.equipment[f].units,
                                    load.work.size(), how)};
            }
        }
        if (best.minutes >= 0) bounds.push_back(best);
    }

    // Each surgery alone.
    const auto longest = std::ranges::max_element(times.chainEnd);
    if (longest != times.chainEnd.end()) {
        const auto k = static_cast<std::size_t>(longest - times.chainEnd.begin());
        bounds.push_back({"single surgery", clampBound(*longest),
                          std::format("surgery {} alone{}", instance.surgeries[k].name,
                                      options.useAvailability ? ", through its availability slots" : "")});
    }
    return bounds;
}

int bestLowerBound(const std::vector<LowerBound>& bounds) {
    int best = 0;
    for (const LowerBound& bound : bounds) best = std::max(best, bound.minutes);
    return best;
}

namespace {

/// Writes one LP constraint, a few terms per line (LP readers limit the line length).
class ConstraintWriter {
public:
    ConstraintWriter(std::ostream& out, const std::string& name) : out_(out) { out_ << ' ' << name << ':'; }
    void term(Minutes coefficient, const std::string& variable) {
        if (coefficient == 0) return;
        if (++terms_ % 8 == 0) out_ << "\n   ";
        out_ << (coefficient < 0 ? " - " : terms_ == 1 ? " " : " + ");
        if (coefficient != 1 && coefficient != -1) out_ << (coefficient < 0 ? -coefficient : coefficient) << ' ';
        out_ << variable;
    }
    void end(const std::string& sense, Minutes rhs) { out_ << ' ' << sense << ' ' << rhs << '\n'; }

private:
    std::ostream& out_;
    int terms_ = 0;
};

void writeBinaries(std::ostream& out, const std::vector<std::string>& names) {
    out << "Binaries\n";
    for (std::size_t i = 0; i < names.size(); ++i) out << ' ' << names[i] << (i % 10 == 9 ? "\n" : "");
    out << "\nEnd\n";
}

}  // namespace

bool writeHeldRoomModel(std::ostream& out, const Instance& instance, const DecoderOptions& options) {
    const TaskTimes times = taskTimes(instance, options);
    std::vector<std::size_t> held;
    for (std::size_t k = 0; k < instance.surgeries.size(); ++k) {
        if (instance.surgeries[k].heldRoomType >= 0) held.push_back(k);
    }
    if (held.empty()) return false;

    out << "\\ Relaxed model bounded by held rooms (paper, Appendix A), written by orsp\n"
        << "\\ Instance " << instance.name << ": " << held.size()
        << " stays. The optimum is a lower bound on the makespan, in minutes.\n"
        << "\\ x_r_k = 1: the stay of surgery k is in room r.\nMinimize\n obj: z\nSubject To\n";
    std::vector<std::string> binaries;
    std::vector<std::vector<std::size_t>> staysOf(instance.rooms.size());
    std::vector<Minutes> stay(instance.surgeries.size(), 0);
    Minutes delta = kForever;
    Minutes release = kForever;
    for (const std::size_t k : held) {
        const Surgery& surgery = instance.surgeries[k];
        const auto [length, last] = heldStay(instance, surgery);
        stay[k] = length;
        const Event& event = instance.events[static_cast<std::size_t>(surgery.firstEvent + last)];
        delta = std::min(delta, times.tail[static_cast<std::size_t>(surgery.firstEvent + last)] - event.postTime);
        release = std::min<Minutes>(release, options.useAvailability ? surgery.releaseTime : 0);
        for (const int r : surgery.heldRoomCandidates) staysOf[static_cast<std::size_t>(r)].push_back(k);
    }
    for (std::size_t r = 0; r < instance.rooms.size(); ++r) {
        if (staysOf[r].empty()) continue;
        const Minutes ready = std::max<Minutes>(options.useAvailability ? instance.rooms[r].availability.front() : 0, release);
        ConstraintWriter constraint(out, std::format("load_{}", r));
        constraint.term(1, "z");
        for (const std::size_t k : staysOf[r]) constraint.term(-stay[k], std::format("x_{}_{}", r, k));
        constraint.end(">=", ready + delta);
    }
    for (const std::size_t k : held) {
        ConstraintWriter constraint(out, std::format("assign_{}", k));
        for (const int r : instance.surgeries[k].heldRoomCandidates) {
            constraint.term(1, std::format("x_{}_{}", r, k));
            binaries.push_back(std::format("x_{}_{}", r, k));
        }
        constraint.end("=", 1);
    }
    out << "Bounds\n z free\n";
    writeBinaries(out, binaries);
    return true;
}

bool writeRoomTypeModel(std::ostream& out, const Instance& instance, const DecoderOptions& options, int roomType) {
    const TaskTimes times = taskTimes(instance, options);
    std::vector<std::size_t> tasks;
    for (const Surgery& surgery : instance.surgeries) {
        for (int i = 0; i < surgery.numEvents; ++i) {
            const auto t = static_cast<std::size_t>(surgery.firstEvent + i);
            if (instance.events[t].roomType == roomType && roomType != surgery.heldRoomType) tasks.push_back(t);
        }
    }
    if (tasks.empty()) return false;

    out << "\\ Relaxed model bounded by the rooms of type " << roomTypeName(roomType)
        << " (paper, Appendix B), written by orsp\n\\ Instance " << instance.name << ": " << tasks.size()
        << " tasks. The optimum is a lower bound on the makespan, in minutes.\n"
        << "\\ x_r_t: task t in room r; f_r_t / l_r_t: task t is the first / last one in room r.\n"
        << "Minimize\n obj: z\nSubject To\n";
    std::vector<std::vector<std::size_t>> tasksOf(instance.rooms.size());
    for (const std::size_t t : tasks) {
        for (const int r : instance.events[t].eligibleRooms) tasksOf[static_cast<std::size_t>(r)].push_back(t);
    }
    std::vector<std::string> binaries;
    for (std::size_t r = 0; r < instance.rooms.size(); ++r) {
        if (tasksOf[r].empty()) continue;
        ConstraintWriter load(out, std::format("load_{}", r));
        load.term(1, "z");
        for (const std::size_t t : tasksOf[r]) {
            const Event& event = instance.events[t];
            load.term(-times.head[t], std::format("f_{}_{}", r, t));
            load.term(-event.useTime(), std::format("x_{}_{}", r, t));
            load.term(-(times.tail[t] - event.postTime), std::format("l_{}_{}", r, t));
        }
        load.end(">=", 0);
        ConstraintWriter first(out, std::format("first_{}", r));
        for (const std::size_t t : tasksOf[r]) first.term(1, std::format("f_{}_{}", r, t));
        first.end("<=", 1);
        ConstraintWriter last(out, std::format("last_{}", r));
        for (const std::size_t t : tasksOf[r]) last.term(1, std::format("l_{}_{}", r, t));
        last.end("<=", 1);
        // A room with tasks has a first and a last one: sum x <= n * sum f (and the same for l).
        const auto count = static_cast<Minutes>(tasksOf[r].size());
        for (const char* kind : {"f", "l"}) {
            ConstraintWriter used(out, std::format("used_{}_{}", kind, r));
            for (const std::size_t t : tasksOf[r]) used.term(1, std::format("x_{}_{}", r, t));
            for (const std::size_t t : tasksOf[r]) used.term(-count, std::format("{}_{}_{}", kind, r, t));
            used.end("<=", 0);
        }
        for (const std::size_t t : tasksOf[r]) {
            for (const char* kind : {"f", "l"}) {
                ConstraintWriter only(out, std::format("{}x_{}_{}", kind, r, t));
                only.term(1, std::format("{}_{}_{}", kind, r, t));
                only.term(-1, std::format("x_{}_{}", r, t));
                only.end("<=", 0);
                binaries.push_back(std::format("{}_{}_{}", kind, r, t));
            }
            binaries.push_back(std::format("x_{}_{}", r, t));
        }
    }
    for (const std::size_t t : tasks) {
        ConstraintWriter constraint(out, std::format("assign_{}", t));
        for (const int r : instance.events[t].eligibleRooms) constraint.term(1, std::format("x_{}_{}", r, t));
        constraint.end("=", 1);
    }
    out << "Bounds\n z free\n";
    writeBinaries(out, binaries);
    return true;
}

}  // namespace orsp
