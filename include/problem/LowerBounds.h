#pragma once
/**
 * @file LowerBounds.h
 * @brief Lower bounds on the makespan, computed in milliseconds, and the paper's two relaxed
 *        formulations (Appendices A and B) written as MIP models in LP format.
 *
 * Every bound holds for every schedule the validator accepts (ScheduleValidator.h) under the
 * given DecoderOptions, so the gap between a solution and the best bound is a true optimality
 * gap. The bounds relax the problem in different ways:
 *
 *  - held rooms (the paper's "Bed" model): each patient holds a bed (case study) or a ward
 *    (literature) from its first task to the end of its stay, plus the cleaning. Assigning the
 *    stays to rooms is a P||Cmax problem, bounded with the bin-packing bound L2 of Martello and
 *    Toth inside a search on the makespan. On the literature instances this gives the paper's
 *    Bed bound (computed there by Gurobi in up to an hour) on 20 of 24 instances.
 *  - held rooms, start times: with availability slots (business hours), a stay can only start
 *    when its chain of tasks fits the slots of its rooms and surgeon; a room that ends a stay
 *    stays idle until the next feasible start of some stay.
 *  - rooms of one type (the paper's "OR" model, for every type that is not held): each room
 *    processes its tasks one at a time between the earliest start of its first task and the
 *    remaining time after its last task. With availability slots (business hours), two more
 *    bounds count the free time and the free windows the work needs.
 *  - surgeons and equipment: the same, one surgeon or the units of one equipment type at a time.
 *  - single surgery: the earliest end of each surgery scheduled alone, through the availability
 *    slots of its rooms and surgeon.
 *
 * Notation (per task t of surgery k): d duration, c cleaning (postTime), m transfer, w = d + c the
 * time a room is busy; head = earliest start of t; tail = minimum time from the end of t to the
 * end of the surgery. A room that finishes a task at time f gives makespan >= f - c + tail.
 */

#include "problem/GreedyInsertionDecoder.h"
#include "problem/Instance.h"

#include <iosfwd>
#include <string>
#include <vector>

namespace orsp {

/// One lower bound on the makespan, in minutes.
struct LowerBound {
    std::string name;    ///< what was relaxed, e.g. "held rooms (Bed model)"
    int minutes = 0;     ///< AvailabilityList::kClosedTail: no schedule fits in the availability slots
    std::string detail;  ///< how the value was obtained
};

/**
 * @brief Computes every lower bound of the instance.
 * @param options The model the bounds hold for: without availability (useAvailability false)
 *        slots and release times are ignored; equipment counts only with scheduleEquipment.
 * @return The bounds in a fixed order (held rooms, room types, surgeons, equipment, single
 *         surgery); types and resources an instance lacks are left out.
 */
std::vector<LowerBound> computeLowerBounds(const Instance& instance, const DecoderOptions& options);

/// @return The largest bound of @p bounds (0 when empty).
int bestLowerBound(const std::vector<LowerBound>& bounds);

/**
 * @brief Bin-packing lower bound L2 of Martello and Toth (1990).
 * @return A lower bound on the number of bins of size @p capacity that hold @p items
 *         (items.size() + 1 when some item is larger than a bin).
 */
int binPackingBound(const std::vector<int>& items, int capacity);

/**
 * @brief Lower bound for P||Cmax: @p jobs on @p machines identical machines.
 *
 * The largest of: the average load, the longest job, the m-th plus the (m+1)-th longest job, and
 * the smallest makespan C that binPackingBound does not prove infeasible.
 */
int parallelMachineBound(std::vector<int> jobs, int machines);

/**
 * @brief Writes the paper's "Bed" relaxation (Appendix A) as a MIP in LP format.
 *
 * Variables x_r_k: stay k is assigned to held room r. Minimises z subject to
 * z >= ready_r + sum_k q_k x_r_k + delta for every room, where q_k is the stay plus the cleaning
 * of the held room and delta the smallest tail - cleaning (see computeLowerBounds()); each stay
 * goes to one of its candidate rooms. Its optimum (any solver reading LP files: Gurobi, CPLEX,
 * HiGHS, SCIP, CBC) is a lower bound on the makespan in minutes.
 * @return false (and writes nothing) if no surgery holds a room.
 */
bool writeHeldRoomModel(std::ostream& out, const Instance& instance, const DecoderOptions& options);

/**
 * @brief Writes the paper's "OR" relaxation (Appendix B), for any room type, as a MIP in LP format.
 *
 * Variables x_r_t (task t in room r), f_r_t (first in r), l_r_t (last in r). Minimises z
 * subject to z >= sum_t (head_t f_r_t + w_t x_r_t + (tail_t - c_t) l_r_t) for every room; each
 * task goes to one eligible room; a room with tasks has one first and one last task.
 * @return false (and writes nothing) if no task of @p roomType is outside a held room.
 */
bool writeRoomTypeModel(std::ostream& out, const Instance& instance, const DecoderOptions& options, int roomType);

}  // namespace orsp
