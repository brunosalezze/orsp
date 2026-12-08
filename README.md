# ORSP: Random-Key Algorithms for Integrated Operating Room Scheduling

This repository holds the code and instances of the paper

> Bruno Salezze Vieira, Eduardo Machado Silva and Antônio Augusto Chaves.
> *Random-Key Algorithms for Optimizing Integrated Operating Room Scheduling.*
> Manuscript submitted to Applied Soft Computing.

The program schedules a patient's whole stay together with the people and equipment it needs. A stay can include a pre-operative bed, an operating room (OR), the intensive care unit (ICU), post-surgery recovery and a ward. The schedule also assigns surgeons and surgical equipment, respects the availability slots (AS) of every resource and minimises the makespan. This is the *Integrated Operating Room Scheduling Problem* (IORSP).

Solutions are encoded as random keys, and a greedy insertion heuristic decodes them into schedules. Three Random-Key Optimizer (RKO) metaheuristics search the key space:

- **BRKGA-QL**: a biased random-key genetic algorithm whose parameters are controlled by Q-learning;
- **SA**: simulated annealing;
- **ILS**: iterated local search.

**Contents:**
[Quick start](#quick-start) ·
[Building](#building) ·
[Running](#running) ·
[Repository layout](#repository-layout) ·
[Citing](#citing) ·
[License](#license)

## Quick start

```sh
git clone <repository-url> orsp
cd orsp
make                                          # builds bin/orsp
bin/orsp -i instances/case-study/p070 -t 10   # one 10-second run of BRKGA-QL
```

```text
Instance  p070 (case study): 58 surgeries, 16 surgeons, rooms bed/or/icu/ward = 31/3/2/4, 10 equipment types (15 units)
Model     paper model, availability slots on, priorities off
Method    brkga-ql | 1 run(s) of 10 s | 1 thread(s) | seed 1
Run   1  makespan 6.8674 days (9889 min)  found at 9.5 s of 10.0 s  251260 evaluations  seed 1
Summary   p070 brkga-ql: best 6.8674  mean 6.8674  sd 0.0000 days  | mean time to best 9.5 s (1 run(s))
```

The numbers depend on the computer's speed, since the run stops after 10 seconds. For a run that does not, stop it after a number of evaluations instead: `--max-evals 250000 -t 1e9`.

The makespan is printed in days, as in the paper. `bin/orsp --help` lists every option.

## Building

The program has no dependencies besides a C++23 compiler and GNU Make.

| System | Install the tools | Build |
|---|---|---|
| Debian 13, Ubuntu 24.04 or newer | `sudo apt install g++ make` | `make` |
| Fedora 39 or newer | `sudo dnf install gcc-c++ make` | `make` |
| macOS (Xcode 16.3 or newer) | `xcode-select --install` | `make CXX=clang++` |
| macOS (older Xcode) | `brew install gcc` | `make CXX=g++-14` |
| Windows | use WSL (Ubuntu) and follow the Ubuntu line, or MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-gcc make` | `make` |

The minimum compilers are GCC 13 or Clang 18 (the code uses `std::format` and `std::jthread`). Development used GCC 14.2 on Debian 13; other platforms are expected to work but were not tested by us.

Useful build options:

```sh
make -j8                 # compile in parallel
make NATIVE=1            # optimise for this CPU (-march=native); the binary may not run elsewhere
make MODE=debug          # debug build: bin/orsp-debug
make MODE=sanitize       # AddressSanitizer + UBSan build: bin/orsp-sanitize
make install PREFIX=~/.local   # copy orsp to ~/.local/bin
make help                # all targets and variables
```

Release builds use `-O3` and compile without warnings under `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` and several more.

## Running

```text
bin/orsp --instance FILE [options]
```

The instance format is detected automatically. See [docs/instance-formats.md](docs/instance-formats.md) for the formats and for the CSV files the program writes.

| Instances | Folder | Paper |
|---|---|---|
| Case study (Santa Casa hospital), 20 instances | `instances/case-study/p070` … `p233` | Table "Case study instances heuristic results" |
| Literature (Burdett and Kozan, 2018), 24 instances without business hours | `instances/literature/no-business-hours/CASE_01.dat` … | Table "… without business hours" |
| Literature, the same 24 instances with business hours | `instances/literature/business-hours/CASE_01.dat` … | Table "… with business hours" |
| Rescheduling example (p070 after changes) | `instances/rescheduling/` | — |

Business hours are availability slots of rooms, like any other opening times, so one decoder serves every instance with or without them. The reader creates the slots:

- The literature business-hours files are the originals. Their `BUSINESS_START` records name the admission and surgery tasks of every patient. As in the program that produced the paper's results, the rooms of both follow business hours: Monday to Friday, 08:00–17:00, for 52 weeks. `--business-rooms or` restricts only the operating rooms, which is what the paper's text describes (Section 5.2).
- `--business-hours "mon-fri 08:00-17:00"` gives business hours to any instance, case study included.
- `--business-start`, `--business-weeks`, `--business-after` and `--business-rooms` change the other settings, and `--no-business-hours` ignores the records.

The most used options:

| Option | Meaning |
|---|---|
| `-m, --method NAME` | `brkga-ql` (default), `brkga` (fixed parameters), `sa`, `ils` |
| `-t, --time SECONDS` | time limit of each run (default 60) |
| `-r, --runs N` | independent runs; run *r* uses seed *s + r − 1* |
| `-s, --seed N` | base random seed (default 1) |
| `-j, --threads N` | cooperating search threads per run, sharing an elite pool (default 1) |
| `--max-evals N` | also stop after N decoded solutions: the run then does not depend on the computer's speed |
| `--target VALUE` | also stop when a makespan ≤ VALUE days is found (time-to-target plots) |
| `--legacy-decoder` | decode exactly like the original case-study program (see [Models](#models)) |
| `--no-availability` | ignore availability slots (the paper's "No AS" scenario) |
| `--lower-bounds` | print lower bounds on the makespan (the paper's relaxed models and others, in milliseconds) and exit; `--write-lp PREFIX` also writes the relaxed models for a MIP solver |
| `--business-hours "DAYS HH:MM-HH:MM"` | give business hours to the operating rooms of any instance, e.g. `"mon-sat 07:00-15:00"` (see `--help` for the other `--business-*` options) |
| `-o, --results FILE` | append one CSV row per run to FILE |
| `--schedule FILE` | write the best schedule as CSV |
| `--validate` | check each best schedule with an independent constraint checker |
| `-p, --param KEY=VALUE` | change one parameter; `--list-params` shows all of them with their values |
| `--params FILE` | read parameters from a file such as [config/paper.ini](config/paper.ini) |

Examples:

```sh
# 15 runs of BRKGA-QL on the smallest case-study instance with the paper's time limit
bin/orsp -i instances/case-study/p070 -t 60 -r 15 --legacy-decoder -o p070.csv

# Simulated annealing on a literature instance with business hours; save the schedule
bin/orsp -i instances/literature/business-hours/CASE_01.dat -m sa -t 120 --schedule case01.csv --validate

# A reproducible run (stops after one million decoded solutions) with a different cooling rate
bin/orsp -i instances/case-study/p070 -m sa --max-evals 1000000 -t 1e9 --param sa.alpha=0.97

# Ablation: BRKGA-QL without its local-search phase, or with only some shaking moves
bin/orsp -i instances/case-study/p070 --no-local-search
bin/orsp -i instances/case-study/p070 --shaking swap,mirror --local-search swap,farey
```

All parameters default to the paper's values (Section 5.1).

### Models

The decoder has two models, and choosing one matters when you compare results.

- **Paper model** (default). Implements the model described in the paper. Every task books one unit of each equipment type it needs. A room stays occupied while its patient waits there, blocked, for the next room.
- **Legacy model** (`--legacy-decoder`). Reproduces the decoder of the original case-study program, which computed the paper's case-study table. That program read the equipment data but never booked it, and it released a room as soon as the task ended, even when the patient stayed in it, blocked. Its schedules can therefore place two patients in one room at the same time. This decoder gives the same makespan as the original decoder on every key vector tested, and it reproduces the 40 best solutions of the paper's case-study table.

The paper model adds constraints, so its optimal makespans can only be equal or longer. On p070, five 60-second runs of BRKGA-QL found 6.722 days at best with the paper model, and 6.615 with the legacy model. Use `--legacy-decoder` to compare with the paper's case-study table, and the default model for new work. The literature instances have no equipment, and their results in the paper were produced with RKO code that is not available. The default model follows the paper's description, so use it for them.

## Repository layout

```text
include/           headers: every class and function, documented
src/               implementation, one folder per layer, as in include/:
  util/            random numbers, timing, text parsing
  problem/         IORSP model: instance data, file readers, availability slots,
                   business hours, greedy insertion decoder, independent schedule validator,
                   lower bounds
  rko/             problem-independent Random-Key Optimizer: solutions, parameters,
                   shared search state and elite pool, shaking, blending, local searches
  metaheuristics/  BRKGA-QL, SA and ILS, and the multi-threaded solver that runs them
  app/             command line, CSV reports, main()
instances/         all instances: case study, literature (with and without business
                   hours) and the rescheduling example; see instances/README.md
config/paper.ini   all parameters with the paper's values
docs/              instance formats
```

The `rko` library knows nothing about scheduling. It sees a problem only through the `rko::Decoder` interface (`numKeys()` and `decode(keys)`), so you can solve another problem by writing a new decoder.

## Contributing

Contributions are welcome; [CONTRIBUTING.md](CONTRIBUTING.md) explains how to build, test and submit changes. Please open an issue for bugs or questions.

## Citing

If you use this code or the instances, please cite the paper ([CITATION.cff](CITATION.cff)). For the literature instances, also cite:

> R. L. Burdett and E. Kozan (2018). An integrated approach for scheduling health care activities in a hospital. *European Journal of Operational Research* 264(2), 756–773.

## License

The code and the instances are released under the MIT License, the license of the three projects they come from; see [LICENSE](LICENSE). Parts of the code derive from ORSP-SantaCasa, ORSP-Australia (© 2021 Antonio Augusto Chaves) and RKO_Cpp v1.0 (© 2023 Antonio Augusto Chaves). The case-study and rescheduling instances come from ORSP-SantaCasa, and the literature instances from ORSP-Australia, which distributed them under the same license. The literature instances are those of Burdett and Kozan (2018); please cite their paper when you use them (see [Citing](#citing)).
