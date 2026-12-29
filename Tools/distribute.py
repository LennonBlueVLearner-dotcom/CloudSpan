"""Build local CloudSpan archives and verify their file lists and byte content. No upload."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import posixpath
import re
from urllib.parse import unquote
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
PLUGINS = ('TwinLatch', 'SpanStress', 'SpanWalkway')
ALLOWED_ASSETS = {'M_PostDeck', 'M_FrailDeck', 'M_SpanStrut', 'BP_PostBridge', 'BP_FrailBridge'}
SKIP = {'Saved', '__pycache__', '.git', '.vs', '.work', 'DerivedDataCache', 'HostProject', 'Temp', 'Dist'}
SOURCE_SKIP = SKIP | {'Binaries', 'Intermediate', '.idea'}
BLUEPRINT = ROOT / 'Content' / 'CloudSpanExamples'


def require(ok, what):
    if not ok:
        raise ValueError(what)


def tree(folder: Path, skip=SOURCE_SKIP):
    require(folder.is_dir(), f"Missing directory {folder}")
    for file in sorted(folder.rglob('*')):
        if file.is_file() and not (set(file.relative_to(folder).parts) & skip):
            if file.suffix.lower() in {'.pdb', '.tmp', '.pyc', '.log', '.zip', '.bak', '.suo'}:
                continue
            require(not file.is_symlink() and file.resolve().is_relative_to(folder.resolve()), file)
            yield file


def put_folder(dest, folder, base, prefix='', skip=SOURCE_SKIP):
    for path in tree(folder, skip):
        key = prefix + path.relative_to(base).as_posix()
        require(key not in dest, key)
        dest[key] = path


def digest(source):
    if isinstance(source, bytes):
        return hashlib.sha256(source).hexdigest()
    with Path(source).open('rb') as f:
        h = hashlib.sha256()
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
        return h.hexdigest()


def check_links(files):
    # Check relative paths against the names that will actually end up in each ZIP.
    # Directories are implicit in the archive, so accept only parents of real members.
    directories = {key[:i] for key in files for i, ch in enumerate(key) if ch == '/'}
    count = 0
    for key, path in files.items():
        if not key.endswith(".md"):
            continue
        text = (path if isinstance(path, bytes) else path.read_bytes()).decode("utf-8-sig")
        for target in re.findall(r'!?\[[^\]\n]*\]\(([^()\s]+)\)', text):
            if target.startswith(("#", "https://", "http://")):
                continue
            name = unquote(target.split("#")[0])
            ref = posixpath.normpath(posixpath.join(posixpath.dirname(key), name))
            require(ref in files or ref in directories, f"Missing link in {key}: {target}")
            count += 1
    print(f"Verified {count} internal documentation links")


def finish(out: Path, files, *, extract_game=''):
    check_links(files)
    require(len(files) == len({k.casefold() for k in files}), 'Names collide on Windows')
    require(all(k and '..' not in k.split('/') and '\\' not in k and ':' not in k
                and not k.startswith('/') for k in files), 'Unsafe archive member')
    if extract_game:
        require(not (out.parent / extract_game).exists(), 'Use a new output folder for a clean extraction.')
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=str(out.parent)) as stage:
        pending = Path(stage) / out.name
        with ZipFile(pending, 'w', compression=ZIP_DEFLATED, compresslevel=6) as z:
            for key, file in sorted(files.items()):
                if isinstance(file, bytes):
                    z.writestr(key, file)
                else:
                    z.write(file, key)
        with ZipFile(pending) as z:
            require(set(z.namelist()) == set(files), 'Archive file list changed')
            require(z.testzip() is None, 'Archive CRC verification failed')
            if extract_game:
                z.extractall(out.parent)
                for key, file in files.items():
                    require(digest(file) == digest(out.parent / key), 'Extracted file mismatch ' + key)
        pending.replace(out)
    line = digest(out) + '  ' + out.name + '\n'
    out.with_suffix('.zip.sha256').write_text(line, encoding='utf-8')
    print(f"Verified {len(files)} files, {out.stat().st_size:,} bytes, {out}")
    print(line, end='')


def kit(out, prebuilt=None):
    files = {'LICENSE': ROOT / 'LICENSE'}
    desc = (ROOT / 'Docs' / '插件安装.md').read_text(encoding='utf-8-sig').replace('](../Plugins/', '](Plugins/')
    files['CloudSpan-安装.md'] = desc.encode()
    require(set(x.stem for x in BLUEPRINT.glob('*.uasset')) == ALLOWED_ASSETS, 'Unexpected Blueprint assets')
    for file in BLUEPRINT.glob('*.uasset'):
        files[file.relative_to(ROOT).as_posix()] = file
    if prebuilt:
        prebuilt = prebuilt.resolve()
    for key in PLUGINS:
        folder = ROOT / 'Plugins' / key
        put_folder(files, folder, ROOT)
        if not prebuilt:
            continue
        plugin = prebuilt / key
        for src in tree(folder / 'Source'):
            built = plugin / src.relative_to(folder)
            require(digest(built) == digest(src), f'Stale precompiled module {built}')
        manifest = json.loads((plugin / 'Binaries/Win64/UnrealEditor.modules').read_text(encoding='utf-8-sig'))
        require((plugin / 'Binaries/Win64' / manifest['Modules'][key]).is_file(), manifest)
        descriptor = plugin / f'{key}.uplugin'
        info = json.loads(descriptor.read_text(encoding='utf-8-sig'))
        require(manifest['BuildId'] == '61469031' and info['EngineVersion'] == '5.9.0', info)
        require(info['Installed'] and info['Modules'][0]['Name'] == key, info)
        # BuildPlugin removes this key. Explicit opt-in is needed to trigger native linking in Blueprint-only games.
        code = json.loads((folder / f'{key}.uplugin').read_text(encoding='utf-8-sig'))
        require(code.get("EnabledByDefault") is False, "Opt in per host project")
        for field in ("EnabledByDefault", "Version", "VersionName"):
            info[field] = code[field]
        files[f'Plugins/{key}/{key}.uplugin'] = (json.dumps(info, indent=4) + "\n").encode()
        for sub in ('Intermediate', 'Binaries'):
            put_folder(files, plugin / sub, prebuilt, 'Plugins/', SKIP)
        for config in ('Development', 'Shipping'):
            require(any(k.endswith('/' + key + '.precompiled') and '/' + config + '/' in k for k in files),
                    f'{config} missing for {key}')
    name = 'CloudSpan-UE59-Win64-Plugins.zip' if prebuilt else 'CloudSpan-Plugins-Source.zip'
    finish(out / name, files)


def project(out):
    files = {}
    for name in ('Config', 'Content', 'Docs', 'Examples', 'Foley', 'Plugins', 'Source', 'Tools', 'Results'):
        put_folder(files, ROOT / name, ROOT, 'CloudSpan/')
    put_folder(files, ROOT / 'Extensions/SpanAdvisor', ROOT, 'CloudSpan/')
    for name in ('.gitignore', 'CloudSpan.uproject', 'README.md', 'LICENSE'):
        files['CloudSpan/' + name] = ROOT / name
    for name in ('index.html', 'Walkway.mp4', 'CloudSpan.mp4', 'Data/PluginCheck.json', 'Data/CookedHost.json',
                 'Data/SolverReview.json', 'Data/FineVariants.csv', 'Data/StationChecks.csv', 'Data/Station.csv',
                 'Data/StationCooked.json', 'Data/StationSource.json', 'Data/StationDrive.csv', 'Data/LiveRates.csv',
                 'Screens/Station-Empty.png', 'Screens/Station-Cargo.png','Screens/Station-Unload.png',
                 'Screens/Station-Rebuilt.png', 'Screens/Station-Overview.png'):
        require('CloudSpan/Results/' + name in files, 'Missing result ' + name)
    for name in ('SpanStation.uproject', 'Content/SpanStation/L_Inspection.umap'):
        require('CloudSpan/Examples/SpanStation/' + name in files, 'Missing station file ' + name)
    finish(out / 'CloudSpan-Source.zip', files)


def station(out, plugin_zip, *, source=False):
    """A Blueprint-only UE project with matching source or prebuilt project plugins."""
    require(plugin_zip.is_file() and digest(plugin_zip) == plugin_zip.with_suffix('.zip.sha256').read_text().split()[0],
            'First run distribute.py plugins --plugins ...')
    files = {}
    root = ROOT / 'Examples/SpanStation'
    prefix = 'SpanStation/'
    project = root / 'SpanStation.uproject'
    files[prefix+'LICENSE'] = ROOT / 'LICENSE'
    meta = json.loads(project.read_text(encoding='utf-8-sig'))
    require('Modules' not in meta and set(PLUGINS) <= {p['Name'] for p in meta['Plugins'] if p['Enabled']}, meta)
    files[prefix+'SpanStation.uproject'] = project
    for name in ('Config', 'Content'):
        put_folder(files, root / name, root, prefix)
    for name in ('BP_LoadCart.uasset', 'BP_StationMode.uasset', 'BP_StationHUD.uasset', 'L_Inspection.umap'):
        require(prefix+'Content/SpanStation/'+name in files, name)
    for key, file in files.items():
        if file.suffix in {'.uasset','.umap'}:
            data = file.read_bytes()
            for module in (b'/Script/StationForge', b'/Script/CloudSpan'):
                require(module not in data and module.decode().encode('utf-16-le') not in data,
                        f'Unexpected game or authoring module in {key}')
    with ZipFile(plugin_zip) as z:
        require(z.testzip() is None, 'Plugin CRC error')
        for key in z.namelist():
            if key.startswith(('Plugins/', 'Content/CloudSpanExamples/')) or key == 'CloudSpan-安装.md':
                require(prefix+key not in files, key)
                files[prefix+key] = z.read(key)
    for name in PLUGINS:
        desc = f'Plugins/{name}/{name}.uplugin'
        info = json.loads(files[prefix+desc])
        require(info['EnabledByDefault'] is False, name)
        if source:
            require(not info.get('Installed') and not any('/Binaries/' in k or '/Intermediate/' in k for k in files),
                    'Source plugins may not be prebuilt')
        else:
            require(info['Installed'] and info['EngineVersion'] == '5.9.0', name)
        for f in tree(ROOT/'Plugins'/name/'Source'):
            require(digest(files[prefix+f.relative_to(ROOT).as_posix()]) == digest(f),'Outdated source: '+str(f))
    for file in BLUEPRINT.glob('*.uasset'):
        require(digest(files[prefix+file.relative_to(ROOT).as_posix()]) == digest(file), file)
    guide = (ROOT/'Docs/验桥站.md').read_text(encoding='utf-8-sig').replace('](../Plugins/', '](Plugins/')
    if source:
        notice = ('> 此包包含插件源码，须用 UE 5.9 和已安装的 C++ 工具链编译插件。'
                  '第一次打开工程时允许重建。也可在完整源码项目中按“验证与复现”文档运行 CheckStation.ps1 -SourcePlugins。'
                  '下文提到的预编译版本是另一种分发方式。')
        guide = guide.replace('# 云脊验桥站', '# 云脊验桥站\n\n'+notice, 1)
        guide = guide.replace('CloudSpan-BlueprintStation-UE59-Win64.zip', 'CloudSpan-BlueprintStation-Source.zip')
    files[prefix+'README.md'] = guide.encode()
    files[prefix+'Open_UE59.cmd'] = (
        '@echo off\r\nsetlocal\r\n'
        'set "exe=%USERPROFILE%\\Epic Games\\UE_5.9\\Engine\\Binaries\\Win64\\UnrealEditor.exe"\r\n'
        'if not exist "%exe%" set "exe=%ProgramFiles%\\Epic Games\\UE_5.9\\Engine\\Binaries\\Win64\\UnrealEditor.exe"\r\n'
        'if exist "%exe%" (\r\n    start "" /D "%~dp0." "%exe%" "%~dp0SpanStation.uproject" -d3d11\r\n'
        ') else (\r\n    start "" "%~dp0SpanStation.uproject"\r\n)\r\n').encode('ascii')
    name = 'CloudSpan-BlueprintStation-Source.zip' if source else 'CloudSpan-BlueprintStation-UE59-Win64.zip'
    finish(out/name, files)


def game(out, windows, unpack):
    files = {}
    put_folder(files, windows, windows, 'CloudSpan-Win64/', SKIP)
    for name in ('CloudSpan.exe', 'NOTICES.txt', 'CloudSpan/Content/Paks/CloudSpan-Windows.utoc'):
        require('CloudSpan-Win64/' + name in files, name)
    files['CloudSpan-Win64/玩法说明.txt'] = ROOT / 'Docs/玩法说明.txt'
    files['CloudSpan-Win64/LICENSE'] = ROOT / 'LICENSE'
    for flag, name in (('', 'Windowed'), (' -SpanTrail', 'Walkway')):
        command = ('@echo off\r\nstart "" /D "%~dp0." "%~dp0CloudSpan.exe"'
                   ' -windowed -ResX=1600 -ResY=900 -d3d11 -NoScreenMessages -NoSplash' + flag + '\r\n')
        files[f'CloudSpan-Win64/{name}.cmd'] = command.encode('ascii')
    finish(out / 'CloudSpan-Win64.zip', files, extract_game='CloudSpan-Win64' if unpack else '')


def station_game(out, windows, unpack):
    """Bundle the tested, packaged content-only station, without logs or saves."""
    files = {}
    folder = 'SpanStation-Win64'
    put_folder(files, windows, windows, folder+'/', SKIP)
    for name in ('SpanStation.exe', 'NOTICES.txt', 'SpanStation/Content/Paks/SpanStation-Windows.utoc'):
        require(folder+'/'+name in files, name)
    files[folder+'/验桥站试玩.txt'] = ROOT / 'Docs/验桥站试玩.txt'
    files[folder+'/LICENSE'] = ROOT / 'LICENSE'
    files[folder+'/Windowed.cmd'] = (
        '@echo off\r\nstart "" /D "%~dp0." "%~dp0SpanStation.exe"'
        ' -windowed -ResX=1600 -ResY=900 -d3d11 -NoScreenMessages -NoSplash\r\n'
    ).encode('ascii')
    finish(out/(folder+'.zip'), files, extract_game=folder if unpack else '')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('kind', choices=('plugins', 'project', 'game', 'station', 'stationgame'))
    p.add_argument('--out', type=Path, default=ROOT / 'Dist')
    p.add_argument('--plugins', type=Path, help='Plugins folder from BuildPlugins.ps1 for matching UE 5.9.0 CL61469031')
    p.add_argument('--windows', type=Path, help='Pack/Windows from Lab.ps1')
    p.add_argument('--source', action='store_true', help='Assemble station with native plugin source, no DLLs or compiler needed to assemble')
    p.add_argument('--unpack', action='store_true', help='Extract the verified game to a fresh folder next to the ZIP')
    args = p.parse_args()
    out = args.out.resolve()
    if args.source and args.kind != 'station':
        p.error('--source is for the station template')
    if args.kind == 'plugins':
        kit(out)
        if args.plugins:
            kit(out, args.plugins)
    elif args.kind == 'station':
        if args.source:
            out.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=out) as folder:
                kit(Path(folder))
                station(out, Path(folder) / 'CloudSpan-Plugins-Source.zip', source=True)
        else:
            station(out, out / 'CloudSpan-UE59-Win64-Plugins.zip')
    elif args.kind == 'project':
        project(out)
    else:
        if not args.windows:
            p.error('Specify --windows for a game bundle')
        builder = station_game if args.kind == 'stationgame' else game
        builder(out, args.windows.resolve(), args.unpack)


if __name__ == '__main__':
    main()
