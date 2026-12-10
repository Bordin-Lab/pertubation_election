Replaying the Brazilian comparisons in Figure 1

The ballots contain anonymous numeric identifiers, valid nominal and
direct-party votes, list membership, eligibility, tie priorities and recorded
winners. Files prefixed official_ cover both Rio Grande do Sul offices from
2006 to 2026. SP_2026_federal is the 2026 federal ballot in São Paulo.
Relative paths below assume the current directory is brazil_recounts/.

Requirements are Python 3.10 or later, NumPy and a C++17 compiler. On Linux:

  g++ -O2 -std=c++17 -shared -fPIC allocation.cpp -o allocation.so
  python first_entries.py ./allocation.so
  python paired_history.py ballots ./allocation.so rs_paired_replay.csv
  cmp rs_paired_seats.csv rs_paired_replay.csv
  python sao_paulo.py ./allocation.so

first_entries.py reproduces Figure 1(a) using the original logarithmic
field scan with steps of 0.02 through 6. It prints each office, the number of
first entries that expanded the candidate's list relative to baseline, and
the total number of first entries. A zero-vote unelected candidate stays in
the field-scan denominator and cannot enter under this transformation.
rs_historical_margins.csv gives the first-entry counts and margin summaries.
The contributions are fractions of entrants, expressed as proportions.
rs_margin_refinement.csv reports the separate local refinement of entry
brackets archived with the original historical analysis.

paired_history.py compares concentration and proportional distribution at
seven equal gross increments of 0.001 to one quota. The output gives the
positive-vote cohort, the number ever affected on this grid and the numbers
with a difference at each increment. The 2022 field scan uses the original
remainder rule. The fixed-increment recount uses the judicially consolidated
final remainder round, consistent with the nationwide temporal test.
All scripts check the unperturbed election against the recorded winners.
For 2022 and 2026 the distributions of complete paired seven-increment seat
trajectories also matched the separate nationwide archive in manuscript
preparation.

sao_paulo.py locates the unique federal target in São Paulo with unequal list
seats at 0.003 quotas. It checks the seven paired allocations and the target's
nominal support against sao_paulo_example.json. Each output row gives the
increment, seats under concentration and distribution, and the target's
rounded nominal votes on those paths. The illustration was selected after
scoring the national test.

Data sources, counting rules and sample definitions are in the manuscripts.
