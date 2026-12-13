"""Find native diffuse-to-normal bindings and stage real inputs for the material AO baker."""

import argparse
from collections import defaultdict
from io import BytesIO
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

from compile_console_materials import unpack_jdlz
from compile_textures import FOURCC, UNCOMPRESSED, chunks, game_hash, mip_size, read_dds
from remaster_texture_bank import bank, metadata, pixels, solid_materials, stock_tables


OFFSET = struct.Struct("<6I")


def compressed_textures(path, selected, names):
    data = path.read_bytes()
    if data[:4] != struct.pack("<I", 0xb3300000):
        return
    for tag, first, last in chunks(data, 0, len(data)):
        if tag != 0x33310003 or (last - first) % OFFSET.size:
            continue
        for key, offset, compressed, length, _, _ in OFFSET.iter_unpack(data[first:last]):
            if key not in selected or not (0 <= offset < len(data) and 16 <= compressed <= len(data) - offset):
                continue
            block = data[offset:offset + compressed]
            if block[:4] != b"JDLZ":
                continue
            try:
                payload = unpack_jdlz(block)
            except (ValueError, IndexError, struct.error):
                continue
            if len(payload) != length or length < 156:
                continue
            info = payload[-156:]
            identifier, = struct.unpack_from("<I", info, 36)
            width, height = struct.unpack_from("<2H", info, 68)
            fmt, = struct.unpack_from("<I", info, 144)
            if identifier != key or not (4 <= width <= 2048 and 4 <= height <= 2048):
                continue
            if fmt not in UNCOMPRESSED and fmt not in FOURCC:
                continue
            size = mip_size(width, height, fmt, 1)
            if size > len(payload) - 156:
                continue
            name = info[12:36].split(b"\0", 1)[0].decode("ascii", errors="replace")
            names.setdefault(key, name)
            if fmt in UNCOMPRESSED:
                frame = Image.frombytes("RGBA", (width, height), payload[:size], "raw", "BGRA")
            else:
                header = struct.pack("<31I", 124, 0x81007, height, width, size, 0, 1,
                                     *([0] * 11), 32, 4, fmt, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
                with Image.open(BytesIO(b"DDS " + header + payload[:size])) as dds:
                    frame = dds.convert("RGBA")
            yield key, frame


def prepared_normal(frame, family):
    dimensions = tuple(1 << (min(edge, 1024).bit_length() - 1) for edge in frame.size)
    if min(dimensions) < 4:
        return None
    if frame.size != dimensions:
        frame = frame.resize(dimensions, Image.Resampling.BOX)
    raw = np.asarray(frame.convert("RGBA"))
    normals_rgb = raw[..., :3].astype(np.float32) / 127.5 - 1
    lengths = np.linalg.norm(normals_rgb, axis=-1)
    opaque = raw[..., 3] > 42
    valid = opaque & (normals_rgb[..., 2] > 0.22) & (lengths > 0.72) & (lengths < 1.25)
    coverage = np.count_nonzero(valid) / max(1, np.count_nonzero(opaque))
    minimum_coverage = 0.55 if family == "vehicle" else 0.96
    # Retain forward-facing tangent normal maps with measurable surface detail.
    if (coverage < minimum_coverage or np.count_nonzero(valid) < 256
            or np.std(normals_rgb[valid, :2]) < 0.007):
        return None
    pixels_rgba = raw.copy()
    pixels_rgba[..., 3] = np.where(valid, 255, 0)
    return Image.fromarray(pixels_rgba)


def stage(game, seed, output):
    output.mkdir(parents=True, exist_ok=True)
    geometry = {
        "track": ((game / "TRACKS" / name for name in ("STREAML2RA.BUN", "STREAML2X6.BUN")), {1, 3}),
        "vehicle": (sorted((game / "CARS").glob("*/GEOMETRY.BIN")), {4}),
    }
    candidates = defaultdict(set)
    for family, (paths, effects) in geometry.items():
        for path in paths:
            for diffuse, effect, maps in solid_materials(path):
                if effect in effects and maps.get("normal"):
                    candidates[(family, diffuse)].add(maps["normal"])
    # The legacy binder only has a diffuse key. Ambiguous normal bindings need a separate material identity.
    by_diffuse = defaultdict(set)
    for (_, diffuse), normals in candidates.items():
        by_diffuse[diffuse].update(normals)

    entries = json.loads(seed.read_text(encoding="utf-8"))["materials"]
    existing = {game_hash(item["diffuse"]) for item in entries}
    for item in entries:
        for channel in ("normal", "height", "ao"):
            if channel in item:
                item[channel] = str((seed.parent / item[channel]).resolve())
    names = metadata()
    needed = {next(iter(normals)) for key, normals in by_diffuse.items() if len(normals) == 1 and key not in existing}
    assets = {key: asset for key, asset in bank(game / "GLOBAL" / "UnlimitedXboxTextures.bin").items()
              if key in needed}
    authored = Path(__file__).resolve().parents[1] / "Complex Installation" / "ModData" / "Textures"
    for folder, name in (("GLOBALTEXTURESPC", "UNIVERSAL_TIRE_N"), ("INGAMETEXTURESPC", "DAMAGE0_N")):
        key = game_hash(name)
        path = authored / folder / f"{name}.dds"
        if key in needed and key not in assets and path.is_file():
            assets[key] = read_dds(path)
            names.setdefault(key, name)
    packs = sorted((game / "CARS").glob("*/TEXTURES.BIN"))
    for source in [game / "TRACKS" / "STREAML2RA.BUN", game / "TRACKS" / "STREAML2X6.BUN", *packs]:
        for key, asset, name, _ in stock_tables(source):
            if name:
                names.setdefault(key, name)
            if key in needed:
                assets.setdefault(key, asset)
    # Dedicated vehicle packs contain separately JDLZ-compressed texture records.
    vehicle_images = {}
    for source in packs:
        for key, frame in compressed_textures(source, needed - assets.keys() - vehicle_images.keys(), names):
            vehicle_images[key] = frame

    directory = output / "normal-maps"
    directory.mkdir(exist_ok=True)
    source_masks = {}
    counts = defaultdict(int)
    audit = []
    for (family, diffuse), normals in sorted(candidates.items()):
        if diffuse in existing or len(normals) != 1 or len(by_diffuse[diffuse]) != 1:
            continue
        normal = next(iter(normals))
        # Vehicle atlases can contain unused UV islands filled with transparent or invalid normals.
        source_key = (family, normal)
        if source_key not in source_masks:
            frame = vehicle_images.get(normal)
            asset = assets.get(normal)
            if frame is None and asset:
                frame = pixels(asset)
            prepared = prepared_normal(frame, family) if frame else None
            source_masks[source_key] = None
            if prepared is not None:
                filename = directory / f"{family}-{normal:08x}.png"
                prepared.save(filename)
                source_masks[source_key] = (filename, max(prepared.size))
        source = source_masks[source_key]
        if source is None:
            continue
        filename, edge = source
        entries.append({"diffuse": f"0x{diffuse:08x}", "normal": str(filename.resolve()), "green": "up",
                        "radius": min(24, max(8, edge // 40)), "strength": 1.2,
                        "validity": "alpha", "wrap": family == "track"})
        existing.add(diffuse)
        counts[family] += 1
        audit.append({"family": family, "diffuse": f"{diffuse:08x}", "name": names.get(diffuse),
                      "normal": f"{normal:08x}", "normal_name": names.get(normal)})
    (output / "catalog.json").write_text(json.dumps({"materials": entries}, indent=2), encoding="utf-8")
    (output / "coverage.json").write_text(json.dumps({"added": dict(counts), "materials": audit}, indent=2),
                                          encoding="utf-8")
    print(f"Catalogued {counts['track']} track materials and {counts['vehicle']} vehicle materials.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("game", "seed", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    stage(args.game, args.seed, args.output)
