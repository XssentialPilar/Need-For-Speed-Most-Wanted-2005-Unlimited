"""Combine locally supplied Most Wanted vehicle data into a native CARS overlay."""

import argparse
from collections import Counter
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path

from compile_textures import chunks


PART = struct.Struct("<II")
TEXTURE = struct.Struct("<6I")
PACK = 0xB3300000
PACK_INDEX = 0xB3310000
TEXTURE_KEYS = 0x33310002
TEXTURE_OFFSETS = 0x33310003
PIXEL_GROUP = 0xB3320000
PIXELS = 0x33320002
SHARED_GEOMETRY = {
    "BRAKES", "PLATES", "ROOF", "SPOILER", "SPOILER_CARRERA", "SPOILER_HATCH",
    "SPOILER_PORSCHES", "WHEELS",
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def geometry_parts(data):
    sections = list(chunks(data, 0, len(data)))
    (first, last), = [(start, end) for tag, start, end in sections if tag == 0x134003]
    parts = [key for key, _ in PART.iter_unpack(data[first:last])]
    if not parts:
        raise ValueError("Invalid geometry part index")
    return Counter(parts)


def texture_index(data):
    if PART.unpack_from(data) != (PACK, len(data) - 8):
        raise ValueError("Invalid outer texture pack")

    position = 8
    tag, length = PART.unpack_from(data, position)
    while tag == 0:
        position += 8 + length
        tag, length = PART.unpack_from(data, position)
    if tag != PACK_INDEX:
        raise ValueError("Missing texture index")

    sections = {tag: (start, end) for tag, start, end in
                chunks(data, position + 8, position + 8 + length)}
    start, end = sections[TEXTURE_OFFSETS]
    rows = {}
    for entry in range(start, end, TEXTURE.size):
        row = TEXTURE.unpack_from(data, entry)
        key, offset, size, decoded, _, _ = row
        if key in rows or offset < position + 8 + length or not size or offset + size > len(data) or not decoded:
            raise ValueError(f"Invalid texture entry {key:08x}")
        rows[key] = (entry, row)
    start, end = sections[TEXTURE_KEYS]
    keys = [key for key, _ in PART.iter_unpack(data[start:end])]
    if not rows or len(keys) != len(rows) or set(keys) != rows.keys():
        raise ValueError("Inconsistent texture index")
    return rows


def compose_texture_pack(stock, upgrade):
    stock_rows, upgrade_rows = texture_index(stock), texture_index(upgrade)
    processed = stock_rows.keys() & upgrade_rows.keys()
    if not processed:
        raise ValueError("No compatible texture entries")
    sections = {tag: (start, end) for tag, start, end in chunks(stock, 0, len(stock))}
    first = min(row[1] for _, row in stock_rows.values())
    if sections[PIXELS][0] > first or sections[PACK][1] != len(stock):
        raise ValueError("Invalid stock pixel area")
    output = bytearray(stock[:first])
    for key, (entry, original) in sorted(stock_rows.items(), key=lambda item: item[1][1][1]):
        source = upgrade if key in processed else stock
        _, row = upgrade_rows[key] if key in processed else (entry, original)
        _, offset, size, decoded, stride, flags = row
        data = source[offset:offset + size]
        if data.startswith(b"JDLZ"):
            if len(data) < 16:
                raise ValueError(f"Truncated JDLZ record {key:08x}")
            expanded, packed = PART.unpack_from(data, 8)
            if expanded != decoded or not 16 <= packed <= size:
                raise ValueError(f"Invalid JDLZ record {key:08x}")
        output.extend(bytes(-len(output) % 64))
        TEXTURE.pack_into(output, entry, key, len(output), size, decoded, stride, flags)
        output.extend(data)
    output.extend(bytes(-len(output) % 128))
    for tag in (PACK, PIXEL_GROUP, PIXELS):
        start, _ = sections[tag]
        struct.pack_into("<I", output, start - 4, len(output) - start)
    if texture_index(output).keys() != stock_rows.keys():
        raise ValueError("Repacked texture IDs differ from the original")
    list(chunks(output, 0, len(output)))
    return output, len(processed), sorted(stock_rows.keys() - processed)


def add_file(output, game, relative, incoming, manifest):
    original = (game / relative).read_bytes()
    if relative.endswith("GEOMETRY.BIN"):
        parts = geometry_parts(original)
        if parts != geometry_parts(incoming):
            raise ValueError(f"Part and LOD IDs changed: {relative}")
        result, coverage, retained = incoming, len(parts), []
    else:
        result, coverage, retained = compose_texture_pack(original, incoming)
    target = output / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(result)
    manifest.append({
        "path": relative, "original": sha(original), "sha256": sha(result),
        "replaced_ids": coverage, "retained_ids": [f"{value:08x}" for value in retained],
    })


def add_zip(output, game, archive, filename, manifest):
    added = set()
    pattern = re.compile(rf"(?:.+/)?CARS/([A-Z0-9_]+)/{re.escape(filename)}$", re.I)
    with zipfile.ZipFile(archive) as package:
        for member in package.infolist():
            match = pattern.fullmatch(member.filename)
            if not match:
                continue
            name = match[1].upper()
            if name in added:
                raise ValueError(f"Duplicate {filename} for {name}")
            add_file(output, game, f"CARS/{name}/{filename}", package.read(member), manifest)
            added.add(name)
    return added


def stage(game, models, textures, vinyls, output):
    originals = {entry.name.upper() for entry in (game / "CARS").iterdir()
                 if entry.is_dir() and (entry / "GEOMETRY.BIN").is_file()}
    output.mkdir(parents=True, exist_ok=False)
    manifest = []
    geometry = add_zip(output, game, models, "GEOMETRY.BIN", manifest)
    if geometry != originals - SHARED_GEOMETRY:
        raise ValueError(f"Geometry coverage differs from PC 1.3: {sorted(geometry ^ (originals - SHARED_GEOMETRY))}")
    body_textures = add_zip(output, game, textures, "TEXTURES.BIN", manifest)
    vinyl_count = 0
    for path in sorted(vinyls.glob("*/VINYLS.BIN")):
        model = path.parent.name.upper()
        if model in geometry and (game / "CARS" / model / "VINYLS.BIN").is_file():
            add_file(output, game, f"CARS/{model}/VINYLS.BIN", path.read_bytes(), manifest)
            vinyl_count += 1
    if not vinyl_count:
        raise ValueError("No 1024px vinyl packs match the installed cars")
    add_file(output, game, "CARS/TEXTURES.BIN", (vinyls / "TEXTURES.BIN").read_bytes(), manifest)
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"{len(geometry)} vehicle models, {len(body_textures)} vehicle texture packs, {vinyl_count} vinyl packs")
    print(f"Original vehicle textures without an HRTC pack: {', '.join(sorted(geometry - body_textures))}")
    for file in manifest:
        if file["retained_ids"]:
            print(f"{file['path']}: retained stock IDs {', '.join(file['retained_ids'])}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("game", "models", "textures", "vinyls", "output"):
        parser.add_argument(argument, type=Path)
    stage(**vars(parser.parse_args()))
