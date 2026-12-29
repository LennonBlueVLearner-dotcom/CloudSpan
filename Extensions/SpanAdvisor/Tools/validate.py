"""Cross-check every offered deck using CloudSpan's separate dense Python solver."""
from __future__ import annotations

import argparse
import csv
import json
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
DEFAULT_ROOT = HERE.parents[1]


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def examine(work):
    root, row = work
    if root not in sys.path:
        sys.path.insert(0, root)
    import check_solver as ref
    level, layout, mask = (int(row[k]) for k in ('stage', 'reference', 'mask'))
    count = ref.CASES[level][0]
    initial = {1: set(), 2: set(), 3: {120, 627}, 4: {120, 728, 2021, 2728, 121, 727}}
    # Provide an alternate material schedule as an input to the unchanged reference model.
    design = []
    read_csv = ref.read_csv
    for m in read_csv('Designs'):
        if int(m['stage']) != level:
            continue
        if m['material'] == 'brace':
            if not layout and int(m['member']) not in initial[level]:
                continue
        else:
            m['material'] = 'steel' if mask & (1 << int(m['joint_a'])) else 'timber'
        design.append(m)
    try:
        ref.read_csv = lambda file: design if file == 'Designs' else read_csv(file)
        bridge = ref.Bridge(level)
    finally:
        ref.read_csv = read_csv
    require(bridge.cost == int(row['cost']), ('cost', row, bridge.cost))
    left = -count*200-100
    right = -left
    coarse, fine = max(bridge.rest.values()), max(bridge.rest.values())
    coarse_x, fine_x = None, None
    selected = int(row['critical'])
    critical_peak = bridge.rest[selected] if int(row['case']) == -1 else 0.
    changed = 0
    for x in range(left, right+1):
        ratios = bridge.evaluate(x)
        peak = max(ratios.values())
        if x % 10 == 0 and peak > coarse:
            coarse, coarse_x = peak, x
        if x == left+10*int(row['case']):
            critical_peak = ratios[selected]
        if peak > fine:
            fine, fine_x = peak, x
    delta = abs(coarse-float(row['peak']))
    critical_gap = abs(coarse-critical_peak)
    require(max(delta, critical_gap) < ref.TOLERANCE, ('ratio', row, coarse, critical_gap))
    require(int(row['pass']) == int(coarse <= 1.+1.e-8), ('verdict', row, coarse))
    changed = int((fine <= 1.+1.e-8) != (coarse <= 1.+1.e-8))
    return dict(stage=level, reference=layout, mask=mask, cost=bridge.cost, budget=int(row['budget']),
                rank=int(row['rank']), peak_10cm=coarse, peak_10cm_x=coarse_x, peak_1cm=fine,
                peak_1cm_x=fine_x, abs_delta=delta, critical_gap=critical_gap, changed=changed,
                fine_points=right-left+2)


def frontier(rows, key):
    valid = [r for r in rows if r[key] <= 1.+1.e-8 and r['cost'] <= r['budget']]
    best = float('inf')
    choices = []
    for r in sorted(valid, key=lambda s: (s['cost'], s[key], s['mask'])):
        if r[key] < best:
            best = r[key]
            choices.append(r['mask'])
    return choices


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--base', type=Path, default=DEFAULT_ROOT)
    p.add_argument('--input', type=Path, default=HERE / 'Results/Advice.csv')
    p.add_argument('--out', type=Path, default=HERE / 'Results')
    p.add_argument('--jobs', type=int, default=3)
    args = p.parse_args()
    solver_dir = str((args.base / 'Tools').resolve(strict=True))
    with args.input.open(encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    require(len(rows) == 928, 'Expected all four levels and both layouts.')
    with ProcessPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        out = []
        for checked in pool.map(examine, ((solver_dir, r) for r in rows), chunksize=2):
            out.append(checked)
            if len(out) % 100 == 0:
                print('verified', len(out), flush=True)
    groups = []
    worse = []
    transitions = 0
    for level, bays in enumerate([4, 6, 7, 8], start=1):
        for layout in [0, 1]:
            group = [r for r in out if (r['stage'], r['reference']) == (level, layout)]
            require({r['mask'] for r in group} == set(range(1 << bays)), 'Missing masks.')
            reported = [r['mask'] for r in sorted(group, key=lambda s: s['rank']) if r['rank'] >= 0]
            coarse_choices = frontier(group, 'peak_10cm')
            fine_choices = frontier(group, 'peak_1cm')
            require(coarse_choices == reported, ('frontier', level, layout, coarse_choices, reported))
            groups.append(dict(stage=level, reference=layout, choices=reported, refined=fine_choices))
            by_mask = {r['mask']: r for r in group}
            for r in group:
                for i in range(bays):
                    if r['mask'] & (1 << i):
                        continue
                    transitions += 1
                    other = by_mask[r['mask'] | (1 << i)]
                    inc = other['peak_1cm'] - r['peak_1cm']
                    if inc > 1.e-5:
                        worse.append(dict(stage=level, reference=layout, mask=r['mask'], add_bay=i+1,
                                          before=r['peak_1cm'], after=other['peak_1cm'], increase=inc,
                                          pass_to_fail=r['peak_1cm']<=1.<other['peak_1cm']))
    worse.sort(key=lambda r: r['increase'], reverse=True)
    stats = dict(masks=len(out), positions=sum(r['fine_points'] for r in out),
                 max_solver_delta=max(r['abs_delta'] for r in out), max_critical_gap=max(r['critical_gap'] for r in out),
                 max_grid_delta=max(r['peak_1cm']-r['peak_10cm'] for r in out),
                 verdict_changes=sum(r['changed'] for r in out),
                 changed_frontiers=sum(g['choices'] != g['refined'] for g in groups),
                 single_bay_upgrades=transitions, peak_increased=len(worse),
                 pass_to_fail=sum(r['pass_to_fail'] for r in worse),
                 biggest_increase=worse[:1], pass_to_fail_example=[r for r in worse if r['pass_to_fail']][:1],
                 groups=groups)
    args.out.mkdir(exist_ok=True, parents=True)
    (args.out / 'Independent.json').write_text(json.dumps(stats, indent=2)+'\n', encoding='utf-8')
    with (args.out / 'Refined.csv').open('w', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=list(out[0]))
        writer.writeheader()
        writer.writerows(out)
    print(json.dumps(stats, ensure_ascii=False))


if __name__ == '__main__':
    main()
