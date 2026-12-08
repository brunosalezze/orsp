# Instance and output formats

`orsp` reads two instance formats and detects which one a file uses: literature files are comma separated, case-study files are not. Both are converted into one data model (`include/problem/Instance.h`).

Times are integer minutes from the start of the planning horizon. In the literature instances, time 0 is Monday 08:00.

## Model in brief

A **surgery** (a patient, called a *job* in the literature files) is a chain of **tasks**. Each task is a stay in a room of one type:

| Type | Case study | Literature (Burdett & Kozan, 2018) | Name in outputs |
|---|---|---|---|
| 0 | pre/post-operative bed | M1: pre-operative holding | `bed` |
| 1 | operating room (OR) | M2: operating theatre | `or` |
| 2 | intensive care unit | M3: post-anaesthesia recovery | `icu` |
| 3 | post-surgery recovery unit (PSRU) | M4: ward | `ward` |

Each task has the following data:

- **duration**: the time the patient spends in the room.
- **blocking limit**: the longest time the patient may wait in the room, after the task, for the next room to become free.
- **transfer time**: the time needed to move the patient to the next room.
- **post time**: the time needed to clean the room after the patient leaves. The room and the surgeon are busy for duration + post time.
- **equipment**: the equipment types it needs, one unit of each (case study only).

Operating-room tasks also need the surgery's **surgeon**.

The patient keeps one room of a given type (the **held room**) from the start of the first task until the end of the last task of that type:

- in the case study, the bed of the first task: the patient returns to it after the surgery;
- in the literature instances, the ward, given by the `CAPTURE` records.

Rooms, surgeons and equipment units have **availability slots** (AS). Patients have a release time. The objective is to minimise the makespan, the end of the last task.

## Availability lists

An availability list is a sorted list of an odd number of time points:

```text
a0 b0 a1 b1 ... ak
```

It means that the subject is free in `[a0, b0)`, `[a1, b1)`, … and from `ak` onwards forever. A list with an even number of points, `a0 b0 … ak bk`, has no such tail: the subject is never free after `bk`. Three examples:

- `0` means always free;
- `0 900 1440 2340 20160` means free during the first 15 hours of day 0 (`[0, 900)`) and of day 1 (`[1440, 2340)`), and from day 14 (minute 20160) onwards;
- `0 540 1440 1980` means free during the first 9 hours of days 0 and 1, and never again.

**Business hours** (paper, Section 5.2) are availability slots like any other: the rooms that follow them are free only in their opening windows. A task and the cleaning after it must fit within one window. The reader creates the slots from the `BUSINESS_START` records of the literature files (see below), or for every instance with `--business-hours`. The defaults are Monday to Friday 08:00–17:00, with time 0 at Monday 08:00 as in the literature files, for 52 weeks, and closed afterwards. The `--business-*` options of `orsp --help` change them. A room's business hours are intersected with its own slots: the case-study files already give their operating rooms weekday slots for two weeks, then leave them free. `scripts/business_hours.py` writes the same slots into instance files of either format.

If a schedule needs a room after the last slot of a closed list, the decoder still places the task, from minute 1,000,000,000 on; the program warns, and `--validate` reports the surgery. Either the slots end too early or some surgery fits in no opening window.

## Case-study format (`instances/case-study/pNNN`)

Whitespace-separated tokens. Line breaks have no meaning, but the files put one record per line.

```text
numSurgeons numSurgeries numRooms numSurgeryTypes numEquipmentTypes
numSurgeons x      surgeonName numPoints point...
numEquipmentTypes x  equipmentName units
numSurgeries x     surgeryName surgeryType surgeonName priority releaseTime numTasks task...
                   where each task is: taskName roomType duration blockingLimit transferTime postTime equipmentFlags
numRooms x         roomName roomType [surgeryTypeFlags] availability
```

- `equipmentFlags` is a string of `numEquipmentTypes` characters `0`/`1`. Character *f* is `1` when the task needs one unit of equipment type *f* (in input order).
- `surgeryTypeFlags` appears only for operating rooms (type 1). It is a string of `numSurgeryTypes` characters. Character *t* is `1` when the room accepts surgeries of type *t*.
- `availability` is a single number for beds (type 0): the bed is free from that time onwards. For the other room types it is `numPoints point...`.
- `priority` is used only with `--priorities`: larger values are scheduled first. `releaseTime` is the earliest start of the first task.
- With `--no-availability`, every list is replaced by `0` (always free), business hours included, and release times are ignored. This is the paper's "No AS" scenario and `WITH_TIME_WINDOWS false` in the original program.

An excerpt of `p070`, which has 16 surgeons, 58 surgeries, 40 rooms, 12 surgery types and 10 equipment types:

```text
16 58 40 12 10
5722 19 0 900 1440 2340 2880 3780 4320 5220 7200 8100 10080 10980 12960 13860 14400 15300 15840 16740 20160
...
278371 8 9892 3 0 4  0 0 183 60 15 0 0000000000  1 1 225 60 15 30 0000000011  2 3 45 60 25 30 0000000000  3 0 2670 60 15 30 0000000000
...
13340 0 1440
46048 1 111111110011 21 0 900 1440 2340 ...
64610 2 1 0
```

