# Reproducing the electoral seat-allocation study

José Rafael Bordin, Universidade Federal de Pelotas.

The calculations are conditional reallocations of published ballots. The five election-analysis directories retain the numerical data, counting code and intermediate records for their respective experiments. Identifiers for candidates and parties in the analytical files are local to the ballot. The municipal forecast record is the original private, pre-recount record. A separate article-source archive contains the manuscript, supplement and publication figures.

## Experiments

| Directory | Ballots and calculation | Entry point |
| --- | --- | --- |
| brazil_recounts | Both RS legislatures in six election years. First entries, rank and list margins, paired historical recounts, and the São Paulo illustration | README.txt |
| national_onsets | 2022 and 2026 state/district and federal legislatures across Brazil. The 2026 candidate-level test excludes RS | README.md |
| district_analysis | 2018 legislative districts, 2024 capitals, and 2026 district-level replication. Includes the original-total transfers in São Paulo and Pernambuco | README.txt |
| geographic_holdout | 100 noncapital councils. Frozen predictions, exact-interval reference, integer transfers, error summaries, and rational-arithmetic checks | README.md |
| international_recounts | Chile 2021 and Estonia 2023. Original returns, party seats, winner substitutions and national compensation | README.md |

Each directory contains the source links, recording dates or provenance records needed for that experiment. The included numerical inputs reproduce the reported ballot vintages offline. Source importers are available for the national, council and international analyses. If the electoral authorities revise a return, its download can differ from the preserved snapshot.

## Run the principal checks

Use Python 3.12 with NumPy, pandas and a C++17 compiler. The original numerical environment used NumPy 2.3.5 and pandas 2.2.3. Some district summaries need SciPy. Figure regeneration additionally uses Matplotlib or PGFPlots. The experiment-specific instructions give exact commands.

Run the following from the archive root.

```sh
python geographic_holdout/post/reproduce.py
python international_recounts/analysis/reproduce.py
```

The municipal command compares the 200 forecast files, 400 reference files and ten score and audit files by numerical content. It also checks the 325-file forecast seal. The international command rebuilds and compares all 32 result files. For RS, compile the shared allocation library as shown in brazil_recounts/README.txt and run first_entries.py and paired_history.py. The independent reallocation must reproduce the published winners before it evaluates perturbations.

For the conditional national predictions and statutory seat counts, follow national_onsets/README.md. For the two fixed-total illustrations, first compile district_analysis/src/validate_doses.cpp into district_analysis/work/reference.so as described in district_analysis/README.txt and then run its src/illustration_2026.py. The recorded transfers change the São Paulo delegation from six seats to seven and leave the Pernambuco delegation at one.

## Figures and tabulations

From the archive root, regenerate the source tables and plots as follows.

```sh
python publication/prepare_figure_data.py --archive . --output publication/figure_sources
python publication/figure_sources/plot_brazil.py
python publication/figure_sources/plot_windows.py
```

The first command aggregates the signed interval endpoints and the reversal-onset errors from the sealed municipal study. It also writes municipal_error_clusters.csv by joining the target-level scores to ballot-local list identifiers. The graph by municipal size uses observed counts for each of the four sampled ranks, as preserved in by_size.csv. The other six figures include editable vector sources with numerical coordinates in publication/figure_sources. The original experimental directories retain their internal figure names and protocols. The basename and figure numbering used in the full research article are given below.

| Article item | Data or figure basename |
| --- | --- |
| Figure 1 | rs_entry_sao_paulo |
| Figure 2 | national_onsets |
| Figure 3 | municipal_windows |
| Figure 4 | municipal_size_errors |
| Figure 5 | international_comparison |
| Figures S1–S4 | district_response, national_map, chile_members, estonia_intervals |
| Table 1 | brazil_recounts/rs_historical_margins.csv |
| Table 2 | district_analysis/results/score_summary.csv |
| Table 3 | geographic_holdout/results/overall.csv |
| Table 4 | geographic_holdout/results/transfers.csv and checks_and_secondary.json |

The file publication/article_dois.csv lists the DOI and matched Crossref title for the 42 scholarly journal articles cited in the accompanying manuscript. Election returns, regulations and official reports have source URLs in the manuscript bibliography. MANIFEST.sha256 records the byte digest of each supplied file except the manifest itself. Verify it from the extracted archive root with `sha256sum -c MANIFEST.sha256`.
