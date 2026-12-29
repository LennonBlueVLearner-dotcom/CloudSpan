"""Collect the editor exercise and packaged Blueprint results from the exact station payload."""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import struct
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / 'Results'
FRAMES = (36, 61, 99, 117)


def require(ok, why):
    if not ok:
        raise ValueError(why)


def rows(file):
    return list(csv.DictReader(file.read_text(encoding='utf-8-sig').splitlines()))


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def validate_station(work: Path, stage: Path, source_stage: Path | None):
    lab = work / 'StationLab'
    draft = Path((lab / 'Active.txt').read_text(encoding='utf-8-sig').strip())
    shots = draft / 'Reports'
    kit = ROOT / 'Dist/CloudSpan-BlueprintStation-UE59-Win64.zip'
    cooked_file = stage / 'StationCooked.json'
    cooked = json.loads(cooked_file.read_text(encoding='utf-8-sig'))
    require(cooked['archive_sha256'] == digest(kit) == (stage/'Archive.txt').read_text().strip(), 'Wrong station archive')
    require(cooked['inputs'] == ['rest', 'T', 'Y', 'R'] and cooked['project_modules'] is False
            and cooked['generated_target'] is True, 'Expected content-only UE project and console input')
    assets = ROOT / 'Examples/SpanStation/Content/SpanStation'
    with ZipFile(kit) as z:
        names = {'SpanStation/Content/SpanStation/'+p.relative_to(assets).as_posix()
                 for p in assets.rglob('*') if p.is_file()}
        require(names == {n for n in z.namelist() if n.startswith('SpanStation/Content/SpanStation/')}, 'Asset list')
        for name in names:
            relative = Path(name).relative_to('SpanStation')
            data = z.read(name)
            for path in (draft / relative, ROOT / 'Examples' / name, stage / name):
                require(path.read_bytes() == data, f'Asset mismatch {path}')
    text = (lab / 'PlayTest.log').read_text(encoding='utf-8-sig',errors='replace')
    require(draft.name.lower() in text.lower(), 'PlayTest log is not from this map')
    require(not re.search(r'Failed to compile Material /Game/|Could not find Glyph Index|Log[^: ]+: Error:|STATION_FAIL', text),
            'See PlayTest.log for asset or engine errors')
    tests = re.findall(r'STATION_CHECK (\d+) ([^\r\n]+)',text)
    require(len(tests) == 42 and 'STATION_PASS 42' in text, 'Expected 42 checks')
    checks = io.StringIO(newline='')
    writer = csv.writer(checks, lineterminator='\n')
    writer.writerow(('frame', 'check', 'passed'))
    writer.writerows((f, what, 1) for f, what in tests)
    trace = rows(shots / 'Station.csv')
    require([int(row['frame']) for row in trace] == list(range(6,829)), 'Truncated or reordered trace')
    sample = {int(r['frame']): r for r in trace}
    for key, name in (('braced','BP_PostBridge'),('weak','BP_FrailBridge')):
        instance = cooked['instances'][name]
        expected = [True, True, False] if key=='weak' else [False]*3
        require(instance['broken_after_input'] == expected, 'Cooked break flags')
        require(len(instance['ratios']) == 4, 'Cooked readings')
        for frame, value in zip(FRAMES,instance['ratios']):
            require(abs(float(sample[frame][key])-value) < .000001, f'Reading at frame {frame}')
    require([int(sample[i]['contact']) for i in (218,248,306)]==[1,0,1],'Takeoff and landing')
    require(float(sample[464]['x_cm']) > 1200 and float(sample[787]['z_cm']) < -500,'Delivery and fall')
    require(sample[822]['broken'] == sample[822]['alarm'] == '0', 'Final reset')
    live = work / 'Reports/TrailLive/LiveRates.csv'
    rates = rows(live)
    require(len(rates)==18 and {(int(r['hz']),r['trial']) for r in rates} ==
            {(hz, trial) for hz in (75,90,120,144,165,240) for trial in ('run','assist','braced')},
            'Run CheckTrailLive.ps1 with default rates')
    for row in rates:
        fall = row['trial'] == 'run'
        require(int(row['broken'])==int(fall) and int(row['at_goal'])!=int(fall) and row['passed']=='1', row)
    drive = work / 'Reports/StationDrive/StationDrive.csv'
    attempts = rows(drive)
    require([(r['lane'], r['state'], r['passed']) for r in attempts] ==
            [('A','airborne','1'),('A','delivered','1'),('B','fell','1'),('B','reset','1')],
            'Run CheckStationDrive.ps1 with the packaged station')
    for relative in ('SpanStation/Binaries/Win64/SpanStation.exe','SpanStation/Content/Paks/SpanStation-Windows.ucas',
                     'SpanStation/Content/Paks/SpanStation-Windows.utoc','SpanStation/Content/Paks/SpanStation-Windows.pak'):
        require(digest(work/'Release/SpanStation-Win64'/relative) == digest(stage/'Pack/Windows'/relative),
                f'Drive test game differs from the station build: {relative}')
    copies = {drive:'Data/StationDrive.csv', shots/'Station.csv': 'Data/Station.csv', cooked_file: 'Data/StationCooked.json', live: 'Data/LiveRates.csv',
              shots/'Overview.png':'Screens/Station-Overview.png',
              shots/'Jump.png':'Screens/Station-Jump.png',shots/'Fall.png':'Screens/Station-Fall.png'}
    for name in cooked["images"]:
        copies[stage/(name+'.png')] = 'Screens/Station-'+name+'.png'
    if source_stage:
        other = source_stage/'StationCooked.json'
        source = json.loads(other.read_text(encoding='utf-8-sig'))
        require(source['archive_sha256']==digest(ROOT/'Dist/CloudSpan-BlueprintStation-Source.zip')
                and source['plugin_source_build'] and not cooked['plugin_source_build'], 'Source rebuild')
        for key in ('inputs','instances','sample_frames','failure_waves','map','pawn','game_mode'):
            require(source[key]==cooked[key], 'Source and prebuilt station mismatch: '+key)
        copies[other] = 'Data/StationSource.json'
    for src in copies:
        if src.suffix == '.png':
            header = src.read_bytes()[:24]
            require(header.startswith(b'\x89PNG') and struct.unpack('>II',header[16:24])==(1600,900),src)
    print(f'Verified {len(names)} assets, {len(tests)} checks, {len(trace)} frames, 8 cooked readings, 4 cart states and {len(rates)} runs')
    return checks.getvalue(), copies


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work', required=True, type=Path)
    parser.add_argument('--stage', required=True, type=Path, help='STATION_CHECK_ROOT from CheckStation.ps1')
    parser.add_argument('--source-stage', type=Path, help='STATION_CHECK_ROOT from CheckStation.ps1 -SourcePlugins')
    parser.add_argument('--write', action='store_true',help='Copy verified experiment data into Results')
    args = parser.parse_args()
    checks, copies = validate_station(args.work, args.stage, args.source_stage)
    if args.write:
        for source, dest in copies.items():
            (RESULTS / dest).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, RESULTS / dest)
        (RESULTS / 'Data/StationChecks.csv').write_text(checks, encoding='utf-8', newline='\n')
