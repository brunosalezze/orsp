# Instances

| Folder | Files | Origin |
|---|---|---|
| `case-study/` | `p070` … `p233` (20 instances, 58–197 surgeries) | generated from data of the Santa Casa hospital (paper, Section 5); from ORSP-SantaCasa/Instances |
| `literature/no-business-hours/` | `CASE_01.dat` … `CASE_24.dat` (50–200 surgeries) | Burdett and Kozan (2018); called `fjspnostr` in the original programs |
| `literature/business-hours/` | the same 24 instances, with business hours | Burdett and Kozan (2018); called `fjspstr` in the original programs (see below) |
| `rescheduling/` | `p070_initial`, `p070_rescheduled`, `changes.txt` | the paper's rescheduling example; see [rescheduling/README.md](rescheduling/README.md) |

The files are unchanged copies of the originals. Every instance of the three original projects is here: ORSP-SantaCasa's `Instances` and `Reschedule` folders and ORSP-Australia's `Instances/ORSP` folder (RKO_Cpp v1.0 had no ORSP instances, only instances of other problems, such as the travelling salesman problem).

**License.** Like the code, the instances are released under the MIT License ([LICENSE](../LICENSE)), the license under which ORSP-SantaCasa and ORSP-Australia distributed them. The literature instances are those of R. L. Burdett and E. Kozan (2018), *An integrated approach for scheduling health care activities in a hospital*, European Journal of Operational Research 264(2), 756–773: please cite that paper when you use them.

The business-hours files are the no-business-hours files plus `BUSINESS_START` records. A record names a task (`BUSINESS_START,J1_02,15`) or, in `CASE_08.dat`, a machine (`BUSINESS_START,M2_01,15`). The reader turns these records into availability slots of the rooms they concern. Those rooms are open Monday to Friday, 08:00–17:00, with time 0 at Monday 08:00, for 52 weeks, and closed afterwards: the business hours of the paper (Section 5.2). The records name the admission tasks (machines `M1`) and the surgery tasks (`M2`) of every patient, so both kinds of room follow business hours, as in the program that produced the paper's results. The paper's text mentions only the operating rooms; `--business-rooms or` gives that model. In `CASE_08.dat`, the records name only the three operating rooms. The number at the end of each record is not used, as in the original program.

`orsp --help` lists the options that change the hours, or apply them to the case study. `scripts/business_hours.py` writes the same slots into instance files as `AVAILABILITY` records (literature) or availability lists (case study). [docs/instance-formats.md](../docs/instance-formats.md) describes the formats. `experiments/*.csv` lists the time limit and number of runs the paper used for each instance.
