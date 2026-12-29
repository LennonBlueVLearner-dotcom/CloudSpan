"""Build the optional UE 5.9 add-on packages. Never overwrite the original CloudSpan release."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from zipfile import ZipFile

HERE = Path(__file__).resolve().parents[1]
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'Tools'))
import distribute as pkg


def plugins(out, binary, base):
    files = {'LICENSE': ROOT / 'LICENSE'}
    if binary:
        with ZipFile(base) as z:
            for file in z.namelist():
                if file.startswith('Plugins/SpanStress/'):
                    files[file] = z.read(file)
        pkg.require((base.with_suffix('.zip.sha256')).read_text().split()[0] == pkg.digest(base), 'Kit checksum')
        for path in pkg.tree(ROOT / 'Plugins/SpanStress/Source'):
            key = path.relative_to(ROOT).as_posix()
            pkg.require(pkg.digest(path) == pkg.digest(files[key]), 'Stale SpanStress source ' + key)
    else:
        pkg.put_folder(files, ROOT / 'Plugins/SpanStress', ROOT)
    pkg.put_folder(files, HERE / 'Plugins/SpanAdvisor', HERE)
    if binary:
        folder = binary / 'SpanAdvisor'
        for path in pkg.tree(HERE / 'Plugins/SpanAdvisor/Source'):
            pkg.require(pkg.digest(path) == pkg.digest(folder / path.relative_to(HERE / 'Plugins/SpanAdvisor')),
                        'Stale SpanAdvisor code '+path.name)
        for sub in ('Intermediate', 'Binaries'):
            pkg.put_folder(files, folder / sub, binary, 'Plugins/', pkg.SKIP)
        files['Plugins/SpanAdvisor/SpanAdvisor.uplugin'] = folder / 'SpanAdvisor.uplugin'
        for p in ('SpanStress', 'SpanAdvisor'):
            def read_json(k):
                v = files['Plugins/'+p+'/'+k]
                return json.loads((v if isinstance(v,bytes) else v.read_bytes()).decode('utf-8-sig'))
            desc = read_json(p+'.uplugin')
            manifest = read_json('Binaries/Win64/UnrealEditor.modules')
            pkg.require(desc['EngineVersion']=='5.9.0' and desc['Installed'] and not desc['EnabledByDefault'], desc)
            pkg.require(manifest['BuildId']=='61469031', manifest)
            pkg.require('Plugins/'+p+'/Binaries/Win64/'+manifest['Modules'][p] in files, manifest)
            for config in ('Development', 'Shipping'):
                pkg.require(any('/'+config+'/' in k and k.endswith('/'+p+'.precompiled') for k in files), config)
    files['安装说明.md'] = HERE / 'Plugins/SpanAdvisor/README.md'
    name = 'SpanAdvisor-UE59-Win64.zip' if binary else 'SpanAdvisor-Plugins-Source.zip'
    pkg.finish(out / name, files)


def game(out, windows, unpack):
    prefix = 'CloudSpan-Advisor/'
    files = {}
    pkg.put_folder(files, windows, windows, prefix, pkg.SKIP)
    for k in ('CloudSpan.exe', 'NOTICES.txt','CloudSpan/Content/Paks/CloudSpan-Windows.utoc'):
        pkg.require(prefix+k in files, k)
    files[prefix+'原版玩法说明.txt'] = (ROOT / 'Docs/玩法说明.txt').read_text(encoding='utf-8-sig').replace('CloudSpan_01', 'CloudSpan_Advisor_01').encode('utf-8-sig')
    files[prefix+'试铺助手说明.txt'] = HERE / '玩法说明.txt'
    files[prefix+'LICENSE'] = ROOT / 'LICENSE'
    for name, extra in [('Advisor', ' -SpanLevel=4 -SpanAssist'), ('Compare', ' -SpanCompare'),
                        ('Windowed',''), ('Walkway', ' -SpanTrail')]:
        cmd = ('@echo off\r\nstart "" /D "%~dp0." "%~dp0CloudSpan.exe"'
               ' -windowed -ResX=1600 -ResY=900 -d3d11 -NoScreenMessages -NoSplash'+extra+'\r\n')
        files[prefix+name+'.cmd'] = cmd.encode('ascii')
    pkg.finish(out / 'CloudSpan-Advisor-Win64.zip', files, extract_game=prefix.rstrip('/') if unpack else '')


def source(out, edition):
    # Ready-to-open UE project. The separate overlay and its verification can also be
    # reproduced from the original 1.0.1 sources with Tools/stage.py outside this kit.
    files = {}
    prefix = 'CloudSpan-Advisor/'
    for name in ('Config','Content','Source','Plugins','Foley'):
        pkg.put_folder(files, edition / name, edition, prefix)
    for name in ('CloudSpan.uproject','Tools/Lab.ps1','Tools/BuildPlugins.ps1','Tools/material.py','Tools/foley.py'):
        files[prefix+name] = edition / name
    for name in ('Tools/check_solver.py','Results/Data/Joints.csv','Results/Data/Designs.csv','Docs/玩法说明.txt','.gitignore','LICENSE'):
        files[prefix+name] = ROOT / name
    files[prefix+'Tools/check_locks.py'] = HERE / 'Tools/check_locks.py'
    files[prefix+'Tools/validate.py'] = (HERE / 'Tools/validate.py').read_text(encoding='utf-8').replace(
        'DEFAULT_ROOT = HERE.parents[1]', 'DEFAULT_ROOT = HERE').encode()
    files[prefix+'Docs/玩法说明.txt'] = (ROOT/'Docs/玩法说明.txt').read_text(encoding='utf-8-sig').replace('CloudSpan_01', 'CloudSpan_Advisor_01').encode('utf-8-sig')
    files[prefix+'玩法说明.txt'] = HERE / '玩法说明.txt'
    files[prefix+'README.md'] = (HERE / '工程接入.md').read_text(encoding='utf-8-sig').replace(
        '](../../Plugins/', '](Plugins/').replace('](../../Docs/', '](Docs/').replace(
        '](Game/', '](Source/CloudSpan/').encode()
    pkg.put_folder(files, HERE / 'Results', HERE, prefix)
    pkg.finish(out / 'CloudSpan-Advisor-Source.zip', files)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('kind', choices=['plugins','game','source'])
    p.add_argument('--prebuilt', type=Path)
    p.add_argument('--base-kit', type=Path, default=ROOT/'Dist/CloudSpan-UE59-Win64-Plugins.zip')
    p.add_argument('--windows', type=Path)
    p.add_argument('--edition', type=Path)
    p.add_argument('--out', type=Path, default=ROOT/'Dist')
    p.add_argument('--unpack', action='store_true')
    args = p.parse_args()
    if args.kind == 'plugins':
        plugins(args.out, args.prebuilt, args.base_kit)
    elif args.kind == 'game':
        game(args.out, args.windows, args.unpack)
    else:
        source(args.out, args.edition)