Surgery `278371` is of type 8, done by surgeon `9892`, with priority 3 and release time 0. It has four tasks:

1. bed, 183 minutes;
2. OR, 225 minutes, needing equipment types 8 and 9;
3. recovery unit, 45 minutes;
4. back to the bed, 2,670 minutes.

The reader reports errors with the file name and position. A surgery whose surgeon is not declared produces a warning, and the surgeon is taken as always available. The original program read out of bounds in that case.

## Literature format (`instances/literature/*/CASE_NN.dat`)

These are the instances of Burdett and Kozan (2018). The files have one comma-separated record per line; a trailing comma is allowed.

| Record | Meaning |
|---|---|
| `Jx,Jx_yy,BLOCKING,limit,Mg_i,time,Mg_j,time,...` | Task `yy` of job `x`, with its blocking limit, followed by the eligible machines and the processing time on each. All machines of a task must belong to one group `g` (the room type is `g − 1`), and all times must be equal; both hold in all 48 files. |
| `OVERLAP,Jx_yy,minutes` | transfer time after task `yy` |
| `POST_SETUP,Jx_yy,minutes` | cleaning time of the room after task `yy` |
| `CAPTURE,Jx_held,Jx_from` | The room of task `held` (the ward) is reserved from the start of task `from`, the job's first task, until the end of task `held`. |
| `AVAILABILITY,Mg_i,point,...` | availability slots of a machine, as an availability list (see above); without it, the machine is always free. At most one per machine. |
| `BUSINESS_START,Jx_yy,number` or `BUSINESS_START,Mg_i,number` | The rooms of task `yy` (or machine `Mg_i`) follow business hours (`--business-rooms` can limit this to some room types). The number is not used. |
| `# text` | comment |
| `SYNCHRONIZE`, `GROUP`, `+` | not part of the paper's model; ignored |

An excerpt of `business-hours/CASE_01.dat`, which ends with its business-hours records:

```text
J1,J1_01,BLOCKING,60,M1_01,49,M1_02,49,M1_03,49,M1_04,49,M1_05,49,
J1,J1_02,BLOCKING,60,M2_01,81,M2_02,81,
J1,J1_03,BLOCKING,60,M3_01,133,M3_02,133,M3_03,133,M3_04,133,M3_05,133,
J1,J1_04,BLOCKING,60,M4_01,3426,M4_02,3426,...,M4_10,3426,
...
CAPTURE,J1_04,J1_01
...
BUSINESS_START,J1_01,15,
BUSINESS_START,J1_02,15,
...
```

The reader gives the five admission rooms of task `J1_01` (`M1_01` … `M1_05`) and the two operating rooms of task `J1_02` (`M2_01`, `M2_02`) the availability list `0,540,1440,1980,2880,3420,…`. That is the same as the line `AVAILABILITY,M2_01,0,540,1440,1980,…`, which `scripts/business_hours.py --rooms bed,or` writes. With `--business-rooms or`, the admission rooms stay always free.

## Rescheduling instances (`instances/rescheduling`)

`p070_initial` and `p070_rescheduled` are case-study files describing a plan and the same plan after changes. `changes.txt` lists the surgeries that were cancelled, kept fixed or added. See [instances/rescheduling/README.md](../instances/rescheduling/README.md).

## Results file (`--results FILE`)

The program appends one CSV row per run and writes the header when the file is new or empty.

| Column | Meaning |
|---|---|
| `instance`, `file` | instance name and path as given on the command line |
| `method` | `brkga-ql`, `brkga`, `sa` or `ils` |
| `run`, `seed` | run number (1, 2, …) and the seed it used |
| `threads`, `time_limit`, `max_evals` | settings of the run (0 = no evaluation limit) |
| `decoder` | `model` (paper model) or `legacy` (`--legacy-decoder`) |
| `availability` | 1 with availability slots, 0 with `--no-availability` |
| `best_days`, `best_minutes` | makespan of the best solution |
| `time_to_best` | seconds until the best solution was found |
| `total_time` | seconds the run took |
| `evaluations` | solutions decoded |
| `settings` | everything else that differs from the defaults, as `key=value` items separated by `;`. These are the parameters (as listed by `--list-params`), `priorities=on` and `target=VALUE`. Empty for the paper's settings. For example, `--no-local-search` gives `brkga.local_search=false`. |

`scripts/summarize_results.py` reads one or more of these files and compares them with the paper. It keeps runs with different settings apart.

## Schedule file (`--schedule FILE`)

One row per task of the best solution, in the order the decoder inserted the surgeries:

| Column | Meaning |
|---|---|
| `order` | position of the surgery in the decoding order (1 = first) |
| `surgery`, `task` | names from the instance |
| `room_type`, `room` | `bed`/`or`/`icu`/`ward` and the room name |
| `start`, `end` | minutes; `end − start` is the duration (cleaning time not included) |
| `blocking` | minutes the patient waited in the room after `end` |
| `surgeon` | surgeon of operating-room tasks |
| `equipment` | units used, `name#unit` separated by `;` (paper model only) |
| `held_room` | room held by the patient during the whole stay |

`scripts/plot_schedule.py FILE --output chart.png` draws it as a Gantt chart.
