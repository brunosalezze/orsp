# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/).

## [1.0.0] - unreleased

First public version. It merges three earlier code bases into one C++23 program:

- **ORSP-SantaCasa**: case-study instances, BRKGA-QL and the greedy insertion decoder;
- **ORSP-Australia**: literature instances of Burdett and Kozan (2018);
- **RKO_Cpp v1.0**: the Random-Key Optimizer framework, with SA, ILS, the clustering BRKGA and the local searches.

### Added

- One command-line program, `orsp`, for both instance families and all of the paper's methods: BRKGA-QL, BRKGA, SA and ILS.
- Run-time options for everything that was a compile-time switch: availability slots, priorities, threads and parameters. The legacy case-study model is available with `--legacy-decoder`.
- Equipment scheduling and room occupation during blocking (the paper's model).
- An independent schedule validator (`--validate`).
- Output files: CSV results per run, which record any settings that differ from the paper's, CSV schedules and Gantt charts (`scripts/plot_schedule.py`).
- Reproducible runs: per-thread random generators with explicit seeds, portable distributions, and an evaluation limit (`--max-evals`).
- Ablation options from the paper: `--shaking`, `--local-search`, `--no-local-search`.
- Experiment scenario files and scripts to repeat the paper's experiments and compare with its tables.
- Unit and integration tests (`make test`) and sanitizer builds. The tests compare the decoder with the original one on 2,000 key vectors, and check that it reproduces the 40 best solutions of the paper's case-study table.
- Business-hours options (`--business-hours`, `--business-start`, `--business-weeks`, `--business-after`, `--business-rooms`, `--no-business-hours`). They set the opening days and hours, the weekday and time of time 0, the number of weeks, what happens afterwards, and which room types follow business hours, in both instance families.
- `scripts/business_hours.py`, which writes the same business hours into instance files of both formats as availability slots (and, in the case study, can also restrict surgeons).
- Literature files can give a machine availability slots (`AVAILABILITY` records) and contain `#` comments. In both formats, a list with an even number of points closes the subject for good after its last slot.
- Documentation: README, the mapping from the paper to the code, formats, bugs fixed and performance.
- `scripts/install_clang.sh`, which installs the latest stable Clang on Debian and Ubuntu.
- Lower bounds (`--lower-bounds`, `include/problem/LowerBounds.h`): the paper's two relaxed models (held rooms, i.e. "Bed", and operating rooms), bounded in milliseconds with P‖Cmax and bin-packing bounds, plus bounds for every room type, surgeons, equipment and single surgeries. They use availability slots and business hours; with business hours, a held room also waits for the next time a patient can be admitted. `--write-lp` writes the relaxed models as MIPs in LP format, and `scripts/lower_bounds.py` tabulates the bounds of many instances, optionally solving the MIPs with Gurobi or HiGHS.

### Changed

- The data model is sized at run time; fixed arrays and buffers are gone.
- Headers are in `include/` and the implementation in `src/`, one folder per layer in each.
- The data structure for availability slots is shared by rooms, surgeons and equipment. The threshold for dropping short slots is computed per instance, and long lists are loaded on demand.
- Business hours are availability slots in both instance families, as the paper describes them. The reader turns the `BUSINESS_START` records of the original files into slots of the rooms they name (`include/problem/BusinessHours.h`), so the decoder has no business-hours code and is shared by every case. The original business-hours files are used unchanged. As in the program that produced the paper's results, the admission rooms follow business hours as well as the operating rooms; `--business-rooms or` gives the operating-rooms-only model of the paper's text.
- The stopping rule is checked after every evaluation, including inside local searches.
- Errors in input files are reported with file and line instead of `exit()`.

### Fixed

40 problems of the original programs. The 10 differences between the paper and the programs are resolved in favour of the paper, except where noted.

### Removed

- RKO v1.0 metaheuristics not used in the paper: GRASP, VNS, PSO, GA, LNS and multi-start. Also removed: the online Q-learning control of SA and ILS, which the paper does not use.
- Code that was never called, an empty local search, and a second decoder identical to the first.
- The built-in business-hours rule of the literature program, replaced by availability slots in the instance files.
- Stale binaries and object files kept next to the sources of the original programs. Build output now goes to `build/` and `bin/`.
