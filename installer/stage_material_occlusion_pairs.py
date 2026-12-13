"""Complete audited tangent-normal bindings in the track, showroom and vehicle catalogs."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image

from bake_material_occlusion import encode_mask, horizon_mask, reconstruct_height
from compile_console_materials import unpack_jdlz
from compile_textures import game_hash, read_dds, write_pack
from remaster_texture_bank import bank, metadata, pixels, solid_materials, stock_tables
from stage_material_cracks import previous_mask
from stage_material_occlusion_catalog import compressed_textures, prepared_normal


def inventory(game):
    tracks = [game / "TRACKS" / name for name in ("STREAML2RA.BUN", "STREAML2X6.BUN", "L2RA.BUN")]
    platforms = sorted((game / "FRONTEND" / "PLATFORMS").rglob("*.BIN"))
    vehicles = sorted((game / "CARS").glob("*/GEOMETRY.BIN"))
    files = {"track": (tracks, (0, 1, 3)), "showroom": (platforms, (0, 1, 3)),
             "vehicle": (vehicles, (4,))}
    uses = Counter()
    bindings = Counter()
    for family, (paths, techniques) in files.items():
        for path in paths:
            for diffuse, effect, maps in solid_materials(path):
                if diffuse and effect in techniques:
                    normal = maps.get("normal", 0)
                    uses[family, diffuse] += 1
                    if normal:
                        bindings[family, diffuse, normal] += 1
    return uses, bindings, tracks + platforms


def source_textures(game, paths, needed, names, scratch):
    global_path = game / "GLOBAL"
    xbox = bank(global_path / "UnlimitedXboxTextures.bin")
    primary = bank(global_path / "UnlimitedTextures.bin")
    assets = defaultdict(list)
    for source in (primary, xbox):
        for key in needed & source.keys():
            assets[key].append((source[key], source[key].source.name))

    structure = Path(__file__).resolve().parents[1] / "Complex Installation" / "ModData" / "Textures"
    for path in sorted(structure.rglob("*.dds")):
        if (key := game_hash(path.stem)) in needed:
            assets[key].append((read_dds(path), path.name))

    car_sources = sorted((game / "CARS").glob("*/TEXTURES.BIN"))
    found_stock = set()
    regular = [*paths, global_path / "GLOBALA.BUN", global_path / "GLOBALB.BUN",
               global_path / "GLOBALB.LZC", global_path / "GLOB36B.LZC",
               global_path / "INGAMEA.BUN", *car_sources]
    for path in regular:
        if not path.is_file():
            continue
        with path.open("rb") as stream:
            compressed = stream.read(4) == b"JDLZ"
        if compressed:
            expanded = scratch / f"{path.parent.name}-{path.name}"
            expanded.write_bytes(unpack_jdlz(path.read_bytes(), max_output=128*1024*1024))
            source = expanded
        else:
            source = path
        for key, asset, name, _ in stock_tables(source):
            if name:
                names.setdefault(key, name)
            if key in needed and key not in found_stock:
                found_stock.add(key)
                assets[key].append((asset, str(path.relative_to(game))))

    frames = {}
    for path in car_sources:
        for key, image in compressed_textures(path, needed - frames.keys(), names):
            frames[key] = (image, str(path.relative_to(game)))
    return assets, frames


def new_key(diffuse, normal, occupied):
    digest = hashlib.blake2s(f"{diffuse:08x}:{normal:08x}".encode(), digest_size=4).digest()
    key = int.from_bytes(digest, "little")
    while not key or key in occupied:
        key = (key + 1) & 0xffffffff
    occupied.add(key)
    return key


def bake_normal(frame, family, normal):
    prepared = prepared_normal(frame, family)
    if prepared is None:
        return None
    validity = np.asarray(prepared.getchannel("A")) > 127
    height = reconstruct_height(prepared, "up", validity)
    # The rear tread is a repeating tile with a much flatter authored normal.
    rear_tread = normal == game_hash("TREADR_N")
    if rear_tread:
        height *= 2.0
    radius = min(24, max(8, max(prepared.size) // 40))
    mask = horizon_mask(height, radius, 1.2, family != "vehicle" or rear_tread, validity)
    return mask if np.count_nonzero(mask < 250) >= 32 else None


def stage(game, previous, output):
    output.mkdir(parents=True, exist_ok=True)
    inherited_pairs = []
    textures = bank(previous, inherited_pairs)
    original = dict(textures)
    pairs = {(diffuse, normal): mask for diffuse, normal, mask in inherited_pairs}
    baseline = len(original)
    uses, bindings, sources = inventory(game)
    by_diffuse = defaultdict(set)
    for _, diffuse, normal in bindings:
        by_diffuse[diffuse].add(normal)
    work = {identity for identity in bindings
            if identity[1] not in original or len(by_diffuse[identity[1]]) > 1}
    needs = {normal for _, _, normal in work}
    names = metadata()
    occupied = textures.keys() | by_diffuse.keys() | {diffuse for _, diffuse in uses}
    records = []
    with TemporaryDirectory(dir=output, prefix="native-ao-") as temp:
        scratch = Path(temp)
        assets, vehicle_frames = source_textures(game, sources, needs, names, scratch)
        baked = {}
        for family, diffuse, normal in sorted(work):
            label = {"family": family, "diffuse": f"{diffuse:08x}", "normal": f"{normal:08x}",
                     "name": names.get(diffuse), "normal_name": names.get(normal),
                     "mesh_bindings": bindings[family, diffuse, normal]}
            if (diffuse, normal) in pairs:
                continue
            identity = (family == "vehicle", normal)
            if identity not in baked:
                best = None
                vehicle = vehicle_frames.get(normal)
                if vehicle:
                    b = bake_normal(vehicle[0], family, normal)
                    if b is not None:
                        best = (b, vehicle[1])
                if best is None:
                    for asset, source in assets[normal]:
                        visibility = bake_normal(pixels(asset), family, normal)
                        if visibility is not None:
                            best = (visibility, source)
                            break
                baked[identity] = best
            candidate = baked[identity]
            if candidate is None:
                status = "no_valid_relief" if assets[normal] or normal in vehicle_frames else "source_missing"
                records.append(dict(label, result=status))
                continue
            mask, source = candidate
            if len(by_diffuse[diffuse]) > 1:
                key = new_key(diffuse, normal, occupied)
                if diffuse in original:
                    height, width = mask.shape
                    mask = np.minimum(mask, previous_mask(original[diffuse], (width, height)))
                pairs[diffuse, normal] = key
            else:
                key = diffuse
            textures[key] = encode_mask(mask, scratch / f"{key:08x}.l8")
            records.append(dict(label, mask=f"{key:08x}", source=source, result="paired" if key != diffuse else "diffuse"))

        temporary_pack = scratch / "MaterialOcclusion.bin"
        write_pack(textures, temporary_pack, [(d, n, m) for (d, n), m in pairs.items()])
        temporary_pack.replace(output / temporary_pack.name)

    families = {}
    for family in ("track", "showroom", "vehicle"):
        ids = {d for f, d in uses if f == family}
        with_normal = {d for f, d, n in bindings if f == family and n}
        in_pairs = {d for d, _ in pairs}
        families[family] = {
            "diffuse_ids": len(ids), "ids_with_normal_bindings": len(with_normal),
            "ids_with_masks": len(ids & (textures.keys() | in_pairs)),
            "without_material_masks": [f"{d:08x}" for d in sorted(ids - textures.keys() - in_pairs)],
        }
    outcomes = dict(Counter(entry["result"] for entry in records))
    audit = {"baseline": baseline, "total_masks": len(textures), "pair_count": len(pairs),
             "outcomes": outcomes, "families": families, "bindings": records}
    (output / "coverage.json").write_text(json.dumps(audit, indent=2), encoding="utf-8")
    print(f"{baseline} -> {len(textures)} masks; {len(pairs)} exact pairs. {outcomes}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for parameter in ("game", "previous", "output"):
        parser.add_argument(parameter, type=Path)
    stage(**vars(parser.parse_args()))
