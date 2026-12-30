"""Check Standard 1.1.1 on disposable PC 1.3 fixtures against a clean Compact 1.1.0 installation."""

import argparse
import csv
import ctypes
import hashlib
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile


REPO = Path(__file__).resolve().parents[1]
COMMUNITY = Path('UnlimitedCommunity')
BACKUP = COMMUNITY / 'BeforeUnlimited'
NOTICE = COMMUNITY / 'ReleaseNotice.txt'
# Git may convert line endings in these repository files between checkouts.
# Keep comparison byte-exact for backups, local edits and every other file.
CHECKOUT_TEXT = {
    NOTICE, Path('NFSMW-Unlimited.ini'), Path('NFSMW_XenonEffects.ini'), Path('Xidi.ini'),
    COMMUNITY / 'Unlimited-LICENSE.txt', COMMUNITY / 'SplitScreen-LICENSE.txt',
    COMMUNITY / 'NFSMW_XenonEffects-LICENSE.txt',
    COMMUNITY / 'AmbientOcclusion/AMD-CACAO-LICENSE.txt',
    COMMUNITY / 'AmbientOcclusion/AMD-CACAO-NOTICES.txt',
    COMMUNITY / 'AmbientOcclusion/NVIDIA-HBAOPlus-LICENSE.txt',
    *(COMMUNITY / 'ControllerLicenses' / name for name in (
        'Boost.txt', 'Hookshot.txt', 'NFS-XtendedInput.txt', 'SDL3.txt', 'Xidi-SDL.txt', 'XstdBitSet.txt')),
}
CONFLICT = Path('GLOBAL/InGameMemoryFile.bin')
TRACK = Path('TRACKS/STREAML2RA.BUN')
ALTERNATE = Path('TRACKS/STREAML2X6.BUN')
OPENING = Path('MOVIES/ealogo_spanish_pal.vp6')
OPENING_HD = Path('MOVIES_HD/ealogo_spanish_pal.vp6')
OPENING_4K = Path('MOVIES_HEVC/ealogo_spanish_pal.mp4')
RUNTIME = Path('d3d9.dll')
SPEED = Path('speed.exe')
RETAIL_SHA = '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c'
LAA_SHA = 'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
PREVIOUS_SHA = '6c2c139db7da29349f4ad781b5653b0ef77256e4a53e9358879adce5ce8ce06b'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def fixture_digest(name, path):
    if name not in CHECKOUT_TEXT:
        return digest(path)
    data = path.read_bytes().replace(b'\r\n', b'\n')
    assert b'\r' not in data, (name, 'Unexpected carriage return')
    return hashlib.sha256(data).hexdigest()


def files(root):
    return {p.relative_to(root): p for p in root.rglob('*') if p.is_file()}


def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def runtime_resources(path):
    """Read the private build ID and console resources as data without initializing the DLL."""
    api = ctypes.WinDLL('kernel32', use_last_error=True)
    ptr, string, dword = ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_uint32
    load = ctypes.WINFUNCTYPE(ptr, string, ptr, dword)(('LoadLibraryExW', api))
    find = ctypes.WINFUNCTYPE(ptr, ptr, ptr, ptr)(('FindResourceW', api))
    size = ctypes.WINFUNCTYPE(dword, ptr, ptr)(('SizeofResource', api))
    resource = ctypes.WINFUNCTYPE(ptr, ptr, ptr)(('LoadResource', api))
    lock = ctypes.WINFUNCTYPE(ptr, ptr)(('LockResource', api))
    release = ctypes.WINFUNCTYPE(ctypes.c_int, ptr)(('FreeLibrary', api))
    module = load(str(path), None, 0x02 | 0x20)
    assert module, path
    values = {}
    try:
        for key in ('UNLIMITED_BUILD', 201, 202, 203):
            entry = find(module, string(key) if isinstance(key, str) else key, 10)
            assert entry, (path, key)
            count = size(module, entry)
            data = lock(resource(module, entry))
            assert count and data, (path, key)
            values[key] = ctypes.string_at(data, count)
    finally:
        release(module)
    return values


