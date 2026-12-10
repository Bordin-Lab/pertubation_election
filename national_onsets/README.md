# Predicting when equal list votes yield different seat counts

José Rafael Bordin, Universidade Federal de Pelotas

## Files

The separate earlier national archive is the source of the anonymized 2022 ballots and the fixed-standings benchmark. Each of the 108 NPZ files identifies candidates, parties and lists by contest-local integers.

`PROTOCOL.md` records the primary prediction and scoring choices before computing the 2026 perturbation outcomes. `method.sha256` identifies that protocol and the frozen implementation. `results/holdout_prediction_hashes.json` identifies the original prediction files written before the 2026 statutory replays. This is a local analysis record. The finer dose grid and rival-category diagnosis were secondary checks defined after the primary results.

## Mechanism

The individual and collective perturbations conserve the total ballot and leave every list with the same total on both paths. The outcome to be predicted is the inequality of the target list's two seat counts. The prediction reads only the initial votes, roster, legal list membership, seat count and institutional rule. Perturbed vote totals, elected labels and replayed outcomes are unavailable to the prediction function. Direct-party coupling is the measured initial party-specific direct-to-nominal ratio. There are no fitted coefficients.

The fixed-standings method (`frozen`) and the moving-target method (`moving`) use the same target eligibility counts. The moving-target model permits advancement through a precomputed sequence of baseline rival marginal averages, with a separate sequence if the restricted stage is exhausted. The identity control (`identity`) also updates the competitors using their shared deterministic normalization. It is an independent algebraic implementation of the full seat-count calculation, not evidence of a statistical prediction's external accuracy. Floating-point equality tolerances are used only for ties and institutional boundaries. The primary outcome checks whether the two seat counts differ. The stricter `erroneous_seat_pairs` column flags an error in either absolute number, even when their equality or inequality is correctly predicted.

## Reproduce

Use Python 3.12, NumPy 2.3.5, pandas 2.2.3 and a C++17 compiler available as `g++`. Run from this directory. The commands overwrite the corresponding derived outputs. The validator compiles its own shared library. The predictor has no access to the validator and can run before any ground truth exists.

```sh
python -m pip install numpy==2.3.5 pandas==2.2.3
python analysis/predict.py 2022
python analysis/truth.py 2022
python analysis/predict.py 2026
python analysis/truth.py 2026
python analysis/score.py
python analysis/refine.py
python analysis/diagnose.py
```

`score.py` reproduces the archived baseline in all 378 district–office–dose cells in 2022, checks both predicted seat counts for the identity control, and checks the certificate for the approximation. The 52 previously unexamined contests outside Rio Grande do Sul in 2026 form the primary holdout. Rio Grande do Sul appears separately because its 2026 ballots had been analyzed before this work. Both primary data files at each dose are matched by contest-local candidate index. Compare decompressed rows across reruns, as gzip headers can carry a new creation time. For the secondary check, `refine.py` computes predictions and replay outcomes on all 64 doses, then writes per-contest scores and candidate-level first-detection data.

## Read the outputs

| Path | Contents |
| --- | --- |
| `predictions/{2022,2026}/` | Pre-replay predictions for each active candidate with positive votes, including original winners. Columns compare individual and collective seats, decisive ties, the rival-stability certificate and the two target floor counts |
| `truth/{2022,2026}/` | Independently replayed individual and collective seat counts for the positive-weight, initially unelected cohort |
| `results/ballot_audit_*.csv` | Valid votes, seats, candidacies, cohort sizes and overlap with the TSE recorded winners |
| `results/pooled_scores.csv` | Confusion counts, precision, sensitivity and error in the two absolute seat counts at the seven original doses. `split` is divergence between pathways. `frozen_error` is failure of the original comparator, predicted where the two approximations disagree |
| `results/first_sampled_dose.csv` | First detected divergence and first detected comparator error, with early, late, missed and false onsets |
| `results/contest_scores.csv`, `equal_contest_scores.csv` | Per-contest rates and errors averaged equally over contests |
| `results/rival_certificate.csv` | Candidate–dose pairs for which the unchanged rival floor counts, list gates and list quotients guarantee the approximation matches the reference |
| `results/refined_doses.csv`, `refined_contests.csv`, `refined_onset.csv`, `refined_first_per_candidate.csv.gz` | Secondary 64-dose grid. A blank onset means no event was detected at the sampled doses up to one quotient |
| `results/rival_diagnosis.csv` | Post hoc mechanism check on each erroneous candidate–dose pair in the primary holdout. One set of rival quantities is updated at a time |
| `data/{2022,2026}/source_archives.json` | Official TSE URLs, archive digests, byte lengths and HTTP version at download |
| `data/2026/amapa_report.json` | District report used to recover the two missing Amapá legislative ballots, with its ZIP and PDF digests |

All rates enumerate deterministic counterfactuals for the included candidates. Onset means first detection on the stated grid. A divergence may disappear and reappear as the dose increases, and first crossings between grid points can escape detection.

## Reconstruct the 2026 numeric inputs

The TSE national archives were generated on 20 November 2026. The active roster includes candidacies with a totalization status beginning with *deferido* in `consulta_cand_complementar` or with positive valid nominal votes. Federation membership and direct-party vote channels are preserved. To rebuild into a separate directory, run

```sh
python analysis/fetch_national.py raw2026
python analysis/build_external.py raw2026 rebuilt_2026 --national --workers 4
python analysis/build_amapa.py raw2026 rebuilt_2026
```

The national nominal vote member for Amapá in the saved vintage lacked legislative candidate returns and the registry had no legislative winner flags. The official October district report gives valid nominal votes, direct-party votes (including converted votes), elected flags and valid totals. Its Annex IX is joined to registration by office and ballot number; legal names disambiguate a handful of duplicated ballot numbers inside the importer. The extracted data are anonymous. The code verifies Annex V totals for each party, Annex VI office totals, and the Annex XII elected list; the full allocator independently recovers all 32 recorded winners. The report importer requires Poppler's `pdftotext`. Later TSE archive updates may differ from the versions in the manifests. Replays from the provided numeric inputs require no network access.

The Letter and Supplemental Material in the parent directory describe these experiments.
