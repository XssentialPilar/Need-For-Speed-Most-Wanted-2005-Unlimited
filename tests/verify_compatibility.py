"""Install the development Runtime and HD builds into disposable PC 1.3 fixtures."""
import argparse
import csv
import hashlib
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import tempfile


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('builds', 'retail', 'stock-hud', 'hd'):
        parser.add_argument('--' + key, type=Path, required=True)
    parser.add_argument('--movie', type=Path, help='Optional valid localized HD VP6 sample')
    parser.add_argument('--runtime', type=Path, help='Expected d3d9.dll in both packages')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    with (repo / 'installer/upscaled-hud-checksums.tsv').open(encoding='utf-8-sig') as stream:
        manifest = list(csv.reader(stream, delimiter='\t'))
    stock = {name: before for name, before, _ in manifest}
    hd = {name: after for name, _, after in manifest}
    assert len(stock) == len(manifest) == 295
    runtime = (args.builds / 'NFSMW-Unlimited-Runtime-Setup.exe').resolve(strict=True)
    embedded = (args.builds / 'NFSMW-Unlimited-Setup.exe').resolve(strict=True)
    original = (args.retail / 'speed.exe').read_bytes()
    assert hashlib.sha256(original).hexdigest() == '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c'
    pe = struct.unpack_from('<I', original, 0x3c)[0]

    def snapshot(root):
        return {name: digest(root / name) if (root / name).is_file() else None for name in stock}

    with tempfile.TemporaryDirectory(prefix='Unlimited-QA-') as folder:
        root = Path(folder)
        target = root / 'Copia de prueba'
        backup = target / 'UnlimitedCommunity/BeforeUnlimited'
        for name in stock:
            (target / name).parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(args.stock_hud / name, target / name)
        assert snapshot(target) == stock
        speed = target / 'speed.exe'
        ini = target / 'NFSMW-Unlimited.ini'
        ini.write_bytes(b'[Graphics]\r\nFrameLimit=40\r\n')
        user_settings = ini.read_bytes()

        def run(label, exe, *options, reject=False):
            log = root / (label + '.log')
            command = [exe, '/CURRENTUSER', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/SP-', '/NORESTART',
                       f'/DIR={target}', f'/LOG={log}', '/LANG=es', *options]
            result = subprocess.run(command, timeout=300, creationflags=subprocess.CREATE_NO_WINDOW)
            text = log.read_text(encoding='utf-8-sig', errors='replace')
            if reject:
                assert result.returncode != 0 and not (target / 'd3d9.dll').exists(), text[-1200:]
                assert 'Failed to proceed to next wizard page' in text, text[-1200:]
            else:
                assert result.returncode == 0 and 'Installation process succeeded.' in text, text[-1200:]
                assert (target / 'd3d9.dll').stat().st_size
                if args.runtime:
                    assert digest(target / 'd3d9.dll') == digest(args.runtime)
                for name in ('SDL3.dll', 'dinput8.dll', 'Xidi.32.dll', 'Xidi.ini'):
                    assert digest(target / name) == digest(repo / 'third-party/controllers' / name)
            assert ini.read_bytes() == user_settings
            print('PASS', label, flush=True)
            return text

        for label, offset in [('code-change', 0x1100), ('different-layout', pe + 52),
                              ('bad-section', pe + 24 + 224 + 12)]:
            image = bytearray(original)
            image[offset] ^= 1
            speed.write_bytes(image)
            run(label, runtime, reject=True)
            assert speed.read_bytes() == image
        speed.write_bytes(original[:-1024])
        run('truncated', runtime, reject=True)
        assert snapshot(target) == stock

        variant = bytearray(original)
        variant[pe + 8] ^= 1
        speed.write_bytes(variant)
        conflict = target / 'GLOBAL/InGameMemoryFile.bin'
        conflict.write_bytes(b'local changes')
        before = snapshot(target)
        movies = root / 'VP6'
        movies.mkdir()
        (movies / 'invalid_pal.vp6').write_bytes(b'invalid')
        (target / 'MOVIES').mkdir()
        (target / 'MOVIES/invalid_pal.vp6').write_bytes(b'original')
        if args.movie:
            shutil.copyfile(args.movie, movies / args.movie.name)
            shutil.copyfile(args.retail / 'MOVIES' / args.movie.name, target / 'MOVIES' / args.movie.name)
        log = run('external-conflict', runtime, f'/HDHUD={args.hd.resolve()}', f'/HDMOVIES={movies}')
        assert 'HD HUD skipped' in log and 'InGameMemoryFile.bin' in log and 'Optional VP6 skipped' in log
        assert not (target / 'MOVIES_HD/invalid_pal.vp6').exists()
        if args.movie:
            assert digest(target / 'MOVIES_HD' / args.movie.name) == digest(args.movie)
            protected = target / 'MOVIES_HD' / args.movie.name
            protected.write_bytes(b'protected replacement')
            try:
                protected.chmod(stat.S_IREAD)
                log = run('protected-vp6', runtime, f'/HDMOVIES={movies}')
                assert 'Optional VP6 skipped, file unavailable' in log
                assert protected.read_bytes() == b'protected replacement'
            finally:
                protected.chmod(stat.S_IWRITE)
        assert snapshot(target) == before and speed.read_bytes() == variant
        variant.extend(b'additional metadata')
        variant[0x48ffff] ^= 1  # file alignment padding beyond the virtual code
        speed.write_bytes(variant)
        assert 'HD HUD skipped' in run('embedded-conflict', embedded)
        assert snapshot(target) == before and speed.read_bytes() == variant
        shutil.copyfile(args.stock_hud / conflict.relative_to(target), conflict)
        late = target / manifest[-1][0]
        late.unlink()
        before = snapshot(target)
        assert 'HD HUD skipped' in run('last-file-missing', embedded)
        assert snapshot(target) == before
        shutil.copyfile(args.stock_hud / manifest[-1][0], late)
        try:
            late.chmod(stat.S_IREAD)
            assert 'HD HUD skipped' in run('read-only', embedded)
        finally:
            late.chmod(stat.S_IWRITE)
        assert 'HD HUD skipped by user' in run('opt-out', embedded, '/MERGETASKS=!hdhud')
        assert snapshot(target) == stock and not any(snapshot(backup).values())
        assert speed.read_bytes() == variant

        speed.write_bytes(original)
        try:
            speed.chmod(stat.S_IREAD)
            log = run('protected-exe', runtime, f'/HDHUD={movies}')
            assert 'invalid external source' in log and 'read-only speed.exe' in log
            assert speed.read_bytes() == original and snapshot(target) == stock
        finally:
            speed.chmod(stat.S_IWRITE)
        assert 'files queued: 295' in run('clean-embedded', embedded)
        assert snapshot(target) == hd and snapshot(backup) == stock
        assert (backup / 'speed.exe').read_bytes() == original
        assert digest(speed) == 'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
        assert 'already installed: 295' in run('reinstall', embedded)
        shutil.copyfile(args.stock_hud / manifest[-1][0], late)
        assert 'files queued: 1' in run('mixed-known', runtime, f'/HDHUD={args.hd.resolve()}')
        assert snapshot(target) == hd and snapshot(backup) == stock
        assert not list((target / 'UnlimitedCommunity').glob('SetupAssets-*'))
        print('PASS preserved settings, verified originals and all 295 HD files')


if __name__ == '__main__':
    main()
