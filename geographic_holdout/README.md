# Signed reversals in 100 Brazilian city councils

The forecast record covers the selection, the official baseline audit, the protocol, the anonymous ballots, the source records, the prediction and validation code, and the full set of forecasts. The forecasts were recorded before the perturbed reference replays for these municipalities. This is a private chronological record for a retrospective geographic test. The protocol specifies the primary and secondary endpoints and the sampling rule.

## Reproduce the result

The analysis was run on Linux with Python 3.12, NumPy 2.3.5, pandas 2.2.3 and a C++17 compiler. The figure also uses Matplotlib 3.10.8. Run these commands from this directory.

```sh
python3 src/seal.py
python3 post/reproduce.py
python3 post/figure_signed.py ../figures/Fig2_Signed_Windows.pdf
```

The first command verifies the SHA-256 digests for all 325 files in the original forecast record. The second checks the recorded winners, recomputes the continuous signed predictions, compares them with the archived forecasts, and runs the full statutory allocation from the supplied numerical ballots in a temporary directory. It compares every reference and scoring file by content. It also repeats the exact-rational audit and verifies the one-sided bound on every interval. The figure can be built directly from the archived results. Section S7 of the Supplemental Material defines the outcomes.

## Files

| File or directory | Contents |
| --- | --- |
| `PROTOCOL.md`, `protocol.sha256`, `forecast_seal.json` | Design, timing and original file digests |
| `selection.csv`, `audit.csv` | Rank in the state sampling frame, selected municipality, council seats and comparison with official winners |
| `sources/` | Official source URLs, archive versions, digests and Ananindeua reconciliation |
| `ballots/` | Candidate votes and local numerical identifiers, direct-party votes, legal lists, eligibility, tie order and official seats |
| `forecast/` | Signed intervals for each candidate and model, plus target-list stability radii |
| `reference/` | Signed statutory intervals, seven-increment replays, additional validation checks and integer transfers by municipality |
| `results/overall.csv`, `results/by_size.csv`, `results/by_city.csv` | Reversal detection, false alarms, misses, first-onset localization and signed overlap at each aggregation level |
| `results/candidate_scores.csv.gz`, `results/coarse_grid.csv.gz` | Candidate-level outcomes, signed window lengths and comparison with the earlier seven-point grid |
| `results/bootstrap.json`, `results/transfers.csv`, `results/checks_and_secondary.json`, `results/rational_audit.json` | State-cluster intervals, fixed-total transfers and absolute-seat checks |
| `results/seat_bound.json` | Post-score check of the analytical inequality against every interval, range of seat differences and rational check of the São Mateus example |
| `src/`, `post/` | Frozen computation and subsequent reproduction, audit and figure code |

The municipal code in a filename identifies the contest. Candidate and list indices are local to that contest. In the interval files, +1 means the target list wins more seats under concentration and −1 means it wins more under proportional distribution. Coordinates are measured in electoral quotas and lie between zero and one. Only positive-width intervals enter the score. A row in the transfer experiment is a pair of allocations from a single donor at the same transfer size.

To reconstruct the historical TSE inputs, use a working copy. Place the six 2024 ZIP archives listed in `sources/` at `../raw/`, run `python3 src/prepare.py` and apply `python3 src/restore_official_return.py` for the recorded Ananindeua source vintage. The latter uses two additional official publications and Poppler’s `pdftotext`. The archived numerical ballots support an offline reproduction of the scores.