def check_version(setup, runtime, previous):
    command = (
        '$v = [Diagnostics.FileVersionInfo]::GetVersionInfo($env:MW_STANDARD_TEST_SETUP); '
        '($v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart, $v.FilePrivatePart) -join "."; '
        '$v.FileDescription'
    )
    metadata = subprocess.check_output(
        ['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', command],
        env={**os.environ, 'MW_STANDARD_TEST_SETUP': str(setup)},
        creationflags=subprocess.CREATE_NO_WINDOW, text=True).splitlines()
    assert len(metadata) >= 2 and metadata[0] == '1.1.1.0' and 'Standard' in metadata[1], metadata
    old, new = runtime_resources(previous), runtime_resources(runtime)
    assert old.pop('UNLIMITED_BUILD').rstrip(b'\0') == b'1.1.0'
    assert new.pop('UNLIMITED_BUILD').rstrip(b'\0') == b'1.1.1'
    assert old == new, 'Console effects, materials or platform lights changed'
    print('PASS Standard 1.1.1 Setup metadata, runtime ID and three console resources', flush=True)


def reference_manifest(reference, retail, runtime, stock, hd, engines):
    # Both clean fixtures contain the same stock inputs. Compare every installed file,
    # including auxiliary libraries, licenses, shaders, codecs and original backups.
    expected = {name: fixture_digest(name, path) for name, path in files(reference).items()}
    assert expected[RUNTIME] == PREVIOUS_SHA
    assert expected[SPEED] == LAA_SHA and expected[BACKUP / SPEED] == RETAIL_SHA
    assert digest(retail / SPEED) == RETAIL_SHA
    assert len(stock) == 295 and CONFLICT in stock
    for name in stock:
        assert expected[name] == hd[name] and expected[BACKUP / name] == stock[name], name
    changed = []
    for name in engines:
        original = digest(retail / name)
        if expected[name] != original:
            assert expected[BACKUP / name] == original, name
            changed.append(name)
    assert len(engines) == 160 and len(changed) == 87, (len(engines), len(changed))
    for profile in ('U360', 'U36L', 'U36T', 'U36S'):
        assert len(list((reference / 'FX' / profile).glob('*.o'))) == 18, profile
    assert len(list((reference / 'FRONTEND/PLATFORMS/Unlimited360').glob('*.BIN'))) == 5
    assert (reference / ALTERNATE).stat().st_size == 532663556
    assert expected[TRACK] == digest(retail / TRACK) != expected[ALTERNATE]
    assert expected[OPENING] == digest(retail / OPENING)
    # The old installer only shipped the sidecar. The 119-frame VP6 supplies
    # the matching localized audio and clock used by the game's movie stream.
    assert expected[OPENING_4K] == 'd230fff045d30ae869fc068b4bb54fb256eb22a68ebc1fbaab72dccfce62511d'
    expected[OPENING_HD] = 'cbb87cd530bc3e83fe1e5737af54971e028ba4c7f4ecd53d6d91917edde4e987'
    for name in ('ATTRIBUTE360.BIN', 'ATTRIBX36ALT.BIN', 'DYNTEX36.BIN', 'GLOB36B.LZC',
                 'INGAM36A.BUN', 'UnlimitedXboxTextures.bin', 'XenonEffects.tpk'):
        assert Path('GLOBAL') / name in expected, name
    for name in ('World360.dll', 'World360.ini', 'World360/Xbox360Stuff-LICENSE.txt',
                 'NFSMW_XenonEffects.asi', 'Discx/UnlimitedDiscx.dll', 'Discx/Source/ffmpeg-6.1.6.tar.xz',
                 'MaterialOcclusion.bin', 'RoadSurfaces.bin', 'SolarOccluders.bin', 'SolarOccluders360.bin',
                 'AmbientOcclusion/GFSDK_SSAO_D3D11.win32.dll', 'AmbientOcclusion/GFSDK_SSAO_D3D12.win32.dll'):
        assert COMMUNITY / name in expected, name
    for name in ('ealogo_spanish_pal.mp4', 'codec/avcodec-62.dll', 'codec/avformat-62.dll', 'codec/avutil-60.dll'):
        assert Path('MOVIES_HEVC') / name in expected, name
    for name in ('Xidi.ini', 'Xidi.32.dll', 'dinput8.dll', 'SDL3.dll', 'GLOBAL/MWU_PadPrompts.tpk'):
        assert expected[Path(name)] == fixture_digest(Path(name), REPO / 'third-party/controllers' / Path(name).name), name
    for name in ('GLOBAL/UnlimitedTextures.bin', 'SOUND/PFDATA/X3_Music.mus',
                 'SOUND/PFDATA/X3_Music.mpf', 'NativeMaterials.dxilpack'):
        assert Path(name) not in expected, name
    assert {name for name in expected if name.suffix.lower() == '.exe'} == {SPEED, BACKUP / SPEED}
    expected[RUNTIME] = digest(runtime)
    for name in (NOTICE, Path('NFSMW-Unlimited.ini')):
        expected[name] = fixture_digest(name, REPO / 'installer' / name.name)
    return expected, changed


