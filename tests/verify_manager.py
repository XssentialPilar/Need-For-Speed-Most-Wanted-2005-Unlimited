"""Check package membership and run the actual Manager only in disposable fixtures."""
import argparse
from collections import Counter
import json
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

from verify_standard_111 import copy, digest, runtime_resources, BACKUP

HUD = Path(__file__).resolve().parents[1] / 'installer/upscaled-hud-checksums.tsv'
# These are the pairs recognized by WorldTextureArchivesReady and
# SelectPlatformReflections. Both the HD originals and the Xbox alternatives
# must be present for the game's resource redirection to work.
GLOBAL_ARCHIVES = {
    'GLOBALB.LZC': (1922184, 0xd97f1754), 'GLOBALB.BUN': (6161984, 0x358e49ac),
    'INGAMEA.BUN': (11439360, 0x20eba990), 'DYNTEX.BIN': (15320576, 0x15f2de0f),
    'GLOB36B.LZC': (13537216, 0xc7b964d6), 'INGAM36A.BUN': (11472384, 0xde83f081),
    'DYNTEX36.BIN': (14339072, 0x7aa3afe0),
}
NAMES = {'pure': 'Pure 360 Package', 'xtreme': 'Xtreme Package'}
COMPONENTS = {'graphics': 86, 'engine': 87, 'cars': 209, 'music': 2, 'movies': 69, 'hud': 295}
HEAVY = {'GLOBAL/UnlimitedTextures.bin', 'UnlimitedCommunity/RoadSurfaces.bin'}
EXE = 'Unlimited Manager 1.1.2.exe'


def inventory(key, output, work):
    name = NAMES[key]
    package = output / (name + '.zip')
    lines = (work / (key + '.txt')).read_text().splitlines()
    size, checksum = lines[0].split('|')
    assert int(size) == package.stat().st_size and len(checksum) == 64
    rows = {}
    with zipfile.ZipFile(package) as z:
        content = json.loads(z.read('inventory.json'))
        assert content['package'] == name
        entries = {row['path']: row for row in content['resources']}
        assert len(entries) == len(lines)-1 == len(content['resources'])
        assert set(z.namelist()) == {'inventory.json'} | {r['source'] for r in entries.values()}
        for line in lines[1:]:
            group, path, before, after, offset, length = line.split('|')
            target = Path(path)
            assert not target.is_absolute() and '..' not in target.parts
            assert target.suffix.lower() not in {'.exe','.dll','.bat','.cmd','.ini','.ps1','.asi','.sh'}
            item = entries[target.as_posix()]
            assert (item['group'],item['sha256']) == (group, after)
            info = z.getinfo(item['source'])
            assert info.compress_type == zipfile.ZIP_STORED and info.file_size == int(length)
            assert info.header_offset < int(offset) and int(offset)+int(length) <= int(size)
            rows[target] = (group, before, after, int(length))
    expected = COMPONENTS.copy()
    if key == 'xtreme':
        expected.update(movies=138, textures=2)
    assert Counter(x[0] for x in rows.values()) == expected
    original = {Path(path): (stock, hd) for path, stock, hd in
                (line.split('\t') for line in HUD.read_text(encoding='ascii').splitlines())}
    assert {p: r[1:3] for p,r in rows.items() if r[0] == 'hud'} == original
    assert Counter(p.parts[0] for p in original) == {'FRONTEND': 1, 'GLOBAL': 25, 'LANGUAGES': 1, 'TRACKS': 268}
    with zipfile.ZipFile(package) as z:
        for filename, match in GLOBAL_ARCHIVES.items():
            info = z.getinfo(entries['GLOBAL/' + filename]['source'])
            assert (info.file_size, info.CRC) == match, filename
    assert {x.as_posix() for x in rows if rows[x][0] == 'textures'} == (HEAVY if key == 'xtreme' else set())
    assert sum(p.suffix.lower() == '.mp4' for p in rows) == (69 if key == 'xtreme' else 0)
    assert sum(p.suffix.lower() == '.vp6' for p in rows) == 69
    assert len({a for g,b,a,n in rows.values() if g == 'engine'}) == 79
    print(name, len(rows), 'verified catalog paths', sum(x[3] for x in rows.values()), 'logical bytes', flush=True)
    return rows


def install(setup, game, log, *opts, fail=False):
    args = [str(setup), '/CURRENTUSER','/VERYSILENT','/SUPPRESSMSGBOXES','/SP-','/NORESTART',
            '/LANG=es',f'/DIR={game}',f'/LOG={log}',*opts]
    p = subprocess.run(args, creationflags=subprocess.CREATE_NO_WINDOW, timeout=2700)
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    assert (p.returncode != 0) == fail, (p.returncode, text[-1400:])
    assert not list((game / 'UnlimitedCommunity').glob('Setup*-*'))
    return text


