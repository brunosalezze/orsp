#pragma once
/**
 * @file BusinessHours.h
 * @brief Business hours (paper, Section 5.2), turned into availability slots of rooms.
 *
 * The decoder has no notion of business hours: like any other opening time, they are
 * availability slots of rooms (AvailabilityList). The readers turn them into slots while reading
 * an instance, so one decoder serves both instance families, with or without business hours:
 *  - literature files flag business hours with BUSINESS_START records (the original files of
 *    the business-hours set); the reader gives business hours to the rooms they name: the
 *    admission rooms and the operating rooms, as in the program that produced the paper's results;
 *  - with ReadOptions::businessHours = Always (option --business-hours), every room of the
 *    chosen types (by default the operating rooms) follows them, in both formats.
 *
 * A room's business hours are intersected with the slots it already has, so it keeps its own
 * closures. scripts/business_hours.py writes the same slots into instance files.
 */

#include "problem/Instance.h"

#include <array>
#include <string>
#include <vector>

namespace orsp {

/// Opening hours that repeat every week, from time 0 on, for a number of weeks.
struct BusinessHours {
    std::array<bool, 7> days{true, true, true, true, true, false, false};  ///< open weekdays, Monday first
    int open = 8 * 60;        ///< opening time, minutes after midnight
    int close = 17 * 60;      ///< closing time; a time <= open closes the next day
    int startDay = 0;         ///< weekday of time 0 (0 = Monday)
    int startClock = 8 * 60;  ///< clock time of time 0 (the literature files start on Monday 08:00)
    int weeks = 52;           ///< weeks of business hours
    bool openAfter = false;   ///< after the last week: rooms always free (true) or closed for good
    /// Room types that may follow business hours. Empty (the default): every room the
    /// BUSINESS_START records name, or, with BusinessHoursMode::Always, the operating rooms.
    std::vector<int> roomTypes;

    bool operator==(const BusinessHours&) const = default;

    /// @throws util::ParseError if a value is out of range (e.g. open == close, weeks < 1).
    void validate() const;

    /// @return Whether rooms of @p roomType may follow these hours (always true when roomTypes is empty).
    [[nodiscard]] bool appliesTo(int roomType) const;

    /// @return The opening windows as availability points (see AvailabilityList): for the
    ///         default hours {0, 540, 1440, 1980, ...}, an even count (closed after the last week).
    [[nodiscard]] std::vector<int> points() const;

    /// @return A description such as "days mon,tue,wed,thu,fri, 08:00-17:00, time 0 = mon 08:00,
    ///         52 weeks, then closed, rooms or" (the comment scripts/business_hours.py writes);
    ///         "rooms named by the records" when roomTypes is empty.
    [[nodiscard]] std::string describe() const;
};

/**
 * @brief Intersection of two availability lists: the times when both are free.
 * @return Availability points; {0, 0} (never free) when the lists share no time.
 */
std::vector<int> intersectAvailability(const std::vector<int>& a, const std::vector<int>& b);

/**
 * @brief Gives business hours to rooms: each selected room whose type follows @p hours gets
 *        the intersection of its availability and the hours.
 *
 * Records what was done, with the room types actually restricted, in Instance::businessHours.
 * Called by the readers before
 * Instance::finalize(), which then checks that every task still fits in some slot.
 * @param selected One flag per room (Instance::rooms): the rooms that may follow the hours.
 * @return Number of rooms that follow business hours.
 * @throws util::ParseError if @p hours is invalid, or if a room type that follows them is held
 *         during whole stays (case-study beds, literature wards), whose rooms must stay free.
 */
int applyBusinessHours(Instance& instance, const BusinessHours& hours, const std::vector<bool>& selected);

}  // namespace orsp
