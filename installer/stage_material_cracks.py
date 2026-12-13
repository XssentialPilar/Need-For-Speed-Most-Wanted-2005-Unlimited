"""Bake localized relief from reviewed Rockport surface textures and extend the installed AO bank."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import cv2
import numpy as np
from PIL import Image

from bake_material_occlusion import encode_mask, horizon_mask, material_mask
from compile_textures import L8, game_hash, write_pack
from remaster_texture_bank import bank, metadata, pixels, solid_materials


# Reviewed diffuse IDs from the track geometry and the Xbox 360 bank. The lanes
# reuse crack patterns across paint variants. All sampling stays in native UVs.
SURFACES = {
    "lane": ("282eef65", "28cd68e6", "28d1cbee", "491d7b26", "4921de2e",
             "9617b7e7", "961c1aef", "a0405c3d", "db34b2a4", "dbd32c25",
             "dbd78f2d", "ed3a98fe"),
    "striped_lane": ("914a8455", "95551576", "b8c6da93", "bcd16bb4"),
    "junction": ("aa52ce6b", "be10f98a"),
    "sidewalk": ("b7bc8b97", "b7bc8b98", "b7bd17f8"),
}


def crack_depth(frame, surface):
    rgba = np.asarray(frame, dtype=np.float32)
    red, green, blue, _ = np.moveaxis(rgba, -1, 0)
    value = 0.299 * red + 0.587 * green + 0.114 * blue
    sidewalk = surface == "sidewalk"
    on_road = surface in {"lane", "striped_lane", "junction"}
    if surface == "striped_lane":
        protected = value > 127  # White and yellow diagonals, including their weathered edges.
    elif sidewalk:
        protected = value > 155  # Litter and bright printed markings on these atlases.
    else:
        protected = value > 126
    if on_road or sidewalk:
        protected |= (red - blue > 24) & (red - green > 7)
    # These reviewed opaque road materials use diffuse alpha for reflectivity.

    # Pad the repeating tile before filtering, including the component test.
    margin = 32
    value = np.pad(value, margin, mode="wrap")
    pad_protected = np.pad(protected.astype(np.uint8), margin, mode="wrap")
    pad_protected = cv2.dilate(pad_protected, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7))) != 0
    core = cv2.GaussianBlur(value, (0, 0), 0.65)
    smoothed = cv2.GaussianBlur(value, (0, 0), 1.25)
    valley = np.zeros_like(core)
    # A groove is darker than both its sides. A single step or broad stain
    # fails this test. Use narrow transverse spans to follow winding cracks.
    for direction_x, direction_y in ((1, 0), (0, 1), (1, 1), (1, -1)):
        for radius in (2, 4):
            shift = (direction_y * radius, direction_x * radius)
            a = np.roll(smoothed, shift, axis=(0, 1))
            b = np.roll(smoothed, (-shift[0], -shift[1]), axis=(0, 1))
            np.maximum(valley, np.minimum(a, b) - core, out=valley)
    valley[pad_protected] = 0

    threshold = 11
    weak = (valley > threshold).astype(np.uint8)
    linked = cv2.morphologyEx(weak, cv2.MORPH_CLOSE, np.ones((3, 3), dtype=np.uint8))
    _, labels, stats, _ = cv2.connectedComponentsWithStats(linked, connectivity=8)
    peaks = np.zeros(len(stats), dtype=np.float32)
    np.maximum.at(peaks, labels, valley)
    extent = np.maximum(stats[:, cv2.CC_STAT_WIDTH], stats[:, cv2.CC_STAT_HEIGHT])
    area = stats[:, cv2.CC_STAT_AREA]
    retained = (extent >= 20) & (area >= 30) & (peaks >= threshold + 6)
    retained[0] = False
    relief = np.clip((valley - (threshold - 3)) / 25, 0, 1) * retained[labels]
    relief = cv2.GaussianBlur(cv2.dilate(relief, np.ones((3, 3), dtype=np.uint8)), (0, 0), 0.9)
    relief[pad_protected] = 0
    crop = (slice(margin, -margin), slice(margin, -margin))
    return relief[crop] * (8 if sidewalk else 10), pad_protected[crop]


def reference_contrast(depth, rendered, dimensions):
    sample = rendered.convert("L").resize(dimensions, Image.Resampling.BOX)
    gray = np.asarray(sample, dtype=np.float32)
    valley = cv2.GaussianBlur(gray, (0, 0), 3.5) - cv2.GaussianBlur(gray, (0, 0), 0.65)
    # The aligned mask should land in dark grooves more often than displaced
    # copies. Compare neighboring UVs independently of color or fine grain.
    aligned = np.average(valley, weights=depth)
    displaced = max(np.average(valley, weights=np.roll(depth, (x, y), axis=(0, 1)))
                    for x in (-15, -8, 8, 15) for y in (-15, -8, 8, 15))
    return float(aligned - displaced)


def previous_mask(asset, dimensions):
    with asset.source.open("rb") as stream:
        stream.seek(asset.offset)
        image = Image.frombytes("L", (asset.width, asset.height), stream.read(asset.width * asset.height))
    return np.asarray(image.resize(dimensions, Image.Resampling.BILINEAR))


def stage(game, previous, normal_catalog, output):
    output.mkdir(parents=True, exist_ok=True)
    previews = output / "previews"
    previews.mkdir(exist_ok=True)
    usage = defaultdict(int)
    for track in ("STREAML2RA.BUN", "STREAML2X6.BUN"):
        for diffuse, effect, _ in solid_materials(game / "TRACKS" / track):
            if effect in (0, 1, 3):
                usage[diffuse] += 1
    console = bank(game / "GLOBAL" / "UnlimitedXboxTextures.bin")
    current = bank(game / "GLOBAL" / "UnlimitedTextures.bin")
    textures = bank(previous)
    original_count = len(textures)
    if any(asset.format != L8 for asset in textures.values()):
        raise ValueError("Expected an existing L8 material occlusion bank.")
    names = metadata()
    entries = json.loads(normal_catalog.read_text(encoding="utf-8"))["materials"]
    audit = []

    with TemporaryDirectory(dir=output, prefix="build-ao-") as directory:
        scratch = Path(directory)
        for family, ids in SURFACES.items():
            for identifier in ids:
                key = int(identifier, 16)
                if not usage[key] or key not in console:
                    raise ValueError(f"Missing track material {identifier}")
                frame = pixels(console[key])
                depth, protected = crack_depth(frame, family)
                mask = horizon_mask(-depth, 12, 1.45, wrap=True)
                # The crack enhancement does not affect lane markings or litter.
                mask[protected] = 255
                shadowed = int(np.count_nonzero(mask < 230))
                if not (80 <= shadowed < mask.size * 0.20):
                    raise ValueError(f"{identifier} has an unexpected crack footprint: {shadowed} texels")
                agreement = (reference_contrast(depth, pixels(current[key]), frame.size)
                             if key in current else None)
                if agreement is not None and agreement < 3:
                    raise ValueError(f"Crack UVs differ from the remaster for {identifier}: {agreement:.3f}")
                Image.fromarray(mask).save(previews / f"{identifier}-cracks.png")
                if key in textures:
                    mask = np.minimum(mask, previous_mask(textures[key], frame.size))
                Image.fromarray(mask).save(previews / f"{identifier}.png")
                textures[key] = encode_mask(mask, scratch / f"{identifier}.l8")
                audit.append({"id": identifier, "name": names.get(key), "family": family,
                              "track_bindings": usage[key], "crack_texels": shadowed,
                              "remaster_crack_contrast": round(agreement, 3) if agreement is not None else None})
        crack_count = len(audit)
        for entry in entries:
            key = game_hash(entry["diffuse"])
            if key in textures:
                continue
            mask = material_mask(entry, normal_catalog.parent)
            if np.count_nonzero(mask < 250) < 32:
                continue
            identifier = f"{key:08x}"
            Image.fromarray(mask).save(previews / f"{identifier}.png")
            textures[key] = encode_mask(mask, scratch / f"{identifier}.l8")
            audit.append({"id": identifier, "name": names.get(key), "family": "tangent_normal",
                          "track_bindings": usage[key]})

        target = output / "MaterialOcclusion.bin"
        temporary_pack = scratch / target.name
        write_pack(textures, temporary_pack)
        temporary_pack.replace(target)

    (output / "coverage.json").write_text(json.dumps({
        "previous": original_count, "total": len(textures), "crack_materials": crack_count,
        "added_normal_materials": len(audit) - crack_count, "updated_materials": audit,
    }, indent=2), encoding="utf-8")
    print(f"{original_count} -> {len(textures)} masks, {crack_count} with new crack relief, "
          f"{len(audit) - crack_count} additional normal-derived masks.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for parameter in ("game", "previous", "normal_catalog", "output"):
        parser.add_argument(parameter, type=Path)
    stage(**vars(parser.parse_args()))
