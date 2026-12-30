"""Build reproducible data-only ZIP64 archives and private Manager catalogs."""
import argparse
from collections import Counter
from hashlib import file_digest, sha256
import json
from pathlib import Path
import re
import zipfile
import sys

INSTALLER = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(INSTALLER))
from compile_textures import HEADER, RECORD
from stage_console_audio import check_music
from stage_console_movies import pc_header
from stage_standard import engine_files

BLOCK = 1024 * 1024


def digest(path):
    with path.open('rb') as src:
        return file_digest(src, 'sha256').hexdigest()


def require(flag, reason):
    if not flag:
        raise ValueError(reason)


def graphics(root):
    for name in ('UnlimitedXboxTextures.bin', 'GLOB36B.LZC', 'INGAM36A.BUN',
                 'DYNTEX36.BIN', 'ATTRIBUTE360.BIN', 'ATTRIBX36ALT.BIN', 'XenonEffects.tpk'):
        yield 'graphics', root, Path('GLOBAL', name), '-', None
    for folder, pattern, count in [('FX', 'U36[0LST]/*.o', 72),
                                    ('FRONTEND/PLATFORMS/Unlimited360', '*.BIN', 5)]:
        paths = sorted((root / folder).glob(pattern))
        require(len(paths) == count, folder)
        for path in paths:
            yield 'graphics', root, path.relative_to(root), '-', None
    yield 'graphics', root, Path('TRACKS/STREAML2X6.BUN'), '-', \
        '17929677ee21330d0141ca704d32befa0648111ca4d0f192627c1636bb431e31'


def texture_edges(path, count):
    with path.open('rb') as source:
        head = HEADER.unpack(source.read(HEADER.size))
        require(head == (b'ULTX', 1, count, path.stat().st_size), path)
        records = RECORD.iter_unpack(source.read(RECORD.size * count))
        result = {item[0]: max(item[4:6]) for item in records}
        require(len(result) == count, path)
        return result


def check_asphalt(root):
    console = texture_edges(root / 'GLOBAL/UnlimitedXboxTextures.bin', 722)
    remaster = texture_edges(root / 'UnlimitedCommunity/RoadSurfaces.bin', 42)
    require(max(console.values()) == 2048 and all(console.get(key) == 2048 for key in remaster),
            'Expected all 42 road maps in the 360 bank at 2048 px')
    require(Counter(remaster.values()) == {8192: 40, 4096: 2}, 'Unexpected remastered road maps')


def xtreme_textures(root, full):
    bank = Path('GLOBAL/UnlimitedTextures.bin')
    require((full / bank).stat().st_size == 2106528592, bank)
    require(max(texture_edges(full / bank, 921).values()) == 8192, bank)
    yield 'textures', full, bank, '-', None
    yield 'textures', root, Path('UnlimitedCommunity/RoadSurfaces.bin'), '-', None


def hd_interface(root):
    hud = (INSTALLER / 'upscaled-hud-checksums.tsv').read_text(encoding='ascii').splitlines()
    require(len(hud) == len({row.split('\t')[0].casefold() for row in hud}) == 295, 'HUD')
    for row in hud:
        name, before, after = row.split('\t')
        yield 'hud', root, Path(name), before, after


def vehicles(full, stock):
    cars = Counter()
    for file in sorted((full / 'CARS').rglob('*.BIN')):
        name = file.relative_to(full)
        if file.name.upper() not in ('GEOMETRY.BIN', 'TEXTURES.BIN', 'VINYLS.BIN'):
            continue
        before = digest(stock / name)
        after = digest(file)
        if before != after:
            cars[file.name.upper()] += 1
            yield 'cars', full, name, before, after
    require(cars == {'GEOMETRY.BIN': 84, 'TEXTURES.BIN': 83, 'VINYLS.BIN': 42}, cars)


def audio(root, full, stock):
    check_music(full / 'SOUND/PFDATA', stock / 'SOUND/PFDATA', 'X3_Music')
    for ext in ('mpf', 'mus'):
        yield 'music', full, Path('SOUND/PFDATA/X3_Music.' + ext), '-', None
    sounds, manifest = engine_files(root)
    require(len(sounds) == 79 and sha256(manifest).hexdigest() ==
            '7a623fc0ec10d191d38b9a88db4693aac4bfee142e34ddf2c83b130268b1630b', 'Xbox GIN')
    for line in manifest.decode('ascii').splitlines():
        name, before, after = line.split(chr(9))
        yield 'engine', root, Path(name), before, after