def fixture(root, stock):
    game = root / 'Prueba de instalación'
    (game / 'GLOBAL').mkdir(parents=True)
    (game / 'TRACKS').mkdir()
    (game / 'GLOBAL/GlobalB.lzc').write_bytes(b'fixture')
    copy(stock / 'speed.exe', game / 'speed.exe')
    return game


def verify(args, sets, key):
    with tempfile.TemporaryDirectory(dir=args.work) as tmp:
        game = fixture(Path(tmp), args.stock)
        rows = sets[key]
        print('Preparing', key, flush=True)
        for target, (group, before, after, size) in rows.items():
            if before != '-':
                source = (args.hud if group == 'hud' else args.stock) / target
                copy(source, game / target)
                assert digest(game / target) == before, target
            if target.suffix.lower() == '.vp6':
                (game / 'MOVIES').mkdir(exist_ok=True)
                (game / 'MOVIES' / target.name).touch()
        option = 'pure' if key == 'pure' else str(args.output / (NAMES[key]+'.zip'))
        print('Running', key, flush=True)
        text = install(args.output / EXE, game, args.work / (key+'-full.log'), '/PACKAGE='+option)
        assert 'Verified resource package: '+NAMES[key] in text
        assert 'Verified console engine sounds installed: 87' in text
        assert 'Kept complete local group' not in text
        ini = (game / 'NFSMW-Unlimited.ini').read_text()
        assert 'XenonEffects=1' in ini and 'X360Track=1' in ini
        assert 'TextureQuality='+('6' if key == 'pure' else '2') in ini
        assert 'Pure360='+str(int(key=='pure')) in (game/'UnlimitedCommunity/Resources.ini').read_text()
        assert (game/'MOVIES_HEVC/codec/avcodec-62.dll').exists() == (key=='xtreme')
        assert digest(game/'d3d9.dll') == digest(args.work/'d3d9.dll')
        print('Checking installed resources and backups', key, flush=True)
        for target,(group,before,after,size) in rows.items():
            assert (game/target).stat().st_size == size and digest(game/target)==after, target
            if before!='-':
                assert digest(game/BACKUP/target)==before, target
        if key == 'pure':
            assert not any((game / p).exists() for p in sets['xtreme'].keys()-rows.keys())
        print('PASS',key,flush=True)


def controls(args):
    setup = args.output / EXE
    with tempfile.TemporaryDirectory(dir=args.work) as tmp:
        root = Path(tmp)
        game = fixture(root, args.stock)
        broken = root / 'truncated.zip'
        broken.write_bytes(b'not an archive')
        for key,option in [('missing','absent.zip'),('both','pure,xtreme'),('short',str(broken))]:
            install(setup, game, args.work/(key+'.log'),'/PACKAGE='+option,fail=True)
            assert not (game/'d3d9.dll').exists()
        (game/'GLOBAL/UnlimitedTextures.bin').write_bytes(b'existing')
        install(setup, game, args.work/'conflict.log','/PACKAGE=pure',fail=True)
        assert not (game/'d3d9.dll').exists()
        (game/'GLOBAL/UnlimitedTextures.bin').unlink()
        text = install(setup, game, args.work/'essentials.log')
        assert all('Detected '+s+' = 1' in text for s in NAMES.values())
        assert 'Verified resource package:' not in text
        assert (game/'GLOBAL/UnlimitedXboxTextures.bin').is_file()
        assert (game/'UnlimitedCommunity/Discx').is_dir()
        assert (game/'GLOBAL/GlobalB.lzc').read_bytes() == b'fixture'
        assert not any((game/p).exists() for p in [*HEAVY,'MOVIES_HEVC','MOVIES_HD',
            'SOUND/PFDATA/X3_Music.mus','UnlimitedCommunity/Resources.ini'])
        assert runtime_resources(game/'d3d9.dll')['UNLIMITED_BUILD'].rstrip(b'\0') == b'1.1.2'
        print('PASS default, missing, conflicting, malformed and multiple choice', flush=True)


def detection(args):
    # Hard links avoid copying the distribution. Fixtures never write to these files.
    with tempfile.TemporaryDirectory(dir=args.work) as tmp:
        root = Path(tmp)
        game = fixture(root, args.stock)
        setup = root / EXE
        setup.hardlink_to(args.output / EXE)
        for key in ('none', 'pure', 'xtreme'):
            if key != 'none':
                filename = NAMES[key] + '.zip'
                (root / filename).hardlink_to(args.output / filename)
            # Force an early exit after detection. Only the empty folder case
            # installs here, both ZIPs are tested together by controls().
            opts = [] if key == 'none' else ['/PACKAGE=missing.zip']
            text = install(setup, game, args.work / ('detect-'+key+'.log'),
                           *opts, fail=bool(opts))
            assert 'Verified resource package:' not in text
            for kind, name in NAMES.items():
                assert f'Detected {name} = {int(kind == key)}' in text
            if key != 'none':
                (root / filename).unlink()
        print('PASS no archive, Pure alone, Xtreme alone', flush=True)


