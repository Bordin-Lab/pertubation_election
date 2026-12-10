"""Reproduce the federal seat counts and threshold crossings in Figure 1(b)."""
from pathlib import Path
from fractions import Fraction
import json
import sys
import numpy as np
from paired_history import library, replay


base = Path(__file__).resolve().parent
path = base / 'ballots/SP_2026_federal.npz'
expected = json.loads((base / 'sao_paulo_example.json').read_text())
_, _, _, records = replay(path, library(sys.argv[1]), 3)
early = [i for i, x, one, spread in records if x == .003 and one != spread]
assert len(early) == 1
i = early[0]
with np.load(path) as z:
    raw = z['reference']
    parties = z['party']
    lists = z['list_of_party']
    active = z['active'].astype(bool)
    seats = int(z['seats'])
nom = raw[:len(parties)]
direct = raw[len(parties):]
p = parties[i]
on_list = lists[parties] == lists[p]
A = int(nom[i])
T = int(raw.sum())
Q = max(1, int(np.ceil(T / seats - .5)))
U = int(nom[on_list].sum() + direct[lists == lists[p]].sum())
alpha = Fraction(int(nom[parties == p].sum()), int(nom[parties == p].sum() + direct[p]))
assert (A, T, Q, U) == (expected['A'], expected['T'], expected['Q'], expected['U'])
assert alpha == Fraction(expected['nominal_fraction'])
target_rows = sorted((x, one, spread) for j, x, one, spread in records if i == j)
for (x, one, spread), row in zip(target_rows, expected['rows'], strict=True):
    d = Q * x
    s = T / (T + d)
    one_votes = nom.copy()
    one_votes[i] += d * float(alpha)
    one_votes *= s
    shared_votes = nom * s
    shared_votes[on_list] *= 1 + d / U
    floor = Q / 5
    counts = [int(((v >= floor) & on_list & active).sum()) for v in (one_votes, shared_votes)]
    assert (x, one, spread) == (row['dose'], row['seats_i'], row['seats_c'])
    np.testing.assert_allclose([one_votes[i], shared_votes[i]], [row['votes_i'], row['votes_c']], atol=1e-7, rtol=0)
    assert counts == [row['eligible_i'], row['eligible_c']]
    print(x, one, spread, round(one_votes[i]), round(shared_votes[i]))