def films(full, remastered):
    movies = json.loads((full / 'MOVIES_HEVC/integration-verified.json').read_text(
        encoding='utf-8-sig'))['files']
    require(len(movies) == 69 and len({row['video_sha256'] for row in movies}) == 32, 'Movies')
    for row in sorted(movies, key=lambda item: item['filename']):
        name = row['filename']
        require(re.fullmatch(r'[\w.-]+\.mp4', name, re.ASCII) and
                row['companion'].lower() == name[:-4].lower() + '.vp6', name)
        source = full / 'MOVIES_HD' / row['companion']
        with source.open('rb') as stream:
            pc_header(stream, source.stat().st_size, False)
        if remastered:
            yield 'movies', full, Path('MOVIES_HEVC', name), '-', row['video_sha256']
        yield 'movies', full, Path('MOVIES_HD', row['companion']), '-', row['companion_sha256']


def inventory(root, full, stock, xtreme):
    # Keep a single source of truth for both packages. The 42 original asphalt
    # maps are already in the 722-entry bank. The separate bank is 4K/8K.
    check_asphalt(root)
    yield from graphics(root)
    yield 'graphics', root, Path('UnlimitedCommunity/SolarOccluders360.bin'), '-', None
    yield from audio(root, full, stock)
    if xtreme:
        yield from xtreme_textures(root, full)
    yield from hd_interface(root)
    yield from vehicles(full, stock)
    yield from films(full, xtreme)


def build(key, name, entries, output, work):
    path = output / (name + '.zip')
    tmp = path.with_suffix('.zip.part')
    seen, files, rows = {}, {}, []
    with zipfile.ZipFile(tmp, 'w', allowZip64=True) as archive:
        for group, root, rel, original, expected in entries:
            src = root / rel
            target = rel.as_posix()
            require(not rel.is_absolute() and '..' not in rel.parts and
                    re.fullmatch(r'[\w .()/-]+', target, re.ASCII) and
                    src.resolve().is_relative_to(root.resolve()), rel)
            require(target.lower() not in files, target)
            expected = expected or digest(src)
            if expected not in seen:
                checksum = sha256()
                # ZIP_STORED and a fixed timestamp let Manager stream a verified
                # extent without trusting archive names, links or extraction paths.
                with archive.open(zipfile.ZipInfo(target), 'w', force_zip64=True) as dest:
                    offset = archive.fp.tell()
                    with src.open('rb') as stream:
                        while chunk := stream.read(BLOCK):
                            dest.write(chunk)
                            checksum.update(chunk)
                    length = archive.fp.tell() - offset
                require(length > 0 and checksum.hexdigest() == expected, f'Unexpected data: {src}')
                seen[expected] = (target, offset, length)
            else:
                require(digest(src) == expected, src)
            stored, offset, size = seen[expected]
            files[target.lower()] = dict(path=target, source=stored, sha256=expected, group=group)
            rows.append('|'.join([group, str(rel), original, expected, str(offset), str(size)]))
        archive.writestr(zipfile.ZipInfo('inventory.json'), json.dumps(
            dict(package=name, resources=list(files.values())), indent=2).encode('ascii'))
    checksum = digest(tmp)
    header = f'{tmp.stat().st_size}|{checksum}'
    tmp.replace(path)
    (work / (key + '.txt')).write_bytes(('\r\n'.join([header, *rows]) + '\r\n').encode('ascii'))
    print(name, header, len(seen), Counter(x['group'] for x in files.values()), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('reference', 'full', 'stock', 'output', 'work'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--only', choices=('pure', 'xtreme'))
    args = parser.parse_args()
    for key, name in [('pure', 'Pure 360 Package'), ('xtreme', 'Xtreme Package')]:
        if args.only and key != args.only:
            continue
        entries = list(inventory(args.reference, args.full, args.stock, key == 'xtreme'))
        build(key, name, entries, args.output, args.work)