def install(setup, target, logs, label, *options):
    log = logs / f'standard-{label}.log'
    print(f'Installing {label} fixture with log {log}', flush=True)
    result = subprocess.run(
        [str(setup), '/CURRENTUSER', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/SP-', '/NORESTART',
         f'/DIR={target}', f'/LOG={log}', '/LANG=es', *options],
        timeout=900, creationflags=subprocess.CREATE_NO_WINDOW)
    assert log.is_file(), (label, result.returncode, 'Setup did not create the requested log', log)
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    assert result.returncode == 0 and 'Installation process succeeded.' in text, (label, result.returncode, text[-2000:])
    assert (target / 'UnlimitedMusic').is_dir()
    assert not list((target / COMMUNITY).glob('Setup*-*')), 'Staging files left behind'
    assert '1.1.1' in (target / NOTICE).read_text(encoding='utf-8-sig').splitlines()[0]
    return text


def compare(target, expected, label, local_edits=()):
    actual = files(target)
    missing = expected.keys() - actual.keys()
    extra = actual.keys() - expected.keys()
    assert not missing and not extra, (label, 'missing', sorted(missing)[:10], 'extra', sorted(extra)[:10])
    for name, path in actual.items():
        checksum = digest(path) if name in local_edits else fixture_digest(name, path)
        assert checksum == expected[name], (label, name, checksum, expected[name])
    print(f'PASS {label} matched {len(expected)} file paths and SHA-256 values', flush=True)


def check_minimal(setup, runtime, retail, logs):
    """Exercise the other global name, a changed timestamp and absent optional data."""
    with tempfile.TemporaryDirectory(prefix='mw111-') as scratch:
        target = Path(scratch) / 'Édition PC'
        (target / 'TRACKS').mkdir(parents=True)
        (target / 'GLOBAL').mkdir()
        alternate_global = target / 'GLOBAL/GlobalB.lzc'
        alternate_global.write_bytes(b'fixture')
        image = bytearray((retail / SPEED).read_bytes())
        pe = int.from_bytes(image[0x3c:0x40], 'little')
        image[pe + 8] ^= 1
        (target / SPEED).write_bytes(image)
        text = install(setup, target, logs, 'minimal', '/MERGETASKS=!hdhud')
        assert 'HD HUD skipped by user.' in text and 'stock PC track archive is missing' in text
        assert 'Kept missing or unavailable engine sound' in text
        assert alternate_global.read_bytes() == b'fixture' and (target / SPEED).read_bytes() == image
        for name in (CONFLICT, ALTERNATE, BACKUP / SPEED, OPENING_HD, OPENING_4K):
            assert not (target / name).exists(), name
        assert not list((target / 'SOUND/ENGINE').glob('*.gin'))
        assert digest(target / RUNTIME) == digest(runtime)
        for name in ('Xidi.32.dll', 'dinput8.dll', 'SDL3.dll', 'GLOBAL/MWU_PadPrompts.tpk'):
            assert digest(target / name) == digest(REPO / 'third-party/controllers' / Path(name).name)
        print('PASS timestamp variant, alternate global, HUD opt-out and missing optional inputs', flush=True)


