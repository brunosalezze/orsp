#pragma once
/**
 * @file Instance.h
 * @brief Data model of the Integrated Operating Room Scheduling Problem (IORSP).
 *
 * Both instance families of the paper are converted into this single model:
 *  - case-study instances (Santa Casa hospital, files p070 ... p233), and
 *  - literature instances of Burdett and Kozan (2018) (files CASE_01.dat ... CASE_24.dat, with
 *    and without business hours).
 *
 * In both families, business hours are availability slots of rooms (operating rooms, and in the
 * literature business-hours set also admission rooms): the readers
 * turn them into slots (BusinessHours.h), so the model has no other notion of opening hours and
 * one decoder serves every case.
 *
 * Vocabulary (paper -> code): surgery k -> Surgery, task t -> Event, rooms R -> Room,
 * surgeons -> Surgeon, equipment types E_f -> EquipmentType (with several identical units),
 * availability slots (AS) -> AvailabilityList. All times are integer minutes.
 *
 * The original programs kept these data in global vectors and fixed-size arrays (e.g.
 * NUM_EQUIPTYPES, MAX_NUM_EVENTS, char name[300]); here everything is sized at run time.
 */

#include "problem/AvailabilityList.h"

#include <string>
#include <string_view>
#include <vector>

namespace orsp {

inline constexpr int kMinutesPerDay = 1440;

/**
 * @brief Room categories, in the order a patient usually visits them.
 *
 * Case study: bed (pre/post-operative bed, held during the whole stay), operating room,
 * intensive care unit and post-surgery recovery unit (PSRU, called "ward" in the original
 * code). Literature: machine groups M1 (pre-operative holding), M2 (operating theatre),
 * M3 (post-anaesthesia recovery) and M4 (ward, held during the whole stay) map to 0..3.
 */
enum RoomType : int { kBed = 0, kOperatingRoom = 1, kIcu = 2, kWard = 3 };
inline constexpr int kNumRoomTypes = 4;

/// @return Short name of a room type ("bed", "or", "icu", "ward").
std::string_view roomTypeName(int type);

/// File format an instance was read from.
enum class InstanceFormat { CaseStudy, Literature };

struct Room {
    std::string name;
    int type = kBed;
    std::vector<int> availability{0};  ///< initial AS points (see AvailabilityList)
    std::vector<bool> surgeryTypes;    ///< case-study ORs: surgery types the room accepts
};

struct Surgeon {
    std::string name;
    std::vector<int> availability{0};  ///< initial AS points
};

struct EquipmentType {
    std::string name;
    int units = 1;  ///< number of identical units that can be used simultaneously
};

/// One task of a surgery: a stay of the patient in a room of a given type.
struct Event {
    std::string name;
    int surgery = -1;            ///< index of the owning surgery
    int roomType = kBed;
    int duration = 0;            ///< time the patient spends in the room (minutes)
    int blockingLimit = 0;       ///< max waiting time in this room before the next task starts
    int transferTime = 0;        ///< time to move the patient to the next room
    int postTime = 0;            ///< cleaning/turnover time of the room after the patient leaves
    bool needsSurgeon = false;   ///< the surgery's surgeon must be free (operating-room tasks)
    std::vector<int> equipment;      ///< required equipment types (one unit of each)
    std::vector<int> eligibleRooms;  ///< rooms that can host the task, in input order

    /// @return Minutes the room (and surgeon/equipment) is occupied when there is no blocking.
    [[nodiscard]] int useTime() const { return duration + postTime; }
};

struct Surgery {
    std::string name;
    int surgeon = -1;        ///< index into Instance::surgeons, -1 when not modelled
    int surgeryType = 0;     ///< case study: speciality used for OR compatibility
    int priority = 0;        ///< larger values are scheduled first when priorities are enabled
    int releaseTime = 0;     ///< earliest start of the first task (patient availability)
    int firstEvent = 0;      ///< index of the first task in Instance::events
    int numEvents = 0;
    /// Room type held by the patient from the start of the first task until the end of the last
    /// task of that type (case study: the bed; literature: the ward). -1 when none.
    int heldRoomType = -1;
    std::vector<int> heldRoomCandidates;  ///< rooms that can be held, in input order
};

struct Instance {
    std::string name;
    InstanceFormat format = InstanceFormat::CaseStudy;
    std::vector<Room> rooms;
    std::vector<Surgeon> surgeons;
    std::vector<EquipmentType> equipment;
    std::vector<Surgery> surgeries;
    std::vector<Event> events;  ///< all tasks, grouped by surgery and ordered inside each surgery
    int numSurgeryTypes = 0;
    std::vector<std::string> warnings;  ///< data problems the reader worked around
    std::string businessHours;  ///< business hours the reader turned into slots (BusinessHours::describe()), or empty

    /// @return Number of random keys of a solution (one per surgery).
    [[nodiscard]] int numSurgeries() const { return static_cast<int>(surgeries.size()); }

    /// @return Number of rooms of each type, e.g. {31, 3, 2, 4} for p070.
    [[nodiscard]] std::vector<int> roomsPerType() const;

    /// @return Shortest useTime() of all tasks: free slots shorter than this are useless.
    [[nodiscard]] int shortestTask() const;

    /// @return Total number of equipment units (sum of EquipmentType::units).
    [[nodiscard]] int numEquipmentUnits() const;

    /// @return The earliest time after which some room is never free again (the end of a closed
    ///         availability list, such as the last week of business hours), or -1 if every room
    ///         eventually stays free.
    [[nodiscard]] int closedFrom() const;

    /**
     * @brief Completes derived data and checks consistency (called by the readers).
     *
     * Builds Event::eligibleRooms (rooms of the right type; for case-study operating rooms,
     * only those accepting the surgery's type), Surgery::heldRoomCandidates and
     * Event::needsSurgeon, then validates every assumption the decoder relies on. Among them:
     * every task fits in some availability slot of some eligible room, and held rooms are free
     * forever from some time on (their availability list has an odd number of points).
     * @throws util::ParseError describing the first inconsistency found, e.g. a task without
     *         any compatible room (the original program printed a message and called exit(1)
     *         in the middle of a run).
     */
    void finalize();

    /// @return A one-line description: name, format, surgeries, rooms per type.
    [[nodiscard]] std::string summary() const;
};

}  // namespace orsp
