District sensitivity in Brazilian legislative and municipal elections

Test samples
The data include state or district and federal deputies in 26 jurisdictions
outside Rio Grande do Sul in 2018 and the city councils of all 25 state
capitals outside Rio Grande do Sul in 2024. Public TSE archives are
identified by URL and SHA-256 under source_manifests/. The ballot files
replace candidates and lists with shuffled integers. baseline_audit.csv
checks the official elected identities and valid-vote totals before replay.

The 2018 and 2024 predictions were recorded locally before nonzero-dose
reference replays. PROTOCOL.md and the two JSON records give the test
design, timestamp and digests. The national_reference/ folder contains
the 2022 and 2026 inputs and previously archived numerical results. The 2026
comparison uses ballots already examined in earlier work. The ../national_onsets/ directory contains the original computation for the
detailed onset prediction in 2022 and 2026. Code under src/diagnostics.py and src/trace_cutoffs.py analyzes
the errors after the held-out predictions were compared.

Reproduce the district analysis on Linux
Requirements are Python 3.10 or later with NumPy, pandas and SciPy and a
C++17 compiler. Work from this district_analysis/ directory.

  mkdir -p work
  g++ -O3 -std=c++17 -shared -fPIC src/validate_doses.cpp -o work/reference.so
  python src/reference.py baseline 2018
  python src/reference.py baseline 2024
  python src/illustration_2026.py
  python src/district_prediction.py ballots/2018 results/heldout_predictions_2018.csv --audit baseline_audit.csv
  python src/district_prediction.py ballots/2024 results/heldout_predictions_2024.csv --audit baseline_audit.csv
  python src/district_prediction.py national_reference/data/2026 results/replication_predictions_2026.csv --exclude-rs
  python src/freeze.py national_reference/truth/2022
  python src/reference.py replay 2018
  python src/reference.py replay 2024
  python src/score.py --archive2026 national_reference/truth/2026
  python src/diagnostics.py --archive national_reference
  python src/trace_cutoffs.py

The original forecast record persists. To verify it before rerunning code
use:

  python src/check_record.py

Summary files
results/forecast_*.csv gives two estimates from the original ballot and
two constant comparators. results/observations_*.csv gives the observed
fractions in the reference replays. The ever column is the fraction of
initially unelected candidates with positive nominal votes whose list has
different seats in the two reallocations at least once on the primary grid.
Columns prefixed at_ give the pointwise fraction. results/district_scores.csv
joins predictions to the reference observations. results/score_summary.csv
gives unweighted district errors in percentage points and Spearman
correlations. Intervals resample states, keeping both offices together for
legislative elections. Results for each dose are in results/dose_scores.csv.

Supplemental Figure S7
The figure source can be rebuilt from the scores with:

  python src/plot_districts.py results/district_scores.csv ../figure_sources/FigS7_District_Response.tex

Raw returns
src/fetch_archives.py and src/prepare_ballots.py reconstruct the anonymous
ballots from TSE ZIP files. The numerical ballots are supplied, so routine
reproduction can use those files directly. If current TSE archive hashes
differ from the recorded source hashes, use the supplied anonymous ballots
for the exact reproduction.
