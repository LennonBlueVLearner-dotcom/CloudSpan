"""Cross-check CloudSpan's recorded game ratios without UE or third-party libraries.

This is a small reference for this game's levels only. Never use it for construction.
It integrates shape-function energy in world coordinates, inverts a dense matrix by
pivoted row reduction, and recovers sections from the B end using quadratic convex
hull bounds. No local stiffness matrices, skyline solve or cubic roots are shared.
"""
from __future__ import annotations
import argparse
from concurrent.futures import ProcessPoolExecutor
import csv
import json
from math import ceil, dist, hypot, sqrt
from pathlib import Path

DATA = Path(__file__).resolve().parents[1] / 'Results' / 'Data'
try:
    from math import sumprod
except ImportError:  # Python 3.10 and 3.11
    def sumprod(a, b):
        return sum(x * y for x, y in zip(a, b))

# Fictional parameters from the three game materials. Mass per metre, EA, EI,
# GJ, tension, compression, shear, bending and torsion limits.
SECTIONS = {
    'timber': (60, 85000, 4200, 1800, 150, 120, 70, 39, 28),
    'steel': (110, 240000, 14600, 7300, 360, 300, 150, 113, 90),
    'brace': (26, 125000, 730, 380, 190, 155, 52, 23, 16)
}
CASES = {1: (4, 2100, 0), 2: (6, 3000, 0), 3: (7, 3900, .14), 4: (8, 4700, .22)}
TOLERANCE = 2e-6   # positions in Joints.csv are rounded to 0.0001 cm
GL = ((.5 - sqrt(.15), 5/18), (.5, 4/9), (.5 + sqrt(.15), 5/18))


def ensure(condition, reason):
    if not condition:
        raise ValueError(reason)


def read_csv(file):
    with (DATA / (file + '.csv')).open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))


def dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def mul(u, v):
    return (u*v[0], u*v[1], u*v[2])


def plus(a, b):
    return (a[0]+b[0], a[1]+b[1], a[2]+b[2])


def lerp(a, b):
    return ((a[0]+b[0])*.5, (a[1]+b[1])*.5, (a[2]+b[2])*.5)


def normal(a, axis):
    return plus(a, mul(-dot(axis, a), axis))


def inverse(matrix):
    n = len(matrix)
    m = [r + [float(i == j) for j in range(n)] for i, r in enumerate(matrix)]
    for i in range(n):
        j = max(range(i, n), key=lambda k: abs(m[k][i]))
        m[i], m[j] = m[j], m[i]
        d = m[i][i]
        ensure(abs(d) > 1e-12, 'Singular game layout')
        pivot = m[i] = [x/d for x in m[i]]
        for k, row in enumerate(m):
            c = row[i]
            if i != k and c:
                m[k] = [x-c*y for x, y in zip(row, pivot)]
    return [row[n:] for row in m]


def shape(axis, length, t):
    # The interpolation geometry obeys u'(end)_transverse = rotation x axis.
    # Yield displacement vector, axial strain, curvature vector and twist per DOF.
    for side in (0, 1):
        for is_rotation in (False, True):
            for v in ((1.,0.,0.), (0.,1.,0.), (0.,0.,1.)):
                f = t if side == 0 else 1-t
                sign = 1-2*side
                strain = -sign * dot(v, axis) / length
                if is_rotation:
                    slope = mul(sign, cross(v, axis))
                    yield (mul(length*f*(1-f)**2, slope), 0., mul((6*f-4)/length, slope), strain)
                else:
                    perp = normal(v, axis)
                    x = mul((1-f)*dot(v, axis), axis)
                    u = plus(x, mul(1-3*f*f+2*f**3, perp))
                    yield (u, strain, mul((12*f-6)/length**2, perp), 0.)


def curve_max(a, b, c):
    """Bracket the norm maximum on a quadratic Bezier segment by subdivision."""
    lo = max(dot(a,a), dot(c,c))
    # Convexity of the norm bounds the whole curve by the control polygon.
    if dot(b,b) <= lo:
        return sqrt(lo)
    todo = [(a,b,c)]
    while todo:
        x, y, z = todo.pop()
        if dot(y,y) <= lo*(1+1e-11) + 1e-18:
            continue
        u, v = lerp(x,y), lerp(y,z)
        centre = lerp(u,v)
        lo = max(lo, dot(centre, centre))
        todo.extend([(x,u,centre), (centre,v,z)])
    return sqrt(lo)


