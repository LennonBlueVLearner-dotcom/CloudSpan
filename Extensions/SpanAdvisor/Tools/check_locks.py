"""How much of the ranking survives a denser route sample when players lock arbitrary bays?"""
import csv
import itertools
import json
from pathlib import Path
import argparse


def review(folder):
    with (folder / 'Refined.csv').open(encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    with (folder / 'Advice.csv').open(encoding='utf-8-sig', newline='') as f:
        measured = {(int(r['stage']), int(r['reference']), int(r['mask'])): float(r['peak']) for r in csv.DictReader(f)}
    if len(measured) != 928 or len(rows) != 928:
        raise ValueError('Missing evaluation data.')
    result = dict(tested=0, affordable=0, cost_changes=0, feasibility_changes=0,
                  rank_changes=0, largest_regret=0., example=None, groups=[])
    for level, n in enumerate((4,6,7,8), start=1):
        for ref in (0,1):
            data = {int(r['mask']):r for r in rows if (int(r['stage']),int(r['reference'])) == (level,ref)}
            if sorted(data) != list(range(1 << n)):
                raise ValueError('Incomplete group.')
            group = dict(level=level, reference=ref, tested=0, affordable=0, cost_changes=0, feasibility_changes=0, rank_changes=0)
            for mask, r in data.items():
                r['game'] = measured[level,ref,mask]
                r['fine'] = float(r['peak_1cm'])
                r['spent'] = int(r['cost'])
                r['inside'] = r['spent'] <= int(r['budget'])
            for pins in itertools.product(range(3),repeat=n):
                wood = sum(1<<i for i,m in enumerate(pins) if m==1)
                steel = sum(1<<i for i,m in enumerate(pins) if m==2)
                eligible = [m for m,r in data.items() if r['inside'] and (m & (wood|steel))==steel]

                def frontier(key):
                    keep = []
                    low = float('inf')
                    for m in sorted(eligible, key=lambda j: (data[j]['spent'],data[j][key],j)):
                        peak = data[m][key]
                        if peak <= 1.+1.e-8 and peak < low:
                            keep.append(m)
                            low = peak
                    return keep

                original, dense = frontier('game'), frontier('fine')
                group['tested'] += 1
                group['affordable'] += bool(original)
                if bool(original) != bool(dense):
                    group['feasibility_changes'] += 1
                if original and dense and data[original[0]]['spent'] != data[dense[0]]['spent']:
                    group['cost_changes'] += 1
                if original != dense:
                    group['rank_changes'] += 1
                    for m in original:
                        same_cost = [k for k in eligible if data[k]['spent']<=data[m]['spent']]
                        best = min(same_cost, key=lambda k: data[k]['fine'])
                        regret = data[m]['fine']-data[best]['fine']
                        if regret>result['largest_regret']:
                            result['largest_regret']=regret
                            result['example']=dict(level=level, reference=ref, wood=wood, steel=steel,
                                                   original=original, dense=dense, mask=m, alternative=best)
            result['groups'].append(group)
            for k in ('tested','affordable','cost_changes','feasibility_changes','rank_changes'):
                result[k] += group[k]
    if result['tested'] != 19116:
        raise ValueError('Missing pin configurations.')
    (folder / 'MaterialLocks.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print({k:v for k,v in result.items() if k!='groups'})


if __name__ == '__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--data',type=Path,default=Path(__file__).resolve().parents[1]/'Results')
    review(p.parse_args().data)
