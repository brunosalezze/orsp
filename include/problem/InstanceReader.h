#pragma once
/**
 * @file InstanceReader.h
 * @brief Readers for the two instance formats used in the paper.
 *
 * Case-study format (white-space separated, see instances/README.md):
 * @code
 *   numSurgeons numSurgeries numRooms numSurgeryTypes numEquipmentTypes
 *   per surgeon:   name numPoints point...                       (availability slots)
 *   per equipment: name numUnits
 *   per surgery:   name surgeryType surgeonName priority releaseTime numTasks
 *     per task:    name roomType duration blockingLimit transferTime postTime equipmentBits
 *   per room:      name roomType [surgeryTypeBits, ORs only] availability
 *                  (beds: one point; other rooms: numPoints point...)
 * @endcode
 *
 * Literature format (Burdett and Kozan, 2018), one comma-separated record per line:
 * @code
 *   J1,J1_02,BLOCKING,60,M2_01,271,M2_02,271,...   task J1_02, blocking limit, eligible machines and durations
 *   OVERLAP,J1_02,15          transfer time after the task
 *   POST_SETUP,J1_02,15       cleaning time of the room after the task
 *   CAPTURE,J1_04,J1_01       the room of task 04 is held from the start of task 01
 *   AVAILABILITY,M2_01,0,540,1440,1980,...   availability slots of a machine (see AvailabilityList)
 *   BUSINESS_START,J1_02,15   the rooms of task J1_02 follow business hours (the number is not used)
 *   BUSINESS_START,M2_01,15   machine M2_01 follows business hours
 *   SYNCHRONIZE,J1 / GROUP,4,M4_01,...   informative, not used by the model
 *   # text                    comment
 * @endcode
 *
 * Business hours become availability slots while the file is read (BusinessHours.h): the rooms
 * named by BUSINESS_START records get them (the original files name the admission and surgery
 * tasks). ReadOptions can change the hours, limit them to some room types, apply them to every
 * instance, or ignore the records.
 */

#include "problem/BusinessHours.h"
#include "problem/Instance.h"

#include <filesystem>
#include <istream>
#include <string>

namespace orsp {

/// Which rooms the readers give business hours to.
enum class BusinessHoursMode {
    FromFile,  ///< rooms named by BUSINESS_START records (literature files); the default
    Always,    ///< every room whose type follows business hours, in both formats
    Never,     ///< none: BUSINESS_START records are ignored
};

/// Settings of the readers.
struct ReadOptions {
    BusinessHoursMode businessHoursMode = BusinessHoursMode::FromFile;
    BusinessHours businessHours;  ///< hours and room types; the defaults are the paper's
};

/**
 * @brief Reads an instance file, detecting its format from the first line.
 * @param path Path of a case-study or literature instance.
 * @param options Business hours to turn into availability slots.
 * @return The finalized instance (Instance::finalize() already called).
 * @throws util::ParseError if the file cannot be opened or is malformed.
 */
Instance readInstance(const std::filesystem::path& path, const ReadOptions& options = {});

/**
 * @brief Parses a case-study instance (port of ReadData of the case-study program).
 * @param input Stream positioned at the beginning of the file.
 * @param name  Instance name stored in the result and used in error messages.
 * @param options With BusinessHoursMode::Always, the rooms get business hours.
 */
Instance readCaseStudyInstance(std::istream& input, const std::string& name, const ReadOptions& options = {});

/**
 * @brief Parses a literature instance (port of ReadDataAustralian, extended to read the
 *        eligible machines, the CAPTURE records and availability slots).
 * @param input Stream positioned at the beginning of the file.
 * @param name  Instance name stored in the result and used in error messages.
 * @param options Which rooms get business hours (see BusinessHoursMode), and which hours.
 */
Instance readLiteratureInstance(std::istream& input, const std::string& name, const ReadOptions& options = {});

}  // namespace orsp