def check_import(setup, runtime, retail, logs, vp6):
    """Check the UHD pairing and optional steps when an earlier executable backup differs."""
    with tempfile.TemporaryDirectory(prefix='mw111-') as scratch:
        target = Path(scratch) / 'Vídeo'
        movies = Path(scratch) / 'Import'
        (target / 'TRACKS').mkdir(parents=True)
        (target / 'GLOBAL').mkdir()
        (target / 'GLOBAL/GLOBALB.BUN').write_bytes(b'fixture')
        copy(retail / SPEED, target / SPEED)
        backup = target / BACKUP / SPEED
        backup.parent.mkdir(parents=True)
        altered = bytearray((target / SPEED).read_bytes())
        altered[-1] ^= 1  # Same length as the known original, different SHA-256.
        backup.write_bytes(altered)
        copy(retail / OPENING, target / OPENING)
        copy(vp6, movies / OPENING.name)
        optional = ('GLOBAL/UnlimitedTextures.bin', 'SOUND/PFDATA/X3_Music.mus',
                    'SOUND/PFDATA/X3_Music.mpf', 'MOVIES_HD/custom_pal.vp6')
        for name in optional:
            path = target / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(b'keep existing optional file')
        text = install(setup, target, logs, 'import', '/MERGETASKS=!hdhud', f'/HDMOVIES={movies}')
        assert 'Verified HD assets installed: 1' in text
        assert 'Large address mode skipped, invalid or unavailable backup:' in text
        assert 'stock PC track archive is missing' in text  # Track handling still ran after LAA.
        assert digest(target / SPEED) == RETAIL_SHA and backup.read_bytes() == altered
        assert digest(target / OPENING_HD) == digest(vp6) and not (target / BACKUP / OPENING_HD).exists()
        assert digest(target / OPENING_4K) == 'd230fff045d30ae869fc068b4bb54fb256eb22a68ebc1fbaab72dccfce62511d'
        assert digest(target / OPENING) == digest(retail / OPENING)
        assert digest(target / RUNTIME) == digest(runtime)
        for name in optional:
            assert (target / name).read_bytes() == b'keep existing optional file', name
        print('PASS explicit VP6 import, matching 4K sidecar, altered backup and original executable retained', flush=True)


