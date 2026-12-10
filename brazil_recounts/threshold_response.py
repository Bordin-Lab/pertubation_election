"""Entry thresholds and allocation changes for one-candidate interventions."""
from dataclasses import dataclass

import numpy as np


@dataclass(frozen=True)
class EntryScan:
    selected: np.ndarray
    threshold: np.ndarray
    coarse_threshold: np.ndarray
    seat_change: np.ndarray
    coarse_seat_change: np.ndarray
    all_list_counts_equal: np.ndarray
    rank_threshold: np.ndarray
    rank_at_entry: np.ndarray
    baseline_list_seats: np.ndarray
    nominal: np.ndarray


def shifted_ballot(ballot, nominal_count, candidate, party_index, legend_ratio, factor_minus_one):
    """Apply the shift to nominal support and the associated direct votes."""
    amount = ballot[candidate] * factor_minus_one
    direct_increment = amount * legend_ratio
    shifted = ballot.copy()
    shifted[candidate] += amount
    shifted[nominal_count + party_index] += direct_increment
    mass = ballot.sum()
    shifted *= mass / (mass + amount + direct_increment)
    return shifted


def scan_entries(features, ballot, allocate, *, step=0.02, upper=6.0, coarse_step=0.1,
                 couple_direct_votes=True):
    """Record first selections on two nested grids for the same legal operator."""
    ballot = np.asarray(ballot, dtype=float)
    if ballot.shape != (features.n + features.p,) or np.any(ballot < 0):
        raise ValueError("Expected a nonnegative vector of nominal and direct votes")
    stride = int(round(coarse_step / step))
    if stride < 1 or not np.isclose(stride * step, coarse_step):
        raise ValueError("The coarse grid must be nested in the fine grid")
    levels = np.arange(round(upper / step) + 1, dtype=float) * step
    if not np.isclose(levels[-1], upper):
        raise ValueError("The upper endpoint must belong to the grid")

    group = features.list_of_party[features.party]
    list_count = int(features.list_of_party.max()) + 1
    nominal = ballot[:features.n].copy()
    active = features.active.astype(bool)
    party_nominal = np.bincount(features.party, weights=nominal, minlength=features.p)
    ratios = np.divide(ballot[features.n:], party_nominal,
                       out=np.zeros(features.p), where=party_nominal > 0)
    if not couple_direct_votes:
        ratios.fill(0.0)
    base, quotient = allocate(features, ballot)
    selected = base.astype(bool)
    list_seats = np.bincount(group, weights=base, minlength=list_count).astype(int)
    own_base_seats = list_seats[group]
    threshold = np.full(features.n, np.inf)
    coarse_threshold = threshold.copy()
    rank_threshold = threshold.copy()
    threshold[selected] = 0.0
    coarse_threshold[selected] = 0.0
    seat_change = np.zeros(features.n, dtype=int)
    coarse_change = seat_change.copy()
    counts_equal = np.zeros(features.n, dtype=bool)
    rank_at_entry = np.zeros(features.n, dtype=int)
    minimum_selected = {g: nominal[selected & (group == g)].min()
                        for g in np.flatnonzero(list_seats)}
    increments = np.expm1(levels)

    for i in np.flatnonzero(active & ~selected & (nominal > 0)):
        g = group[i]
        p = features.party[i]
        if own_base_seats[i] > 0:
            limit = minimum_selected[g]
            rank_threshold[i] = max(0.0, np.log(limit / nominal[i])) if limit > 0 else 0.0
        for index in range(1, len(levels)):
            coarse_point = index % stride == 0
            if np.isfinite(threshold[i]) and not coarse_point:
                continue
            shifted = shifted_ballot(ballot, features.n, i, p, ratios[p], increments[index])
            elected, shifted_quotient = allocate(features, shifted)
            if shifted_quotient != quotient:
                raise AssertionError("A mass-conserving intervention changed the quotient")
            if not elected[i]:
                continue
            counts = np.bincount(group, weights=elected, minlength=list_count).astype(int)
            change = counts[g] - list_seats[g]
            if not np.isfinite(threshold[i]):
                threshold[i] = levels[index]
                seat_change[i] = change
                counts_equal[i] = np.array_equal(counts, list_seats)
                local = np.flatnonzero(active & (group == g))
                order = np.lexsort((local, -features.ages[local], -shifted[local]))
                rank_at_entry[i] = 1 + np.flatnonzero(local[order] == i)[0]
            if coarse_point:
                coarse_threshold[i] = levels[index]
                coarse_change[i] = change
                break

    return EntryScan(selected, threshold, coarse_threshold, seat_change, coarse_change,
                     counts_equal, rank_threshold, rank_at_entry, own_base_seats, nominal)


def summarize(scan, population, *, step=0.02):
    """Summarize deterministic thresholds without releasing candidate records."""
    sample = population & ~scan.selected
    reached = sample & np.isfinite(scan.threshold)
    reached_coarse = sample & np.isfinite(scan.coarse_threshold)
    fixed = reached & (scan.seat_change == 0)
    gain = reached & (scan.seat_change > 0)
    loss = reached & (scan.seat_change < 0)
    finite_rank = reached & np.isfinite(scan.rank_threshold)
    # This comparison asks whether the candidate's entry rank would fit in
    # the baseline list allocation, irrespective of any eligibility floor.
    needs_more_seats = reached & (scan.rank_at_entry > scan.baseline_list_seats)
    rank_delayed = finite_rank & (scan.threshold > scan.rank_threshold + step + 1e-9)
    rank_early = finite_rank & (scan.threshold < scan.rank_threshold - 1e-9)
    aligned = finite_rank & ~rank_delayed & ~rank_early
    entrants = scan.threshold[reached]
    paired = reached & reached_coarse
    quantiles = np.quantile(entrants, [.25, .5, .75]).tolist() if entrants.size else None
    return {
        "at_risk": int(sample.sum()),
        "zero_nominal": int((sample & (scan.nominal == 0)).sum()),
        "entered": int(reached.sum()),
        "unreached": int((sample & ~reached).sum()),
        "fixed_own_list": int(fixed.sum()),
        "expanded_own_list": int(gain.sum()),
        "contracted_own_list": int(loss.sum()),
        "all_list_counts_fixed": int((reached & scan.all_list_counts_equal).sum()),
        "entry_rank_requires_more_seats": int(needs_more_seats.sum()),
        "entry_in_unrepresented_list": int((reached & (scan.baseline_list_seats == 0)).sum()),
        "rank_boundary_aligned": int(aligned.sum()),
        "rank_boundary_delayed": int(rank_delayed.sum()),
        "rank_boundary_early": int(rank_early.sum()),
        "entry_quartiles": quantiles,
        "coarse_entered": int(reached_coarse.sum()),
        "coarse_fixed_own_list": int((reached_coarse & (scan.coarse_seat_change == 0)).sum()),
        "coarse_expanded_own_list": int((reached_coarse & (scan.coarse_seat_change > 0)).sum()),
        "different_entry_mechanism": int((paired & (np.sign(scan.seat_change) !=
                                                     np.sign(scan.coarse_seat_change))).sum()),
        "median_coarse_minus_fine": float(np.median(scan.coarse_threshold[paired] - scan.threshold[paired]))
                                   if np.any(paired) else None,
    }
