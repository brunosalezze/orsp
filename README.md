# ORSP: Random-Key Algorithms for Integrated Operating Room Scheduling

This repository holds the code, instances and experiment scripts of the paper

> Bruno Salezze Vieira, Eduardo Machado Silva and Antônio Augusto Chaves.
> *Random-Key Algorithms for Optimizing Integrated Operating Room Scheduling.*
> Manuscript submitted to Applied Soft Computing.

The program schedules a patient's whole stay together with the people and equipment it needs. A stay can include a pre-operative bed, an operating room (OR), the intensive care unit (ICU), post-surgery recovery and a ward. The schedule also assigns surgeons and surgical equipment, respects the availability slots (AS) of every resource and minimises the makespan. This is the *Integrated Operating Room Scheduling Problem* (IORSP).

Solutions are encoded as random keys, and a greedy insertion heuristic decodes them into schedules. Three Random-Key Optimizer (RKO) metaheuristics search the key space:

- **BRKGA-QL**: a biased random-key genetic algorithm whose parameters are controlled by Q-learning;
- **SA**: simulated annealing;
- **ILS**: iterated local search.

This single C++23 program replaces the three code bases used for the paper:

- ORSP-SantaCasa, the case-study program;
- ORSP-Australia, the program for the literature instances of Burdett and Kozan (2018);
- RKO_Cpp v1.0, the RKO framework.

It reproduces the decoder of the case-study program exactly, including the 40 best solutions of the paper's case-study table, and decodes 1.4 to 2.6 times faster. On the same computer and with the same time limits, it found better solutions than both original programs in every comparison we ran. Numbers are in [What changed](#what-changed-from-the-original-programs).