def check_guides(work):
    """Check the installer and both optional downloads against their catalogs."""
    docs = HUD.parents[1] / 'docs'
    guides = docs / 'installation'
    manager = EXE.replace(' ', '-')
    entries = (docs / 'checksums/v1.1.2.txt').read_text(encoding='ascii').splitlines()
    assert [line.split('  ')[1] for line in entries] == [manager, 'Unlimited-Installation-Guides-1.1.2.zip']
    shortcuts = {p.name: p.read_text(encoding='ascii').splitlines()[1].removeprefix('URL=')
                 for p in guides.glob('*.url')}
    links = {'pure': 'PURE-360.url', 'xtreme': 'XTREME.url'}
    assert set(shortcuts) == {'DOWNLOAD.url', 'SHA256-GITHUB.url', *links.values()}
    assert shortcuts['DOWNLOAD.url'].endswith('/releases/download/v1.1.2/' + manager)
    assert shortcuts['SHA256-GITHUB.url'].endswith('/releases/download/v1.1.2/SHA256SUMS.txt')
    packages = {}
    file_ids = set()
    for key, shortcut in links.items():
        url = shortcuts[shortcut]
        match = re.fullmatch(r'https://drive\.google\.com/file/d/([\w-]+)/view(?:\?.*)?', url)
        assert match and match[1] not in file_ids, shortcut
        file_ids.add(match[1])
        with (work / (key + '.txt')).open(encoding='ascii') as catalog:
            size, checksum = catalog.readline().strip().split('|')
        packages[key] = (url, f'{int(size) / 1e9:.2f} GB', checksum)
    languages = sorted(guides.glob('README.??.txt'))
    assert len(languages) == 12
    for path in [guides / 'README.md', *languages]:
        text = path.read_text(encoding='utf-8-sig')
        assert set(re.findall(r'[\w.-]+\.url\b', text, re.I)) == set(shortcuts), path
        assert 'https://jdownloader.org/download/index' in text, path
        for key, (url, size, checksum) in packages.items():
            name = NAMES[key]
            assert any(name in line and size in line for line in text.splitlines()), (path, name)
            if path.suffix == '.txt':
                assert f'{name}.zip\n{url}\nSHA-256   {checksum}' in text, (path, name)
            else:
                assert f'[**{name}**]({url})' in text and checksum in text, (path, name)
        executables = set(re.findall(r'[\w.-]+\.exe\b', text, re.I))
        assert manager in executables and executables <= {manager, 'speed.exe'}, path
    for path in (docs.parent / 'README.md', docs / 'player-guide.md', docs / 'releases/v1.1.2.md'):
        text = path.read_text(encoding='utf-8-sig')
        for key, (url, size, _) in packages.items():
            assert any(url in line and NAMES[key] in line and size in line
                       for line in text.splitlines()), (path, key)


def repair(args):
    """An up-to-date runtime alone must not suppress the rest of the install."""
    with tempfile.TemporaryDirectory(dir=args.work) as tmp:
        game = fixture(Path(tmp), args.stock)
        runtime = game / 'd3d9.dll'
        copy(args.work / 'd3d9.dll', runtime)
        settings = game / 'NFSMW-Unlimited.ini'
        settings.write_bytes(b'[Audio]\r\nX360Music=0\r\n')
        original = {p: digest(p) for p in (settings, runtime)}
        essentials = (
            'dinput8.dll', 'Xidi.32.dll', 'SDL3.dll', 'GLOBAL/MWU_PadPrompts.tpk',
            'GLOBAL/UnlimitedXboxTextures.bin', 'UnlimitedCommunity/Discx/UnlimitedDiscx.dll',
            'UnlimitedCommunity/MaterialOcclusion.bin', 'UnlimitedCommunity/SolarOccluders.bin',
            'UnlimitedCommunity/SolarOccluders360.bin',
        )
        text = install(args.output / EXE, game, args.work / 'repair.log')
        assert 'Verified resource package:' not in text
        assert all(digest(p) == expected for p, expected in original.items())
        for name in essentials:
            assert (game / name).stat().st_size > 0, name
        assert not any((game / path).exists() for path in HEAVY)
        print('PASS Manager restored missing essentials and preserved settings', flush=True)


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Enable assertions')
    parser = argparse.ArgumentParser()
    for arg in ('output','work','stock','hud'):
        parser.add_argument(arg,type=lambda value: Path(value).resolve(strict=True))
    parser.add_argument('--run',nargs='+',choices=['controls','pure','xtreme','detection','repair'],default=[])
    args = parser.parse_args()
    check_guides(args.work)
    data = {k:inventory(k,args.output,args.work) for k in NAMES}
    assert data['pure'].items() < data['xtreme'].items()
    for key in args.run:
        if key == 'repair':
            repair(args)
        elif key == 'detection':
            detection(args)
        elif key == 'controls':
            controls(args)
        else:
            verify(args,data,key)
