"""Offline release check: digests, manifests, all zip entries and the two extracted games."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile

from distribute import ROOT, PLUGINS, digest, require


def checked(path: Path):
    doc = path.with_suffix('.zip.sha256').read_text(encoding='utf-8-sig').strip().split()
    require(len(doc)==2 and doc[1]==path.name and digest(path)==doc[0], f'Bad digest: {path}')
    return doc[0]


def checksum(z, name):
    h = hashlib.sha256()
    with z.open(name) as stream:
        for chunk in iter(lambda: stream.read(1024*1024), b''):
            h.update(chunk)
    return h.hexdigest()


def package(path, *, extracted=None, record=None):
    sha = checked(path)
    if record:
        data = json.loads((ROOT / 'Results/Data' / record).read_text(encoding='utf-8-sig'))
        require(data['archive_sha256']==sha, f'The test in {record} is for a different archive.')
    with ZipFile(path) as z:
        keys = z.namelist()
        require(keys and len(keys)==len({x.casefold() for x in keys}), path)
        for key in keys:
            require(not key.startswith('/') and not {'..','.git','Saved','.work'} & set(key.split('/'))
                    and ':' not in key and '\\' not in key and not key.endswith(('.pdb','.zip','.log')), key)
            # Reading each member to EOF checks CRC. Compare the bytes, too, when a local install exists.
            actual = checksum(z,key)
            if extracted:
                require(actual == digest(extracted/key), f'Extracted file differs: {key}')
        print(f'{path.name}: {len(keys)} files, {path.stat().st_size:,} bytes, SHA-256 {sha[:12]}…')
    return dict(sha256=sha,files=len(keys),bytes=path.stat().st_size)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--dist',type=Path,default=ROOT/'Dist')
    p.add_argument('--release',type=Path,help='Also check the two Win64 game packages and the corresponding extractions')
    p.add_argument('--fresh-source',type=Path,help='SourceCheck.json from CheckSource.ps1')
    p.add_argument('--shipping',type=Path,help='ShippingReview.json from CheckShipping.ps1 -Distribute')
    p.add_argument('--editor-kit',type=Path,help='EditorKit.json from CheckEditorKit.ps1')
    args=p.parse_args()
    dist=args.dist.resolve()
    source = dist/'CloudSpan-Source.zip'
    total = {source.name:package(source)}
    with ZipFile(source) as z:
        for name in z.namelist():
            require(name.startswith('CloudSpan/'),name)
            source_file=ROOT/name[len('CloudSpan/'):]
            require(digest(source_file)==checksum(z,name),f'Stale file in source archive: {name}')
    if args.fresh_source:
        study = json.loads(args.fresh_source.read_text(encoding='utf-8-sig'))
        require(study['source_sha256']==total[source.name]['sha256'] and study['checks']==168, 'Different source build')
        require(study['report_sha256']==digest(ROOT/'Results/index.html'), 'Different offline report')
        require(study['summary_sha256']==digest(ROOT/'Results/Data/Summary.json'),'Different report summary')
        require(len(study['data_sha256'])==6 and
                all(digest(ROOT/'Results/Data'/k)==v for k,v in study['data_sha256'].items()), 'Different route files')
    for binary in (False,True):
        kit = dist/('CloudSpan-UE59-Win64-Plugins.zip' if binary else 'CloudSpan-Plugins-Source.zip')
        project = dist/('CloudSpan-BlueprintStation-UE59-Win64.zip' if binary else 'CloudSpan-BlueprintStation-Source.zip')
        total[kit.name]=package(kit)
        total[project.name]=package(project,record='StationCooked.json' if binary else 'StationSource.json')
        with ZipFile(kit) as k, ZipFile(project) as s:
            for name in k.namelist():
                require(k.read(name)==s.read('SpanStation/'+name),f'Kit and station differ: {name}')
                if '/Source/' in name or name.startswith('Content/'):
                    require(k.read(name)==(ROOT/name).read_bytes(),f'Kit and source differ: {name}')
            for key in PLUGINS:
                info=json.loads(k.read(f'Plugins/{key}/{key}.uplugin'))
                require(info['VersionName']=='1.0.1' and info['EnabledByDefault'] is False,key)
                require(bool(info.get('Installed'))==binary,key)
            for name in s.namelist():
                if name.startswith(('SpanStation/Config/','SpanStation/Content/SpanStation/','SpanStation/SpanStation.uproject')):
                    require(s.read(name)==(ROOT/'Examples'/name).read_bytes(),f'Different station asset: {name}')
    if args.release:
        for name in ('CloudSpan-Win64.zip','SpanStation-Win64.zip'):
            total[name]=package(args.release/name,extracted=args.release)
    if args.editor_kit:
        result = json.loads(args.editor_kit.read_text(encoding='utf-8-sig'))
        path = dist/'CloudSpan-BlueprintStation-UE59-Win64.zip'
        require(result['archive_sha256']==total[path.name]['sha256'] and
                not result['errors'] and not result['warnings'] and not result['host_binaries']
                and result['post_bridge_intact'] and result['frail_bridge_broken'], 'Wrong editor kit')
        require(len(result['compiled_blueprints'])==5, 'Missing editor exercise')
        with ZipFile(path) as station:
            for plugin in PLUGINS:
                dll = f'SpanStation/Plugins/{plugin}/Binaries/Win64/UnrealEditor-{plugin}.dll'
                require(checksum(station, dll)==result['plugins_sha256'][plugin].lower(), f'Editor DLLs changed: {dll}')
    if args.shipping:
        require(args.release, 'Use --release with --shipping')
        record=json.loads(args.shipping.read_text(encoding='utf-8-sig'))
        require(record['source_sha256']==total[source.name]['sha256'] and record['configuration']=='Win64 Shipping',
                'Wrong Shipping source')
        require(record['checks']=={'Test':168,'InputTest':162,'WalkTest':26,'TrailTest':6,'Shots':3} and
                record['pngs']==16 and len(record['identical'])==9,'Incomplete Shipping coverage')
        directory=args.release/'Shipping'
        name='CloudSpan-Win64.zip'
        result=package(directory/name,extracted=directory)
        require(record['archive_sha256']==result['sha256'] and
                record['exe_sha256']==digest(directory/'CloudSpan-Win64/CloudSpan/Binaries/Win64/CloudSpan-Win64-Shipping.exe'),
                'Shipping package or binary changed')
        total['Shipping/'+name]=result
    print(f'VERIFIED {len(total)} packages, {sum(a["files"] for a in total.values())} archive members')


if __name__=='__main__':
    main()