class Rod:
    def __init__(self, spec, points, columns):
        self.key, start, end, material = spec
        self.kind = material
        a, b = points[start], points[end]
        self.length = length = dist(a,b)
        self.axis = n = tuple((y-x)/length for x,y in zip(a,b))
        self.dofs = [columns.get((j,c)) for j in [start, end] for c in range(6)]
        mass, ea, ei, gj, *self.limits = SECTIONS[material]
        self.weight = (0., 0., -.00981 * mass)
        self.force = [0.] * 12
        self.k = [[0.]*12 for _ in range(12)]
        for q, w in GL:
            functions = list(shape(n, length, q))
            for i, (u, ex, bend, twist) in enumerate(functions):
                self.force[i] += w * length * dot(u, self.weight)
                for j, (_, other, curve, torsion) in enumerate(functions):
                    self.k[i][j] += length*w*(ea*ex*other + ei*dot(bend,curve) + gj*twist*torsion)

    def ratio(self, motion, extra, point_forces):
        u = [motion[k] if k is not None else 0. for k in self.dofs]
        end = [sumprod(row,u) - self.force[j] - (extra[j] if extra else 0.)
               for j,row in enumerate(self.k[6:], 6)]
        n = self.axis
        tension, compression, shear, bending, torsion = self.limits
        moment = normal(end[3:], n)
        peak = abs(dot(end[3:], n))/torsion
        force = end[:3]
        prev = self.length
        # Sweep from B to A. At each point compare both sides of the force jump.
        for x, addition in point_forces:
            delta = prev - x
            midpoint_control = plus(moment, mul(.5*delta, cross(n, force)))
            accumulated = plus(force, mul(delta, self.weight))
            left_moment = plus(midpoint_control, mul(.5*delta, cross(n, accumulated)))
            peak = max(peak, curve_max(moment, midpoint_control, left_moment)/bending)
            for f in (force, accumulated):
                axial = dot(f, n)
                peak = max(peak, axial/tension, -axial/compression, hypot(*normal(f,n))/shear)
            force = plus(accumulated, addition)
            moment = left_moment
            prev = x
        return peak


