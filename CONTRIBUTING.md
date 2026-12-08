# Contributing

Thank you for your interest. Bug reports, questions, new instances, new decoders and improvements are all welcome.

## Reporting a problem

Open an issue with:

- the command you ran, including the seed;
- the output;
- your system and compiler (`g++ --version`).

For a wrong or infeasible schedule, add `--validate --schedule out.csv` and attach `out.csv`.

## Making a change

1. Build and run the tests before and after your change:

   ```sh
   make test                 # release build
   make test MODE=sanitize   # AddressSanitizer + UBSan; please run it for changes in include/ or src/
   ```

2. Keep the build free of warnings. The Makefile enables `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` and more.
3. Format the sources with `make format`, which needs clang-format and uses `.clang-format`.
4. Add or update tests in `tests/`. Each `TEST_CASE` should be fast: the whole release suite runs in a few seconds.
5. Document every new function in its header: what it does, its parameters and its return value. Explain in comments *why* the code does something when it is not obvious, for example when it follows the paper rather than an original program.

## Changes that affect results

If a change alters the decoder or a metaheuristic, it changes the numbers others will compare with the paper.

- Keep `--legacy-decoder` bit-for-bit identical to the original case-study decoder: `decoder_matches_original_case_study_decoder` must still pass.
- Run a short comparison before and after the change, for example `RUNS=5 scripts/run_experiments.sh experiments/smoke.csv brkga-ql`, and report it in the pull request.
- Record the change in `CHANGELOG.md`.

## Code layout

Headers, with their documentation, are in `include/<layer>/`, and the code is in `src/<layer>/`. Include headers by their path under `include/`, for example `#include "problem/Instance.h"`.

The `rko` layer must stay independent of the scheduling problem: it only sees `rko::Decoder`. To solve another problem, add a decoder rather than changing the framework; see `tests/TestRko.cpp` for a minimal example.
