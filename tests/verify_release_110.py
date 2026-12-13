from pathlib import Path
import csv
import hashlib
import shutil
import subprocess
import tempfile

import argparse

if not __debug__:
    raise RuntimeError('Assertions must be enabled')
parser = argparse.ArgumentParser(description='Verify the published Compact and Console Update packages in a temporary directory.')
for option in ('release', 'stock-hud', 'retail', 'reference', 'engine-input'):
    parser.add_argument('--'+option, type=Path, required=True)
args = parser.parse_args()
repo = Path(__file__).resolve().parents[1]
release = args.release.resolve(strict=True)
logs = release / 'qa'
logs.mkdir(exist_ok=True)
scratch = logs
original = args.stock_hud.resolve(strict=True)
retail = args.retail.resolve(strict=True)
live = bundle = args.reference.resolve(strict=True)
prebuilt = live / 'd3d9.dll'
hevc = live / 'MOVIES_HEVC'
hd_assets = list(csv.reader((repo / 'installer/upscaled-hud-checksums.tsv').open(), delimiter='\t'))
engines = sorted(args.engine_input.glob('*.gin'))
samples = ('ealogo_spanish_pal.vp6', 'blacklist_01_spanish_pal.vp6')
assert engines and hd_assets


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)


def seed(target):
    for name, _, _ in hd_assets:
        copy(original / name, target / name)
    for name in ('speed.exe', 'TRACKS/STREAML2RA.BUN', *(f'SOUND/ENGINE/{p.name}' for p in engines)):
        copy(retail / name, target / name)
    for name in samples:
        copy(retail / 'MOVIES' / name, target / 'MOVIES' / name)


def install(exe, target, label):
    log = logs / f'installation-{label}.log'
    options = ['/CURRENTUSER', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/SP-', '/NORESTART',
               f'/DIR={target}', f'/LOG={log}', '/LANG=es']
    package = release
    subprocess.run([str(package / exe), *options], check=True, timeout=900,
                   creationflags=subprocess.CREATE_NO_WINDOW)
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    assert 'Installation process succeeded.' in text, text[-3000:]
    print(f'{label}: Inno Setup completed', flush=True)


def verify_common(target):
    backup = target / 'UnlimitedCommunity/BeforeUnlimited'
    for name, stock, hd in hd_assets:
        assert digest(target / name) == hd.lower(), name
        assert digest(backup / name) == stock.lower(), name
    assert digest(backup / 'speed.exe') == digest(retail / 'speed.exe')
    assert digest(target / 'd3d9.dll') == digest(prebuilt) == '6c2c139db7da29349f4ad781b5653b0ef77256e4a53e9358879adce5ce8ce06b'
    assert digest(target / 'speed.exe') == 'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
    assert not (target / 'NativeMaterials.dxilpack').exists()
    assert list(target.rglob('*.exe')) and all(p.name.lower()=='speed.exe' for p in target.rglob('*.exe'))
    for name in ('MaterialOcclusion.bin','RoadSurfaces.bin','SolarOccluders.bin','SolarOccluders360.bin',
                 'AmbientOcclusion/GFSDK_SSAO_D3D11.win32.dll','AmbientOcclusion/GFSDK_SSAO_D3D12.win32.dll'):
        assert digest(target / 'UnlimitedCommunity' / name)==digest(live / 'UnlimitedCommunity' / name),name
    assert digest(target / 'Xidi.ini')==digest(live / 'Xidi.ini')
    assert (target / 'TRACKS/STREAML2X6.BUN').stat().st_size==532663556
    print('PASS PC 1.3, D3D9 controller build, road, solar, material AO and track',flush=True)
    assert digest(target / 'GLOBAL/MWU_PadPrompts.tpk') == digest(repo / 'third-party/controllers/MWU_PadPrompts.tpk')
    for name in ['Xidi.32.dll', 'SDL3.dll', 'dinput8.dll']:
        assert digest(target / name) == digest(repo / 'third-party/controllers' / name)
    expected = {'ealogo_spanish_pal.mp4': digest(hevc/'ealogo_spanish_pal.mp4')}
    videos = {p.name: digest(p) for p in (target/'MOVIES_HEVC').glob('*.mp4')}
    assert videos == expected, set(videos)^set(expected)
    print(f'PASS {len(videos)} localized HEVC files, {len(set(videos.values()))} unique videos',flush=True)
    for path in (hevc/'codec').rglob('*'):
        if path.is_file():
            assert digest(target / 'MOVIES_HEVC' / path.relative_to(hevc)) == digest(path), path.name
    assert (target / 'UnlimitedCommunity/World360.dll').is_file()
    d = Path('UnlimitedCommunity/Discx/UnlimitedDiscx.dll')
    assert digest(target / d) == digest(live / d)
    notice = (target / 'UnlimitedCommunity/ReleaseNotice.txt').read_text(encoding='utf-8-sig')
    assert notice.splitlines()[0] == 'Most Wanted Unlimited 1.1.0'
    assert b'1.1.0-beta' not in (target / 'd3d9.dll').read_bytes()
    assert '«Muy difícil» en Carrera rápida es experimental.' in notice and 'Very Hard in Quick Race is experimental.' in notice
    assert not (target / 'GLOBAL/UnlimitedTextures.bin').is_file()
    assert {p.name for p in (target / 'MOVIES_HD').glob('*.vp6')} <= {samples[1]}
    for name in ('X3_Music.mpf', 'X3_Music.mus'):
        assert not (target / 'SOUND/PFDATA' / name).is_file()
    for name in samples:
        assert digest(target / 'MOVIES' / name) == digest(retail / 'MOVIES' / name)


def run_compact(target):
    manifest = repo / 'docs/checksums/v1.1.0.txt'
    for line in manifest.read_text().splitlines():
        checksum, filename = line.split()
        assert digest(release / filename) == checksum, filename
    seed(target)
    install('NFSMW-Unlimited-Compact-Setup.exe', target, 'compact')
    verify_common(target)
    config = target / 'NFSMW-Unlimited.ini'
    with config.open('ab') as f:
        f.write(b'\r\n; isolated update preservation check\r\n')
    copy(bundle / 'MOVIES_HD' / samples[1], target / 'MOVIES_HD' / samples[1])
    keep = [config, target / 'speed.exe', target / 'GLOBAL/UnlimitedXboxTextures.bin',
            target / 'MOVIES_HD' / samples[1]]
    before = {p: digest(p) for p in keep}
    prompt = target / 'GLOBAL/MWU_PadPrompts.tpk'
    prompt.unlink()
    copy(retail/'d3d9.dll', target/'d3d9.dll')
    assert digest(target/'d3d9.dll') != digest(prebuilt)
    install('NFSMW-Unlimited-Console-Update.exe', target, 'console')
    assert before == {p: digest(p) for p in keep}
    verify_common(target)
    print('Compact + Console Update: exact runtime, experimental notice, verified HEVC and controller assets, preserved settings and VP6.', flush=True)


with tempfile.TemporaryDirectory(prefix='unlimited-110-qa-', dir=scratch) as fixture:
    run_compact(Path(fixture))
