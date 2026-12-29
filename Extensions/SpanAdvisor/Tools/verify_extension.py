"""Check all four additional distributions, UI evidence, clean builds and runtime data."""
from pathlib import Path
import argparse
import csv
import json
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parents[1]
ROOT = HERE.parents[1]
DATA = HERE / 'Results'
DIST = ROOT / 'Dist'
sys.path.insert(0, str(ROOT / 'Tools'))
from distribute import check_links, digest, require, tree
from verify_release import package


def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def verify(release, check_dir):
    source = 'CloudSpan-Advisor-Source.zip'
    plugins = 'SpanAdvisor-Plugins-Source.zip'
    editor = 'SpanAdvisor-UE59-Win64.zip'
    game = 'CloudSpan-Advisor-Win64.zip'
    prefix = 'CloudSpan-Advisor/'
    archives = {key:package(DIST / key) for key in (source, plugins, editor)}
    archives[game] = package(release / game, extracted=release)
    editor_check = read(DATA/'Host.json')
    game_check = read(check_dir/'AdvisorGame.json')
    clean_check = read(check_dir/'AdvisorSource.json')
    require(editor_check['archive_sha256']==archives[editor]['sha256'] and
            'SPANADVISOR_KIT_PASS' in editor_check['probe'] and not editor_check['project_binaries'], 'Unverified editor kit')
    require(game_check['archive_sha256']==archives[game]['sha256'] and
            game_check['launch']==['Advisor','Compare'] and
            game_check['checks']=={'Test':168,'InputTest':162,'WalkTest':26,'TrailTest':6,'AdvisorAudit':128,'AdvisorTest':40} and
            game_check['advice']['maximum_peak_delta']<=1.e-11 and len(game_check['identical'])==9,'Unverified executable')
    require(clean_check['source_sha256']==archives[source]['sha256'] and clean_check['dense'] and
            clean_check['advice_sha256'].lower()==digest(DATA/'Advice.csv') and
            clean_check['record']=='checks=128 failures=0 masks=928','Clean source run does not match')
    with ZipFile(DIST/source) as z, ZipFile(DIST/plugins) as src, ZipFile(DIST/editor) as pre:
        for p in ('SpanStress','SpanAdvisor'):
            folder=(HERE if p=='SpanAdvisor' else ROOT)/'Plugins'/p
            for f in tree(folder):
                key='Plugins/'+p+'/'+f.relative_to(folder).as_posix()
                require(src.read(key)==f.read_bytes()==z.read(prefix+key), 'Source mismatch '+key)
                if f.suffix!='.uplugin':
                    require(pre.read(key)==src.read(key), 'Editor kit code mismatch '+key)
            dll=pre.read('Plugins/'+p+'/Binaries/Win64/UnrealEditor-'+p+'.dll')
            require(digest(dll)==editor_check['plugins_sha256'][p].lower(), 'Different editor module '+p)
        for f in tree(HERE/'Game'):
            require(z.read(prefix+'Source/CloudSpan/'+f.name)==f.read_bytes(), f.name)
        for f in tree(DATA):
            require(z.read(prefix+'Results/'+f.name)==f.read_bytes(), f.name)
        config=z.read(prefix+'Config/DefaultEngine.ini')
        require(config==(ROOT/'Config/DefaultEngine.ini').read_bytes() and b'SecurityToken=' not in config,
                'Do not redistribute local engine settings')
        check_links({k:z.read(k) if k.endswith('.md') else b'' for k in z.namelist()})
    independent=read(DATA/'Independent.json')
    locks=read(DATA/'MaterialLocks.json')
    require(independent['masks']==928 and independent['positions']==2901056 and
            independent['max_solver_delta'] < 2.e-6 and independent['verdict_changes']==0 and
            independent['pass_to_fail']==21,'Unverified independent model')
    require(locks['tested']==19116 and locks['rank_changes']==0 and locks['feasibility_changes']==0,'Constraint drift')
    with (DATA/'Advice.csv').open(encoding='utf-8-sig',newline='') as f:
        rows=list(csv.DictReader(f))
    require(len(rows)==928,'Incorrect row count')
    group={int(r['mask']):r for r in rows if r['stage']=='4' and r['reference']=='1'}
    require([m for m,r in group.items() if int(r['rank'])>=0]==[26,154,91,189], 'Incorrect frontier')
    require(group[227]['pass']=='1' and group[243]['pass']=='0','Incorrect illustration')
    details = dict(archives=archives, total_files=sum(v['files'] for v in archives.values()),
                   masks=len(rows), pin_sets=locks['tested'], fine_samples=independent['positions'],
                   gameplay_checks=sum(game_check['checks'].values()))
    (check_dir/'AdvisorRelease.json').write_text(json.dumps(details,indent=2)+'\n',encoding='utf-8')
    print(f"VERIFIED {len(archives)} packages, {details['total_files']} entries, {details['gameplay_checks']} packaged checks")


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--release', type=Path, required=True)
    p.add_argument('--checks', type=Path, default=DIST/'Checks')
    a=p.parse_args()
    verify(a.release,a.checks)