**Contents:**
[Quick start](#quick-start) ·
[Building](#building) ·
[Running](#running) ·
[Reproducing the paper](#reproducing-the-paper) ·
[Repository layout](#repository-layout) ·
[Testing](#testing) ·
[What changed](#what-changed-from-the-original-programs) ·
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

The program has no dependencies besides a C++23 compiler and GNU Make. The scripts need Python 3; plotting schedules also needs matplotlib.

| System | Install the tools | Build |
|---|---|---|
| Debian 13, Ubuntu 24.04 or newer | `sudo apt install g++ make` | `make` |
| Fedora 39 or newer | `sudo dnf install gcc-c++ make` | `make` |
| macOS (Xcode 16.3 or newer) | `xcode-select --install` | `make CXX=clang++` |
| macOS (older Xcode) | `brew install gcc` | `make CXX=g++-14` |
| Windows | use WSL (Ubuntu) and follow the Ubuntu line, or MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-gcc make` | `make` |

On Debian or Ubuntu, `scripts/install_clang.sh` installs the latest stable Clang from the LLVM project's repository (apt.llvm.org); build with it using `make CXX=clang++`.

The minimum compilers are GCC 13 or Clang 18 (the code uses `std::format` and `std::jthread`). Development and the measurements below used GCC 14.2 on Debian 13; other platforms are expected to work but were not tested by us.

Useful build options:

```sh
make -j8                 # compile in parallel
make NATIVE=1            # optimise for this CPU (-march=native); the binary may not run elsewhere
make MODE=debug          # debug build: bin/orsp-debug
make MODE=sanitize       # AddressSanitizer + UBSan build: bin/orsp-sanitize
make test                # build and run the unit tests (they run in a few seconds)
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
- `scripts/business_hours.py` writes the same slots into instance files, for use without these options.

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
bin/orsp -i instances/case-study/p070 -t 60 -r 15 --legacy-decoder -o results/p070.csv

# Simulated annealing on a literature instance with business hours; save and plot the schedule
bin/orsp -i instances/literature/business-hours/CASE_01.dat -m sa -t 120 --schedule case01.csv --validate
python3 scripts/plot_schedule.py case01.csv --output case01.png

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
- **Legacy model** (`--legacy-decoder`). Reproduces the decoder of the original case-study program, which computed the paper's case-study table. That program read the equipment data but never booked it, and it released a room as soon as the task ended, even when the patient stayed in it, blocked. Its schedules can therefore place two patients in one room at the same time. This decoder gives the same makespan as the original decoder on every key vector tested, and it reproduces the 40 best solutions of the paper's case-study table (see [Testing](#testing)).

The paper model adds constraints, so its optimal makespans can only be equal or longer. On p070, five 60-second runs of BRKGA-QL found 6.722 days at best with the paper model, and 6.615 with the legacy model. Use `--legacy-decoder` to compare with the paper's case-study table, and the default model for new work. The literature instances have no equipment, and their results in the paper were produced with RKO code that is not available. The default model follows the paper's description, so use it for them.

## Reproducing the paper

`scripts/run_experiments.sh` runs every instance of a scenario file with the paper's time limit and number of runs. `scripts/summarize_results.py` prints the results next to the paper's values (stored in [results/reference](results/reference)).

| Paper table | Command | CPU time |
|---|---|---|
| Literature, both tables, one method | `scripts/run_experiments.sh experiments/literature.csv sa` (also `ils`, `brkga-ql`) | 86 h per method |
| Case study, "With AS" | `TAG=legacy scripts/run_experiments.sh experiments/case_study.csv brkga-ql --legacy-decoder` | 10 h |
| Case study, "No AS" | `TAG=legacy-noas scripts/run_experiments.sh experiments/case_study.csv brkga-ql --legacy-decoder --no-availability` | 10 h |
| Lower bounds, literature (Appendix C) | `scripts/lower_bounds.py instances/literature/no-business-hours/*.dat` (add `--mip gurobi_cl` to also solve the relaxed models) | 1 s (MIPs: up to 1 h each) |
| Lower bounds, case study, "No AS" | `scripts/lower_bounds.py instances/case-study/p* -- --legacy-decoder --no-availability` | 1 s |
| Check that everything works | `RUNS=1 TIME_SCALE=0.1 scripts/run_experiments.sh experiments/smoke.csv brkga-ql` | 3 s |

Then summarise:

```sh
python3 scripts/summarize_results.py results/*.csv
```

The summary prints, for each instance, method, model and settings: best, average, standard deviation, BRPD and ARPD (percentage deviations from the best known value) and the average time to the best solution. Where the paper reports the same setting, its best and average values are printed alongside.

Practical notes:

- `JOBS=N` runs N instances at the same time. Each run uses one thread, so keep N at most the number of physical cores, or timings will not be comparable. `RUNS=N` and `TIME_SCALE=x` shorten a campaign.
- Time limits are wall-clock seconds per run. The paper's machine was a dual Intel Xeon Silver 4114 (2.2 GHz). A faster machine performs more evaluations in the same time and so tends to find slightly better solutions.
- The case-study results of the paper were produced with one thread and with BRKGA-QL's local-search phase switched off (LS = 0 in the original scenario files). Add `--no-local-search` to repeat exactly that setting. The default, with local search, is the algorithm the paper describes. In our tests it found better solutions than the published setting on p070, but worse ones on p233, the largest instance.
- The paper's RKO implementation, which produced the literature results, was built on RKO v1.0. RKO v1.0 runs each method with nine OpenMP threads that share the elite pool (see its README). Use `--threads 9` to mimic this, with fewer parallel jobs.
- Random seeds and machines differ from the paper's runs, so individual values differ. In our runs, this program's averages were below the paper's on p070, p078 and five of the six CASE_01 settings, but above them on p233. The original case-study program did not reach its published values on our computer either.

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
tests/             unit and integration tests (make test); tests/data: reference values
instances/         all instances: case study, literature (with and without business
                   hours) and the rescheduling example; see instances/README.md
config/paper.ini   all parameters with the paper's values
experiments/       scenario files (instances, time limits, runs) of the paper's experiments
scripts/           experiment runner, results summary, schedule plotting, business hours, lower bounds,
                   Clang installer
results/reference  the paper's result tables and the original program's raw results
results/benchmarks raw results of the performance comparison
results/lower_bounds lower bounds of every instance, next to the paper's
docs/              instance formats
```

The `rko` library knows nothing about scheduling. It sees a problem only through the `rko::Decoder` interface (`numKeys()` and `decode(keys)`), so you can solve another problem by writing a new decoder. The tests do this with a toy problem (`tests/TestRko.cpp`).

## Testing

```sh
make test                  # all tests, release build
make test MODE=sanitize    # all tests under AddressSanitizer and UBSan
make test TEST=decoder     # only tests whose name contains "decoder"
```

The 46 tests cover the following:

- **Availability slots.** They are checked against a line-by-line port of the original list code on thousands of random operations.
- **Instance readers.** Every instance file is read, and invalid files are rejected with a message.
- **Business hours.** The slots made from the `BUSINESS_START` records of the business-hours instances give the same makespans as the earlier built-in business-hours rule (1,200 reference values in `tests/data`). Other tests cover other hours, both formats, and the options. A schedule that needs a room after its last slot is rejected by the validator.
- **Decoder.** It matches the original case-study decoder exactly. The original, unmodified decoder was compiled to record the makespans of 50 random key vectors for each of the 20 case-study instances, with and without availability slots: 2,000 values in `tests/data`. The decoder also reproduces the makespans of the 40 best solutions of the paper's case-study table, which the original program stored. Every schedule of every decoder option is also checked by the independent validator.
- **Search components.** Shaking, blending, the four local searches, RVND, the elite pool, the random generator and the parameters are tested on a toy problem (`tests/TestRko.cpp`). For example, local searches never worsen a solution, and `config/paper.ini` matches the built-in defaults.
- **Metaheuristics.** Every method finds valid solutions, improves on random search, stops at its limits, and gives identical results for the same seed with an evaluation limit.
- **Lower bounds.** The bin-packing and P‖Cmax bounds on small cases, the paper's Bed bounds of the literature instances, and the LP models. Each bound is checked to stay below random decoded schedules of every instance and model, and below the 40 published best schedules.
- **Command line.** Option parsing and rejection of invalid options.

## What changed from the original programs

- **One program for both instance families and all methods.** Choices that were compile-time `#define`s (availability slots, priorities, number of threads, shrink threshold) are now command-line options. Fixed-size buffers and arrays (`char name[300]`, `NUM_EQUIPTYPES`) are now strings and containers sized at run time.
- **Reproducible parallel runs.** Each search thread owns its random generator and decoder. The original programs shared a global generator and global buffers between OpenMP threads, which is a data race.
- **Errors are reported, not fatal.** Data errors give messages with the file and line, where the originals called `exit()`, `getchar()` or read out of bounds. An undeclared surgeon, as in `instances/rescheduling/p070_rescheduled`, now produces a warning.
- **Business hours are availability slots.** The literature program built business hours into its decoder, as a special case with its own tests. It also applied them to the wrong tasks. Here, the reader turns them into availability slots of the rooms, so the decoder has no business-hours code and both instance families share it. The hours can be changed on the command line.
- **Lower bounds.** The paper's relaxed models were solved with Gurobi by code that is not in the original repositories. Here, `--lower-bounds` computes them in milliseconds with combinatorial bounds, which reproduce the paper's literature bounds on 20 of 24 instances. It adds bounds that use availability slots and business hours. `--write-lp` writes the exact models for a MIP solver.
- **Time limits are respected.** The stopping rule is checked after every evaluation, including inside local searches.
- **Bugs fixed.** This code fixes 40 problems found in the original programs. They include data races, undefined behaviour, and a decoder that lets two patients share a room, which happens in the published p233 schedule. It also resolves the 10 places where the paper and the programs disagree, in favour of the paper except where noted.
- **Performance.** On p070, five 60-second single-thread runs per program on the same CPU, with the legacy model (`--legacy-decoder`) and the paper's time limit, gave:

  | Program | Best | Mean | Std. dev. | Solutions decoded per second |
  |---|---|---|---|---|
  | Original case-study BRKGA-QL | 8.261 | 8.287 | 0.043 | 17,300 |
  | This code, BRKGA-QL without local search (as in the paper's runs) | 6.699 | 7.022 | 0.693 | 39,000 |
  | This code, BRKGA-QL as described in the paper | **6.615** | **6.696** | 0.047 | 40,100 |
  | Paper (15 runs of the original program) | 6.615 | 6.960 | — | — |

  On p233, the largest case-study instance, BRKGA-QL was better without its local-search phase.

## Contributing

Contributions are welcome; [CONTRIBUTING.md](CONTRIBUTING.md) explains how to build, test and submit changes. Please open an issue for bugs or questions.

## Citing

If you use this code or the instances, please cite the paper ([CITATION.cff](CITATION.cff)). For the literature instances, also cite:

> R. L. Burdett and E. Kozan (2018). An integrated approach for scheduling health care activities in a hospital. *European Journal of Operational Research* 264(2), 756–773.

## License

The code and the instances are released under the MIT License, the license of the three projects they come from; see [LICENSE](LICENSE). Parts of the code derive from ORSP-SantaCasa, ORSP-Australia (© 2021 Antonio Augusto Chaves) and RKO_Cpp v1.0 (© 2023 Antonio Augusto Chaves). The case-study and rescheduling instances come from ORSP-SantaCasa, and the literature instances from ORSP-Australia, which distributed them under the same license. The literature instances are those of Burdett and Kozan (2018); please cite their paper when you use them (see [Citing](#citing)).
