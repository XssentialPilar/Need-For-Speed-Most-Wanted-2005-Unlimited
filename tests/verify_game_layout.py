"""Run PC 1.3 installation checks against the x86 private DLL on disposable files.

python -B tests/verify_game_layout.py --retail Juego
Optional --delta Install-Part-3.ups --alternative TRACKS/STREAML2X6.BUN
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import tempfile


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def repacked(original, pe):
    """Repack raw sections at 512-byte alignment while retaining each RVA."""
    image = bytearray(original[:0x1000])
    struct.pack_into('<I', image, pe + 60, 0x200)
    for i in range(struct.unpack_from('<H', image, pe + 6)[0]):
        section = pe + 24 + 224 + 40 * i
        size, offset = struct.unpack_from('<II', original, section + 16)
        data = original[offset:offset + size].rstrip(b'\0')
        padded = (len(data) + 511) & ~511
        struct.pack_into('<II', image, section + 16, padded, len(image))
        image.extend(data.ljust(padded, b'\0'))
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--retail', type=Path, required=True)
    parser.add_argument('--delta', type=Path)
    parser.add_argument('--alternative', type=Path)
    args = parser.parse_args()
    if bool(args.delta) != bool(args.alternative) or not __debug__:
        parser.error('Use --delta and --alternative together and leave assertions enabled.')
    original = (args.retail / 'speed.exe').read_bytes()
    assert hashlib.sha256(original).hexdigest() == '80774c2e5d619b4f120b48d4462896fd504c263399d203a238769cffde1d253c'
    repo = Path(__file__).resolve().parents[1]
    pe = struct.unpack_from('<I', original, 0x3c)[0]
    section = pe + 24 + 224
    with tempfile.TemporaryDirectory(prefix='Unlimited-layout-') as temp:
        root = Path(temp)
        dll = root / 'unlimited-setup-private.dll'
        probe = root / 'probe.exe'
        compile_c = ['i686-w64-mingw32-clang.exe', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror']
        subprocess.run([*compile_c, '-nostdlib', '-shared', '-fno-stack-protector',
                        '-Wl,--entry,_DllMain@12', 'installer/native/setup_private.c', 'installer/native/setup_private.def',
                        '-lkernel32', '-lbcrypt', '-lgdi32', '-o', dll], cwd=repo, check=True)
        subprocess.run([*compile_c, '-municode', '-static', 'tests/installer/setup_probe.c', '-o', probe],
                       cwd=repo, check=True)

        def test(label, result, *cmd):
            actual = subprocess.run([probe, dll, *cmd], timeout=180,
                                    creationflags=subprocess.CREATE_NO_WINDOW).returncode
            assert actual == result, (label, actual, result)
            print('PASS', label, flush=True)

        game = root / 'Copia de prueba á'
        speed = game / 'speed.exe'
        (game / 'GLOBAL').mkdir(parents=True)
        test('instrument dispatch, including another loaded module', 0, 'tables', 'test')
        test('missing executable', 3, 'check', game)
        speed.mkdir()
        test('speed.exe path cannot be read as a file', 5, 'check', game)
        speed.rmdir()
        speed.write_bytes(original)
        test('missing tracks', 4, 'check', game)
        (game / 'TRACKS').mkdir()
        test('missing global', 4, 'check', game)
        (game / 'GLOBAL/GlobalB.lzc').write_bytes(b'fixture')
        test('busy game file', 2, 'busy', game, speed)
        (game / 'GLOBAL/GLOBALB.BUN').mkdir()
        test('original with alternate global filename', 0, 'check', str(game) + '\\')
        test('verified original LAA conversion', 0, 'laa', speed)
        assert sha256(speed) == 'bde12bdd158b7f861078ad4527f5a656f34c6068e4a2120f28044f92f0fa158c'
        test('LAA', 0, 'check', game)
        image = repacked(original, pe)
        image[pe + 8] ^= 1
        image.extend(b'local metadata')
        speed.write_bytes(image)
        test('realigned raw data, identical mapping', 0, 'check', game)
        test('unrecognized whole image preserved', 1, 'laa', speed)
        assert speed.read_bytes() == image
        for name, offset, value in [
            ('wrong NT offset', 0x3c, 4096),
            ('moved code', section + 12, 0x2000),
            ('altered code', 0x1100, 0),
            ('incorrect alignment', pe + 60, 0x300),
            ('overlapping tables and code', section + 40 + 20, 0x1000),
            ('overlapping data and tables', section + 80 + 20, 0x490000),
            ('unwritable data', section + 80 + 36, 0x40000040),
            ('truncated data', section + 80 + 16, 0x23000),
            ('truncated virtual region', section + 80 + 8, 0x23000),
            ('misplaced tables', section + 40 + 20, 0x491000),
            ('race RPM dispatch mismatch', 0x4a2264, 0x57d130),
            ('Drag RPM dispatch mismatch', 0x4a2620, 0),
            ('bad resource offset', section + 120 + 20, 0xfffff000),
        ]:
            changed = bytearray(original)
            struct.pack_into('<I', changed, offset, value)
            assert changed != original
            speed.write_bytes(changed)
            test(name, 1, 'check', game)
        if args.delta:
            source = game / 'TRACKS/STREAML2RA.BUN'
            dest = game / 'TRACKS/STREAML2X6.BUN'
            shutil.copyfile(args.retail / 'TRACKS' / source.name, source)
            before = sha256(source)
            source.chmod(stat.S_IREAD)
            try:
                dest.write_bytes(b'user track')
                test('retain existing output', 1, 'track', source, args.delta, dest)
                test('no progress on existing output', 1, 'track-progress', source, args.delta, dest)
                assert dest.read_bytes() == b'user track'
                dest.unlink()
                test('read-only track source', 0, 'track', source, args.delta, dest)
                assert sha256(dest) == sha256(args.alternative)
                dest.unlink()
                test('synchronous write and readback progress', 0, 'track-progress', source, args.delta, dest)
                assert sha256(dest) == sha256(args.alternative)
                assert sha256(source) == before and not source.stat().st_mode & stat.S_IWRITE
            finally:
                source.chmod(stat.S_IWRITE)
            dest.unlink()
            with source.open('r+b') as stream:
                first = stream.read(1)
                stream.seek(0)
                stream.write(bytes([first[0] ^ 1]))
            test('incompatible stock track', 1, 'track', source, args.delta, dest)
            assert not dest.exists()
            test('stop progress at invalid stock CRC', 1, 'track-progress', source, args.delta, dest)
            assert not dest.exists()


if __name__ == '__main__':
    main()
