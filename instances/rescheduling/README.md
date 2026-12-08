# Rescheduling example (paper, Section "Surgery fixing and rescheduling")

These files reproduce the paper's example of how the input format supports rescheduling.

- `p070_initial` is the case-study instance p070, with 58 surgeries.
- `p070_rescheduled` is the same hospital after changes, with 44 surgeries:
  - 11 surgeries were cancelled;
  - 10 surgeries keep their planned schedule (the first ones to be performed). They are no longer in the list of surgeries. Instead, the rooms they use are unavailable during the fixed intervals: 10 beds, 3 operating rooms, 1 ICU and 2 recovery rooms have new availability data. The surgeons' availability lists are the same as in `p070_initial`, so the fixed surgeries do not block their surgeons;
  - 7 new surgeries were added.
- `changes.txt` lists the surgery records that were cancelled, fixed and added.

Solve it like any other instance:

```sh
bin/orsp -i instances/rescheduling/p070_rescheduled -t 60 -r 10 --legacy-decoder --schedule rescheduled.csv
python3 scripts/plot_schedule.py rescheduled.csv --output rescheduled.png
```

One of the added surgeries refers to surgeon `6765`, who is not declared in the file. `orsp` prints a warning and treats this surgeon as always available. The original program indexed its surgeon table with −1 in this case (undefined behaviour).
