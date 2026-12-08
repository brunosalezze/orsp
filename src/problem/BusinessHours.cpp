#include "problem/BusinessHours.h"

#include "util/Text.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <limits>
#include <utility>

namespace orsp {

namespace {

using util::ParseError;

constexpr int kMinutesPerWeek = 7 * kMinutesPerDay;
constexpr std::array<std::string_view, 7> kDayNames{"mon", "tue", "wed", "thu", "fri", "sat", "sun"};

// A set of free times is a sorted list of disjoint [begin, end) intervals; the last end may be
// kForever (free from then on). 64-bit, so that the arithmetic below cannot overflow.
using Interval = std::pair<std::int64_t, std::int64_t>;
constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max();

/// Sorts, drops empty intervals and merges overlapping or touching ones.
std::vector<Interval> normalize(std::vector<Interval> intervals) {
    std::ranges::sort(intervals);
    std::vector<Interval> merged;
    for (const auto& [begin, end] : intervals) {
        if (end <= begin) continue;
        if (!merged.empty() && begin <= merged.back().second) {
            merged.back().second = std::max(merged.back().second, end);
        } else {
            merged.emplace_back(begin, end);
        }
    }
    return merged;
}

/// Availability points -> intervals (an odd count: free from the last point on).
std::vector<Interval> fromPoints(const std::vector<int>& points) {
    std::vector<Interval> intervals;
    for (std::size_t i = 0; i + 1 < points.size(); i += 2) intervals.emplace_back(points[i], points[i + 1]);
    if (points.size() % 2 == 1) intervals.emplace_back(points.back(), kForever);
    return normalize(std::move(intervals));
}

/// Intervals -> availability points; {0, 0} (never free) when there are none.
std::vector<int> toPoints(const std::vector<Interval>& intervals) {
    std::vector<int> points;
    for (const auto& [begin, end] : intervals) {
        points.push_back(static_cast<int>(begin));
        if (end != kForever) points.push_back(static_cast<int>(end));
    }
    if (points.empty()) points = {0, 0};
    return points;
}

std::string clock(int minutes) { return std::format("{:02}:{:02}", minutes / 60, minutes % 60); }

}  // namespace

void BusinessHours::validate() const {
    if (std::ranges::none_of(days, [](bool isOpen) { return isOpen; })) throw ParseError("business hours: no opening day");
    if (open < 0 || open > kMinutesPerDay || close < 0 || close > kMinutesPerDay || startClock < 0 ||
        startClock > kMinutesPerDay) {
        throw ParseError("business hours: clock times must be between 00:00 and 24:00");
    }
    if (open == close) throw ParseError("business hours: opening and closing times must differ");
    if (startDay < 0 || startDay > 6) throw ParseError("business hours: invalid weekday of time 0");
    // The last point must stay below AvailabilityList::kClosedTail.
    if (weeks < 1 || std::int64_t{weeks} * kMinutesPerWeek + kMinutesPerDay >= AvailabilityList::kClosedTail) {
        throw ParseError("business hours: the number of weeks must be between 1 and 99,000");
    }
    for (int type : roomTypes) {
        if (type < 0 || type >= kNumRoomTypes) throw ParseError(std::format("business hours: invalid room type {}", type));
    }
}

bool BusinessHours::appliesTo(int roomType) const {
    return roomTypes.empty() || std::ranges::contains(roomTypes, roomType);
}

std::vector<int> BusinessHours::points() const {
    validate();
    const std::int64_t horizon = std::int64_t{weeks} * kMinutesPerWeek;
    const int length = close > open ? close - open : close - open + kMinutesPerDay;  // past midnight
    std::vector<Interval> windows;
    // Calendar days around the horizon: the day before time 0 may still be open at time 0.
    for (int day = -1; day <= weeks * 7; ++day) {
        if (!days[static_cast<std::size_t>(((startDay + day) % 7 + 7) % 7)]) continue;
        const std::int64_t begin = std::int64_t{day} * kMinutesPerDay - startClock + open;
        windows.emplace_back(std::max<std::int64_t>(begin, 0), std::min(begin + length, horizon));
    }
    if (openAfter) windows.emplace_back(horizon, kForever);
    return toPoints(normalize(std::move(windows)));
}

std::string BusinessHours::describe() const {
    std::string dayList;
    for (std::size_t d = 0; d < days.size(); ++d) {
        if (days[d]) dayList += std::format("{}{}", dayList.empty() ? "" : ",", kDayNames[d]);
    }
    std::string rooms;
    for (int type : roomTypes) rooms += std::format("{}{}", rooms.empty() ? "" : ",", roomTypeName(type));
    if (rooms.empty()) rooms = "named by the records";
    return std::format("days {}, {}-{}, time 0 = {} {}, {} weeks, then {}, rooms {}", dayList, clock(open),
                       clock(close), kDayNames[static_cast<std::size_t>(startDay)], clock(startClock), weeks,
                       openAfter ? "open" : "closed", rooms);
}

std::vector<int> intersectAvailability(const std::vector<int>& a, const std::vector<int>& b) {
    const std::vector<Interval> first = fromPoints(a);
    const std::vector<Interval> second = fromPoints(b);
    std::vector<Interval> both;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < first.size() && j < second.size()) {
        const std::int64_t begin = std::max(first[i].first, second[j].first);
        const std::int64_t end = std::min(first[i].second, second[j].second);
        if (begin < end) both.emplace_back(begin, end);
        if (first[i].second < second[j].second) {
            ++i;
        } else {
            ++j;
        }
    }
    return toPoints(both);
}

int applyBusinessHours(Instance& instance, const BusinessHours& hours, const std::vector<bool>& selected) {
    const std::vector<int> open = hours.points();
    std::vector<bool> held(kNumRoomTypes, false);
    for (const Surgery& surgery : instance.surgeries) {
        if (surgery.heldRoomType >= 0) held[static_cast<std::size_t>(surgery.heldRoomType)] = true;
    }
    int count = 0;
    std::vector<bool> restrictedTypes(kNumRoomTypes, false);
    for (std::size_t r = 0; r < instance.rooms.size(); ++r) {
        Room& room = instance.rooms[r];
        if (r >= selected.size() || !selected[r] || !hours.appliesTo(room.type)) continue;
        if (held[static_cast<std::size_t>(room.type)]) {
            throw ParseError(std::format("{}: rooms of type {} are held during whole stays and cannot follow "
                                         "business hours",
                                         instance.name, roomTypeName(room.type)));
        }
        room.availability = intersectAvailability(room.availability, open);
        restrictedTypes[static_cast<std::size_t>(room.type)] = true;
        ++count;
    }
    if (count > 0) {
        BusinessHours applied = hours;  // describe the room types actually restricted
        applied.roomTypes.clear();
        for (int t = 0; t < kNumRoomTypes; ++t) {
            if (restrictedTypes[static_cast<std::size_t>(t)]) applied.roomTypes.push_back(t);
        }
        instance.businessHours = std::format("{} ({} rooms)", applied.describe(), count);
    }
    return count;
}

}  // namespace orsp