class Bridge:
    def __init__(self, level, bare=False, variant=None):
        self.bays, self.kg, self.wind = CASES[level]
        self.start = -200*self.bays
        joints = [j for j in read_csv('Joints') if int(j['stage']) == level]
        points = {int(r['joint']):tuple(float(r[k])*.01 for k in ('x_cm','y_cm','z_cm')) for r in joints}
        fixed = {int(r['joint']) for r in joints if int(r['fixed'])}
        deck = range(self.bays)
        if bare:
            members = [(101*i+1, i, i+1, 'timber') for i in deck]
        else:
            members = [(int(m['member']), int(m['joint_a']), int(m['joint_b']), m['material'])
                       for m in read_csv('Designs') if int(m['stage']) == level]
        if variant is not None:
            ymul, lower, steel = variant
            points = {j:(x,y*ymul,z) for j,(x,y,z) in points.items()}
            if not lower:
                members = [m for m in members if (m[1],m[2]) not in [(20,21),(19+self.bays,20+self.bays)]]
            n = self.bays
            steel_set = [set(), {0,n-1}, {0,1,n-2,n-1}, {n//2-1,n//2}, set(range(1,n-1)), set(deck)][steel]
            members = [(i,a,b,'brace' if mat=='brace' else 'steel' if a in steel_set else 'timber')
                       for i,a,b,mat in members]
        free = sorted({j for m in members for j in m[1:3]} - fixed)
        columns = {(j,c):6*i+c for i,j in enumerate(free) for c in range(6)}
        self.rods = {m[0]:Rod(m,points,columns) for m in members}
        self.cost = sum(ceil(r.length/1.8) if r.kind=='brace' else 11 if r.kind=='steel' else 4
                        for r in self.rods.values())
        size = len(columns)
        global_k = [[0.]*size for _ in columns]
        self.self_load = [0.]*size
        for r in self.rods.values():
            for i, a in enumerate(r.dofs):
                if a is not None:
                    self.self_load[a] += r.force[i]
                    for j, b in enumerate(r.dofs):
                        if b is not None:
                            global_k[a][b] += r.k[i][j]
        self.flexibility = inverse(global_k)
        self.positions = range(self.start-430, -self.start+431, 10)
        self.rest = self.evaluate(None)

    def evaluate(self, centre, factor=1.):
        if centre is not None and abs(centre)>100-self.start:
            return self.rest
        rhs = self.self_load.copy()
        extra, point_forces = {}, {}
        if centre is not None:
            for offset, share in ((100,.42),(-100,.58)):
                x = centre + offset - self.start
                if x < 0 or x > 400*self.bays:
                    continue
                index = min(x//400, self.bays-1)
                key = 101*index+1
                rod = self.rods[key]
                force = mul(.00981*self.kg*share, (0.,factor*self.wind,-1.))
                alpha = (x-400*index)/400.
                if alpha in (0.,1.):
                    start = int(6*alpha)
                    for i in range(3):
                        d = rod.dofs[start+i]
                        if d is not None:
                            rhs[d] += force[i]
                else:
                    point_forces.setdefault(key,[]).append((alpha*rod.length, force))
                    local = extra.setdefault(key, [0.]*12)
                    for i, (u, *_) in enumerate(shape(rod.axis, rod.length, alpha)):
                        inc = dot(u, force)
                        local[i] += inc
                        d = rod.dofs[i]
                        if d is not None:
                            rhs[d] += inc
        motion = [sumprod(row,rhs) for row in self.flexibility]
        ratios = {}
        for key, r in self.rods.items():
            cuts = point_forces.get(key,[])
            cuts.append((0., (0.,0.,0.)))
            ratios[key] = r.ratio(motion, extra.get(key), cuts)
        return ratios


def check_route(level, bare):
    calc = Bridge(level, bare)
    records = read_csv('Route'+str(level))
    prefix = 'bare' if bare else 'braced'
    ensure(len(records)==len(calc.positions), 'Station count')
    expected_member_peaks = {int(r['member']):float(r['max_ratio']) for r in read_csv('Designs')
                             if int(r['stage'])==level} if not bare else {}
    peaks = {key:0. for key in calc.rods}
    first, top, diff, id_diff = None, 0., 0., 0.
    for x, row in zip(calc.positions, records):
        ensure(x==float(row['truck_x_cm']), 'Station coordinate')
        ratios = calc.evaluate(x)
        peak = max(ratios.values())
        for key, ratio in ratios.items():
            peaks[key] = max(peaks[key],ratio)
        top = max(top, peak)
        if first is None and peak > 1.+1e-8:
            first = x
        # Symmetric beams may tie, especially with CSV rounding. Test the gap to the reported id.
        id_diff = max(id_diff, peak - ratios[int(row[prefix+'_critical'])])
        diff = max(diff, abs(peak - float(row[prefix+'_ratio'])))
    member_diff = max((abs(peaks[k]-v) for k,v in expected_member_peaks.items()), default=0.)
    ensure(max(diff, member_diff, id_diff) < TOLERANCE, (level, bare, diff, member_diff, id_diff))
    crossing = next(r for r in read_csv('Crossings') if int(r['stage'])==level
                    and r['design']==('timber' if bare else 'reference'))
    expected = int(crossing['predicted_first'])
    ensure(first == (calc.positions[expected] if expected>=0 else None), 'First break')
    ensure(calc.cost==int(crossing['spent']), 'Plan cost')
    return dict(level=level, design=crossing['design'], count=len(records), member_peaks=len(expected_member_peaks),
                max_ratio_delta=diff, max_member_delta=member_diff, max_critical_gap=id_diff,
                first_over_cm=first, peak_10cm=top)


def finer_grid(args):
    level, bare = args
    bridge = Bridge(level,bare)
    count = 0
    first = None
    top = (0.,0)
    for x in range(bridge.positions[0], bridge.positions[-1]+1):
        peak = max(bridge.evaluate(x).values())
        if first is None and peak > 1.+1e-8:
            first = x
        if peak > top[0]:
            top = (peak,x)
        count += 1
    return dict(fine_count=count, peak_1cm=top[0], peak_1cm_x=top[1], first_over_1cm=first)


def variants(args):
    level, y, lower, steel, refine = args
    calc = Bridge(level, variant=(y,lower,steel))
    records = [r for r in read_csv('Sensitivity'+str(level)) if float(r['y'])==y
               and int(r['lower'])==lower and int(r['steel'])==steel]
    ensure(len(records)==5, (args,'five wind settings required'))
    worst = []
    for record in records:
        check_id = int(record['critical'])
        factor = float(record['wind'])
        peak, beam = 0., 0.
        for x in calc.positions:
            ratios = calc.evaluate(x, factor)
            peak = max(peak, max(ratios.values()))
            beam = max(beam, ratios[check_id])
        reported = float(record['peak'])
        ensure(calc.cost==int(record['cost']), (args, 'price', calc.cost, record['cost']))
        ensure(abs(peak-reported)<TOLERANCE and peak-beam<TOLERANCE, (args, factor, peak, beam, reported))
        ensure((peak>1.+1e-8)==(reported>1.), 'Changed outcome')
        fine = peak
        xf = None
        if refine:
            for x in range(calc.positions[0], calc.positions[-1]+1):
                if x%10==0 or abs(x)>100-calc.start:
                    continue
                value = max(calc.evaluate(x, factor).values())
                if value>fine:
                    fine, xf = value, x
        worst.append((abs(peak-reported),peak-beam,record,peak,fine,xf))
    return (level,len(worst),max(d[0] for d in worst),max(d[1] for d in worst),worst)


def write_variants(out, target):
    entries = []
    for level, _, _, _, samples in out:
        for _, _, old, coarse, fine, xf in samples:
            entries.append(dict(level=level, wind=old['wind'], y=old['y'], lower=old['lower'], steel=old['steel'],
                                cost=old['cost'], reported=old['peak'], grid_10cm=round(coarse,10),
                                grid_1cm=round(fine,10), gain_pp=round(100*(fine-coarse),7),
                                new_top_cm=xf, changed=int((coarse>1.+1e-8)!=(fine>1.+1e-8))))
    if target:
        with target.with_name('FineVariants.csv').open('w', encoding='utf-8',newline='') as f:
            w = csv.DictWriter(f,fieldnames=list(entries[0]))
            w.writeheader()
            w.writerows(entries)
    return dict(count=len(entries), max_change_pp=max(row['gain_pp'] for row in entries),
                changed=sum(row['changed'] for row in entries))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--full', action='store_true', help='Also repeat all 480 variants and refine the grid to 1 cm')
    ap.add_argument('--jobs', type=int, default=2, choices=range(1,9))
    ap.add_argument('--refine', action='store_true', help='Also refine all variants to 1 cm (implies --full)')
    ap.add_argument('--save', type=Path, help='Write validated results to a JSON file')
    flags = ap.parse_args()
    tasks = [(level, bare) for level in CASES for bare in (True, False)]
    routes = [check_route(*args) for args in tasks]
    output = dict(tolerance=TOLERANCE, routes=routes)
    print('Matched',sum(r['count'] for r in routes),'station ratios and',sum(r['member_peaks'] for r in routes),
          'member peaks. Max difference:',max(r['max_ratio_delta'] for r in routes), flush=True)
    if flags.full or flags.refine:
        with ProcessPoolExecutor(max_workers=flags.jobs) as pool:
            for original, fine in zip(routes, pool.map(finer_grid,tasks)):
                ensure(fine['peak_1cm'] >= original['peak_10cm'], 'Lost a coarse point')
                ensure((fine['first_over_1cm'] is None) == (original['first_over_cm'] is None), 'New failure at 1 cm')
                original.update(fine)
                print('Grid',original['level'],original['design'],fine,flush=True)
            tasks = [(level,y,lower,steel,flags.refine) for level in (3,4) for y in (1.,.7,.4,0.)
                     for lower in range(2) for steel in range(6)]
            out = []
            for index, checked in enumerate(pool.map(variants,tasks),1):
                out.append(checked)
                if index%12==0:
                    print(index*5,'of 480 variants',flush=True)
        output['tuning'] = []
        for level in (3,4):
            subset = [r for r in out if r[0]==level]
            output['tuning'].append(dict(level=level, count=sum(s[1] for s in subset),
                                         max_ratio_delta=max(s[2] for s in subset),
                                         max_critical_gap=max(s[3] for s in subset)))
        print(output['tuning'])
        if flags.refine:
            output['refined'] = write_variants(out, flags.save)
            print(output['refined'])
    if flags.save:
        flags.save.write_text(json.dumps(output, allow_nan=False, indent=2)+'\n',encoding='utf-8')
    print('CLOUDSPAN_CROSSCHECK_OK')


if __name__=='__main__':
    main()
