"""Re-use the audited console payload of a clean 1.1.0 reference installation."""
import argparse
import hashlib
from pathlib import Path
import shutil

from stage_console_audio import check_gin


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as source:
        for block in iter(lambda: source.read(1024 * 1024), b''):
            result.update(block)
    return result.hexdigest()


def group_digest(entries):
    result = hashlib.sha256()
    for name, path in sorted(entries.items()):
        result.update(name.encode('ascii') + b'\0' + bytes.fromhex(digest(path)))
    return result.hexdigest()


def console_files(root):
    files = {name: root / 'GLOBAL' / name for name in (
        'UnlimitedXboxTextures.bin', 'GLOB36B.LZC', 'INGAM36A.BUN', 'DYNTEX36.BIN',
        'ATTRIBUTE360.BIN', 'ATTRIBX36ALT.BIN')}
    for name in ('World360.dll', 'World360.ini', 'World360/Xbox360Stuff-LICENSE.txt'):
        files['WorldRenderer/' + Path(name).name] = root / 'UnlimitedCommunity' / name
    for profile in ('U360', 'U36L', 'U36S', 'U36T'):
        for path in (root / 'FX' / profile).glob('*.o'):
            files[f'WorldRenderer/FX/{profile}/{path.name}'] = path
    for path in (root / 'FRONTEND/PLATFORMS/Unlimited360').glob('*.bin'):
        files['ConsolePlatforms/' + path.name] = path
    return files


def engine_files(root):
    files = {}
    lines = []
    backup = root / 'UnlimitedCommunity/BeforeUnlimited/SOUND/ENGINE'
    for original in sorted(backup.glob('*.gin')):
        current = root / 'SOUND/ENGINE' / original.name
        sound = check_gin(current)
        lines.append(f'SOUND\\ENGINE\\{original.name}\t{digest(original)}\t{sound}\n')
        files[sound + '.xgin'] = current
    return files, ''.join(lines).encode('ascii')


def extras(stage):
    files = {name: stage / name for name in (
        'MaterialOcclusion.bin', 'RoadSurfaces.bin', 'SolarOccluders.bin', 'SolarOccluders360.bin')}
    for folder in ('Discx', 'MOVIES_HEVC'):
        for path in (stage / folder).rglob('*'):
            if path.is_file():
                files[path.relative_to(stage).as_posix()] = path
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'delta', 'stage'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    if digest(args.delta) != '62202b1b3d7afb3ca8b285d326a06e6a3abe063a22fc58127737c2ce63199849':
        raise ValueError('Unexpected console track delta')
    sounds, manifest = engine_files(args.source)
    if hashlib.sha256(manifest).hexdigest() != '7a623fc0ec10d191d38b9a88db4693aac4bfee142e34ddf2c83b130268b1630b':
        raise ValueError('Expected all 87 original and replacement engine pairs from a clean installation')
    console = console_files(args.source)
    for name, source in {**console, **sounds, 'ConsoleTrack.ups': args.delta}.items():
        target = args.stage / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        if name.endswith('.xgin') and digest(target) != target.stem:
            raise ValueError(f'Engine sound changed during staging: {source.name}')
    if group_digest({name: args.stage / name for name in console}) != 'd323fb54547090bbe024f76700b993d6487cbc2b6610c849ba510535a37e4239':
        raise ValueError('Unexpected console bank, vault, renderer, shader or platform data')
    if group_digest(extras(args.stage)) != 'ea5d7fc52622e77b296e16c8e8c7c71eae1d664b43c0d841378ced0f3e2cd71d':
        raise ValueError('Unexpected lighting, road, DISCX, codec or opening data')
    (args.stage / 'console-engine-checksums.tsv').write_bytes(manifest)
    print('Verified Standard assets including all engine pairs, console shader profiles, lighting and HEVC')


if __name__ == '__main__':
    main()
