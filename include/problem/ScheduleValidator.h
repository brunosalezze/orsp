#pragma once
/**
 * @file ScheduleValidator.h
 * @brief Independent feasibility check of decoded schedules.
 *
 * The validator re-checks a Schedule against the instance data without using any of the
 * decoder's data structures: task order and transfer times, blocking limits, room
 * eligibility, held rooms, availability slots and the absence of double bookings of rooms,
 * surgeons and equipment units. It is used by the unit tests on thousands of random key
 * vectors and by the command-line option --validate.
 */

#include "problem/GreedyInsertionDecoder.h"
#include "problem/Instance.h"

#include <string>
#include <vector>

namespace orsp {

/**
 * @brief Lists every constraint violated by a schedule.
 * @param instance Instance the schedule was decoded from.
 * @param schedule Schedule to check (from GreedyInsertionDecoder::schedule()).
 * @param options  Model switches the schedule was decoded with (they define, for instance,
 *                 whether a blocked patient keeps the room and whether equipment is booked).
 * @return Human-readable descriptions of the violations; empty when the schedule is feasible.
 */
std::vector<std::string> validateSchedule(const Instance& instance, const Schedule& schedule,
                                          const DecoderOptions& options);

}  // namespace orsp
