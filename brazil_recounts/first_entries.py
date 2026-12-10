"""Recompute the first-entry points in Figure 1(a) with the original field scan."""
from pathlib import Path
from types import SimpleNamespace
import csv
import sys
import numpy as np
from paired_history import library, make_allocator
from threshold_response import scan_entries


base = Path(__file__).resolve().parent
engine = library(sys.argv[1])
with (base / 'rs_historical_margins.csv').open() as f:
    expected = {int(row['year']): row for row in csv.DictReader(f)}
for path in sorted((base / 'ballots').glob('official_*.npz')):
    _, year, office = path.stem.split('_')
    year = int(year)
    with np.load(path) as z:
        party = z['party'].astype('i4')
        lists = z['list_of_party'].astype('i4')
        active = z['active'].astype('i4')
        priority = z['tie_priority'].astype('f8')
        raw = z['reference'].astype('f8')
        selected = z['selected'].astype(bool)
        seats = int(z['seats'])
    rule = 0 if year <= 2014 else (1 if year == 2018 else (2 if year == 2022 else 3))
    quota = max(1, int(np.ceil(raw.sum() / seats - .5)))
    elect = make_allocator(engine, party, lists, active, priority, seats, rule, quota)
    np.testing.assert_array_equal(elect(raw), selected)
    features = SimpleNamespace(party=party, list_of_party=lists, active=active, ages=priority,
                               n=len(party), p=len(lists))
    def allocate(_, votes):
        return elect(votes), quota
    scan = scan_entries(features, raw, allocate, upper=6.0)
    entrants = (active != 0) & ~selected & np.isfinite(scan.threshold)
    expanded = entrants & (scan.seat_change > 0)
    assert entrants.sum() == int(expected[year]['entered_' + office])
    assert expanded.sum() == int(expected[year]['expanded_own_list_' + office])
    print(year, office, int(expanded.sum()), int(entrants.sum()), flush=True)
