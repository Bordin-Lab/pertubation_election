"""Replay two equal-total ballots on the seven increments of the Brazilian test."""
from pathlib import Path
import ctypes as ct
import csv
import sys

import numpy as np


DOSES = (0.001, 0.003, 0.01, 0.03, 0.10, 0.30, 1.0)


def make_allocator(engine, party, lists, active, priority, seats, rule, unit):
    n = len(party)

    def elect(votes):
        elected = np.zeros(n, dtype='i4')
        computed_unit = ct.c_double()
        status = engine.abm_allocate(n, len(lists), seats, rule, party, active, lists,
                                     votes[:n], votes[n:], priority, elected, ct.byref(computed_unit))
        if status != 0 or computed_unit.value != unit or elected.sum() != seats:
            raise RuntimeError('Invalid seat count, electoral quota or allocation status')
        return elected

    return elect


def replay(path, engine, rule):
    with np.load(path) as ballot:
        raw = ballot['reference'].astype('f8')
        party = ballot['party'].astype('i4')
        lists = ballot['list_of_party'].astype('i4')
        active = ballot['active'].astype('i4')
        priority = ballot['tie_priority'].astype('f8')
        official = ballot['selected'].astype(bool)
        seats = int(ballot['seats'])
    n = len(party)
    unit = max(1, int(np.ceil(raw.sum() / seats - 0.5)))
    membership = lists[party]
    channels = np.r_[membership, lists]
    list_total = np.bincount(channels, weights=raw)
    nominal = np.bincount(party, weights=raw[:n], minlength=len(lists))
    targets = np.flatnonzero((active > 0) & ~official & (raw[:n] > 0))

    elect = make_allocator(engine, party, lists, active, priority, seats, rule, unit)

    np.testing.assert_array_equal(elect(raw), official)
    divergences = np.zeros((len(targets), len(DOSES)), dtype=bool)
    records = []
    for k, dose in enumerate(DOSES):
        d = dose * unit
        scale = raw.sum() / (raw.sum() + d)
        distributed = {}
        for t, i in enumerate(targets):
            g = membership[i]
            p = party[i]
            on_list = membership == g
            if g not in distributed:
                votes = raw.copy()
                votes[channels == g] *= 1 + d / list_total[g]
                votes *= scale
                totals = np.bincount(channels, weights=votes)
                distributed[g] = (int(elect(votes)[on_list].sum()), totals)
            seats_shared, totals = distributed[g]
            fraction = nominal[p] / (nominal[p] + raw[n + p])
            votes = raw.copy()
            votes[i] += d * fraction
            votes[n + p] += d * (1 - fraction)
            votes *= scale
            if np.max(np.abs(np.bincount(channels, weights=votes) - totals)) > 2e-7:
                raise ArithmeticError(f'Unmatched list totals for {path.name}')
            seats_one = int(elect(votes)[on_list].sum())
            divergences[t, k] = seats_one != seats_shared
            records.append((int(i), dose, seats_one, seats_shared))
    return len(targets), int(np.any(divergences, axis=1).sum()), divergences.sum(axis=0), records


def library(path):
    engine = ct.CDLL(str(Path(path).resolve()))
    index_array = np.ctypeslib.ndpointer(np.int32, flags='C_CONTIGUOUS')
    real_array = np.ctypeslib.ndpointer(np.float64, flags='C_CONTIGUOUS')
    engine.abm_allocate.argtypes = [ct.c_int] * 4 + [index_array] * 3 + [real_array] * 3 + [
        index_array, ct.POINTER(ct.c_double)]
    return engine


if __name__ == '__main__':
    ballots, engine_file, out = map(Path, sys.argv[1:4])
    engine = library(engine_file)
    results = []
    for path in sorted(ballots.glob('official_*.npz')):
        _, year_text, office = path.stem.split('_')
        year = int(year_text)
        rule = 0 if year <= 2014 else (1 if year == 2018 else 3)
        n, ever, by_dose, records = replay(path, engine, rule)
        row = [year, office, n, ever, *by_dose]
        results.append(row)
        print(*row, flush=True)
    with out.open('w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['year','office','targets','ever_different',*[f'x_{d:g}' for d in DOSES]])
        writer.writerows(results)