def main():
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('setup', 'runtime', 'reference', 'retail', 'stock-hud', 'logs'):
        parser.add_argument('--' + key, type=Path, required=True)
    parser.add_argument('--opening-vp6', type=Path, help='Also test explicit import of the approved 119-frame VP6')
    args = parser.parse_args()
    setup, runtime, reference, retail, original = (
        p.resolve(strict=True) for p in (args.setup, args.runtime, args.reference, args.retail, args.stock_hud))
    logs = args.logs.resolve()
    if any(logs.is_relative_to(folder) for folder in (reference, retail, original)):
        parser.error('Specify a log directory outside the source games')
    logs.mkdir(exist_ok=True, parents=True)
    check_version(setup, runtime, reference / RUNTIME)
    with (REPO / 'installer/upscaled-hud-checksums.tsv').open(encoding='utf-8-sig') as table:
        rows = list(csv.reader(table, delimiter='\t'))
    stock = {Path(name): before.lower() for name, before, _ in rows}
    hd = {Path(name): after.lower() for name, _, after in rows}
    engines = sorted(p.relative_to(retail) for p in (retail / 'SOUND/ENGINE').glob('*.gin'))
    expected, changed = reference_manifest(reference, retail, runtime, stock, hd, engines)
    print(f'PASS reference inventory of {len(expected)} files and {len(changed)} engine replacements', flush=True)

    def seed(target):
        for name in stock:
            copy(original / name, target / name)
        for name in (SPEED, TRACK, OPENING, *engines):
            copy(retail / name, target / name)

    # Keep the installation path short. A single fixture is live at any time.
    with tempfile.TemporaryDirectory(prefix='mw111-') as scratch:
        target = Path(scratch) / 'Prueba estándar'
        seed(target)
        install(setup, target, logs, 'clean')
        compare(target, expected, 'clean, 295 HUD, 87 engine changes, 72 shaders, track, controllers and HEVC')

        # Reuse that tree for an update from the old runtime with local changes.
        update = expected.copy()
        copy(reference / RUNTIME, target / RUNTIME)
        copy(reference / NOTICE, target / NOTICE)
        update[BACKUP / RUNTIME] = PREVIOUS_SHA
        local_edits = (Path('NFSMW-Unlimited.ini'), Path('Xidi.ini'), COMMUNITY / 'World360.ini',
                       Path('NFSMW_XenonEffects.ini'), CONFLICT, ALTERNATE, changed[0],
                       OPENING_HD, OPENING_4K)
        for name in local_edits:
            path = target / name
            path.parent.mkdir(exist_ok=True, parents=True)
            with path.open('ab') as stream:
                stream.write(b'\r\n; keep local changes\r\n')
            update[name] = digest(path)
        (target / 'GLOBAL/MWU_PadPrompts.tpk').unlink()
        copy(retail / changed[1], target / changed[1])
        text = install(setup, target, logs, 'update')
        assert 'HD HUD skipped' in text and CONFLICT.name in text
        # Only the old runtime above needs a backup. The controller DLLs match
        # the payload, and the missing prompt has no prior file to back up.
        runtime_files = {RUNTIME, Path('dinput8.dll'), Path('Xidi.32.dll'), Path('SDL3.dll'),
                         Path('GLOBAL/MWU_PadPrompts.tpk')}
        for name in expected:
            if name not in runtime_files and BACKUP not in name.parents and (target / BACKUP / name).is_file():
                update.setdefault(BACKUP / name, expected[name])
        compare(target, update, 'update, local files, repaired prompt, engine, settings and original backups', local_edits)

    with tempfile.TemporaryDirectory(prefix='mw111-') as scratch:
        target = Path(scratch) / 'HUD modificado'
        seed(target)
        conflict = expected.copy()
        conflict.update(stock)
        for name in stock:
            del conflict[BACKUP / name]
        (target / CONFLICT).write_bytes(b'local HUD')
        conflict[CONFLICT] = digest(target / CONFLICT)
        (target / OPENING_4K).parent.mkdir()
        (target / OPENING_4K).write_bytes(b'custom video')
        conflict[OPENING_4K] = digest(target / OPENING_4K)
        del conflict[OPENING_HD]
        track = target / TRACK
        track.chmod(stat.S_IREAD)
        try:
            text = install(setup, target, logs, 'conflict')
            assert 'HD HUD skipped' in text and CONFLICT.name in text
            assert 'Kept local opening' in text
            assert track.stat().st_file_attributes & stat.FILE_ATTRIBUTE_READONLY
            compare(target, conflict, 'modified HUD, custom opening and read-only stock track')
        finally:
            if track.exists():
                track.chmod(stat.S_IWRITE)

    check_minimal(setup, runtime, retail, logs)
    if args.opening_vp6:
        check_import(setup, runtime, retail, logs, args.opening_vp6.resolve(strict=True))


if __name__ == '__main__':
    main()
