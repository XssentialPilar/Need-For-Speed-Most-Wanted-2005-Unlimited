"""Author local relief for the 47 reviewed bindings without a usable normal map."""

import argparse
from collections import Counter
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import cv2
import numpy as np
from PIL import Image

from bake_material_occlusion import encode_mask, horizon_mask
from compile_textures import write_pack
from remaster_texture_bank import bank, metadata, pixels
from stage_material_cracks import previous_mask
from stage_material_occlusion_pairs import inventory, new_key, source_textures


# Rectangles are in the original, unrotated UVs. Atlas selections isolate
# hardware and keep emblems printed on the car body out of the height map.
SURFACES = {
    "032ea50d": ("cracked", ()),
    "0868f5b0": ("bark", ()),
    "0d0533d6": ("badge", ((0.00, 0.00, 1.00, 0.44), (0.00, 0.44, 0.92, 0.74))),
    "14a5e75e": ("corrugated", ()),
    "171fed45": ("weathered_metal", ()),
    "1f5f8c11": ("badge", ((0.00, 0.00, 0.23, 0.23),)),
    "23cd60ed": ("mount", ((0.54, 0.53, 0.99, 0.75),)),
    "2dd4467f": ("timber", ((0, 0, 0.78, 0.37), (0.39, 0.57, 0.61, 0.99))),
    "2f0396e9": ("bark", ()),
    "316e4eb9": ("corrugated", ()),
    "38e29ec9": ("badge", ()),
    "3ef2ad60": ("facade", ((0.08, 0.13, 0.92, 0.59),)),
    "43a778b4": ("weathered_metal", ()),
    "4cadd1e1": ("facade", ((0.11, 0, 0.41, 1), (0.60, 0, 0.89, 1))),
    "4d06a743": ("facade", ()),
    "58756209": ("corrugated", ()),
    "5b645804": ("badge", ()),
    "6451fb8c": ("mount", ((0.22, 0.20, 0.79, 0.79), (0.84, 0.87, 1.0, 1.0))),
    "6806f6dd": ("badge", ((0.02, 0.15, 0.87, 0.31), (0.31, 0.79, 0.74, 0.93))),
    "6af91977": ("gravel", ()),
    "705e8579": ("concrete", ()),
    "80cf5b0a": ("badge", ((0.00, 0.00, 0.23, 0.23),)),
    "8720f92c": ("badge", ((0.00, 0.00, 1.00, 0.75),)),
    "8790c07e": ("weathered_metal", ()),
    "8b5444ec": ("facade", ()),
    "99df4431": ("badge", ((0.00, 0.00, 1.00, 0.75),)),
    "9c5dde94": ("badge", ((0.00, 0.84, 0.64, 1.00),)),
    "a1c1e02e": ("mount", ((0.51, 0.38, 0.69, 0.60), (0.76, 0.09, 0.91, 0.32),
                           (0.77, 0.60, 0.91, 0.82))),
    "a6c5d882": ("grille", ()),
    "ac567212": ("grille", ((0.29, 0.09, 0.99, 0.95),)),
    "acdef038": ("cracked", ()),
    "b21faddb": ("badge", ((0.00, 0.00, 1.00, 0.44), (0.00, 0.44, 0.92, 0.74))),
    "b732c4dd": ("badge", ((0.00, 0.00, 0.52, 1.00), (0.52, 0.00, 0.76, 0.78),
                           (0.84, 0.65, 1.00, 0.85))),
    "b98c7cca": ("badge", ()),
    "c3beec68": ("gravel", ((0.00, 0.00, 0.65, 1.00),)),
    "eab92360": ("facade", ()),
    "fc21a2e1": ("sand", ()),
    "feb6c336": ("badge", ((0.00, 0.00, 0.23, 0.23),)),
}

FLAT = {
    "08976dae": "printed police and registration lettering",
    "510fa48f": "checker marked Replace, used as an editor placeholder",
    "99a87d25": "printed pizza delivery graphic",
    "a1a181a4": "printed company graphics",
    "d7694cdf": "transparent shadow strip with repeated marks",
}

# Geometry depth in source texels and a lower bound on ambient visibility.
PARAMETERS = {
    "badge": (3.6, 0.57), "mount": (4.2, 0.54), "grille": (4.5, 0.48),
    "cracked": (5.6, 0.48), "facade": (4.2, 0.55), "corrugated": (3.5, 0.63),
    "bark": (3.6, 0.62), "timber": (4.0, 0.57), "weathered_metal": (2.4, 0.72),
    "concrete": (2.0, 0.75), "gravel": (1.8, 0.73), "sand": (1.2, 0.82),
}


def smooth_gate(signal, low, high):
    value = np.clip((signal - low) / (high - low), 0, 1)
    return value * value * (3 - 2 * value)


def narrow_valleys(gray, wrap, axes, spans):
    margin = 16
    padded = np.pad(gray, margin, mode="wrap" if wrap else "edge")
    core = cv2.GaussianBlur(padded, (0, 0), 0.7)
    sides = cv2.GaussianBlur(padded, (0, 0), 1.05)
    valleys = np.zeros_like(core)
    for axis in axes:
        for distance in spans:
            shift = tuple(step * distance for step in axis)
            a = np.roll(sides, shift, axis=(0, 1))
            b = np.roll(sides, tuple(-step for step in shift), axis=(0, 1))
            np.maximum(valleys, np.minimum(a, b) - core, out=valleys)
    return valleys[margin:-margin, margin:-margin]


def material_relief(frame, profile, rectangles):
    width, height = (1 << (min(1024, edge).bit_length() - 1) for edge in frame.size)
    frame = frame.convert("RGBA").resize((width, height), Image.Resampling.BOX)
    color = np.asarray(frame, dtype=np.float32)
    gray = cv2.cvtColor(color[..., :3], cv2.COLOR_RGB2GRAY)
    valid = np.ones((height, width), dtype=bool)
    if rectangles:
        valid.fill(False)
        for u0, v0, u1, v1 in rectangles:
            valid[round(v0 * height):round(v1 * height), round(u0 * width):round(u1 * width)] = True
    if profile == "badge":
        valid &= color[..., 3] >= 120
    elif profile == "grille" and np.any(color[..., 3] < 16):
        valid &= color[..., 3] >= 48
    if not np.any(valid):
        raise ValueError("The selected UVs contain no material pixels.")

    wraps = profile not in {"badge", "mount", "facade"} and not rectangles
    if profile in {"sand", "gravel", "concrete", "weathered_metal"}:
        width_scale = 2.2 if max(width, height) < 512 else 3.4
        local = cv2.GaussianBlur(gray, (0, 0), width_scale) - cv2.GaussianBlur(gray, (0, 0), 0.55)
        lower = 0.75 if profile in {"sand", "gravel"} else 1.3
    else:
        if profile == "corrugated":
            gray = cv2.GaussianBlur(gray, (3, 0), 0.55, sigmaY=6.5)
            axes = ((0, 1),)
        elif profile == "facade":
            axes = ((0, 1), (1, 0))
        else:
            axes = ((0, 1), (1, 0), (1, 1), (1, -1))
        local = narrow_valleys(gray, wraps, axes, (2, 4, 6))
        lower = 1.2 if profile == "corrugated" else 2.5
        if profile == "cracked":
            lower = max(lower, np.percentile(local[valid], 79))

    detail = smooth_gate(local, lower, max(lower + 4, np.percentile(local[valid], 97)))
    if profile == "cracked":
        # Keep connected cracks and concrete joints, rejecting gravel speckle.
        strokes = cv2.morphologyEx((detail > 0.10).astype(np.uint8), cv2.MORPH_CLOSE,
                                  np.ones((3, 3), dtype=np.uint8))
        _, labels, groups, _ = cv2.connectedComponentsWithStats(strokes, connectivity=8)
        long_enough = np.maximum(groups[:, cv2.CC_STAT_WIDTH], groups[:, cv2.CC_STAT_HEIGHT]) >= 22
        long_enough[0] = False
        detail *= long_enough[labels]
    amplitude, floor = PARAMETERS[profile]
    detail = cv2.GaussianBlur(np.where(valid, detail, 0), (0, 0), 0.6)
    depth = detail * valid * amplitude
    visibility = horizon_mask(-depth, 9, 1.35, wraps, validity=valid)
    visibility = np.maximum(visibility, round(255 * floor))
    return frame, depth, visibility, valid


def stage(game, previous, previous_audit, output):
    output.mkdir(parents=True, exist_ok=True)
    previews = output / "previews"
    previews.mkdir(exist_ok=True)
    pairs = []
    textures = bank(previous, pairs)
    ordinary = set(textures)
    binding_index = {(d, n): m for d, n, m in pairs}
    audit = json.loads(previous_audit.read_text(encoding="utf-8"))
    missing = [r for r in audit["bindings"] if r["result"] in {"source_missing", "no_valid_relief"}]
    by_key = {r["diffuse"] for r in missing}
    if by_key != SURFACES.keys() | FLAT.keys():
        raise ValueError(f"Review the changed set of material IDs: {sorted(by_key ^ (SURFACES.keys() | FLAT.keys()))}")
    _, _, paths = inventory(game)
    names = metadata()
    source_keys = {int(k, 16) for k in by_key}
    entries = {}
    replaced = []
    with TemporaryDirectory(dir=output, prefix="recovered-relief-") as temp:
        scratch = Path(temp)
        assets, compressed = source_textures(game, paths, source_keys, names, scratch)
        for key_text in sorted(by_key):
            key = int(key_text, 16)
            if key in compressed:
                frame, source = compressed[key]
            elif assets[key]:
                asset, source = assets[key][0]
                frame = pixels(asset)
            else:
                raise ValueError(f"Diffuse source unavailable for {key_text}")
            name = names.get(key)
            if reason := FLAT.get(key_text):
                entries[key_text] = {"name": name, "source": source, "result": "flat", "reason": reason}
                continue
            profile, rectangles = SURFACES[key_text]
            original, depth, visibility, valid = material_relief(frame, profile, rectangles)
            textured = int(np.count_nonzero(visibility < 248))
            if textured < 24 or textured >= valid.sum() * 0.75 or np.any(visibility[~valid] != 255):
                raise ValueError(f"{key_text}: unexpected relief footprint {textured} / {valid.sum()}")
            Image.fromarray(np.rint((1 - depth / PARAMETERS[profile][0]) * 65535).astype(np.uint16)).save(
                previews / f"{key_text}-height.png")
            Image.fromarray(visibility).save(previews / f"{key_text}-ao.png")
            original.convert("RGB").save(previews / f"{key_text}-source.png")
            mask_key = key
            if key in ordinary:
                previous_visibility = previous_mask(textures[key], original.size)
                if np.any(previous_visibility < 250):
                    # Keep existing relief for techniques that only bind diffuse.
                    mask_key = new_key(key, key, textures.keys() | source_keys)
                else:
                    replaced.append(key_text)
            textures[mask_key] = encode_mask(visibility, scratch / f"{mask_key:08x}.l8")
            entries[key_text] = {"name": name, "source": source, "result": "relief", "profile": profile,
                                 "mask_id": f"{mask_key:08x}", "affected_texels": textured,
                                 "usable_texels": int(valid.sum()), "minimum_visibility": int(visibility.min())}

        resolved = []
        for row in missing:
            diffuse, normal = (int(row[name], 16) for name in ("diffuse", "normal"))
            entry = entries[row["diffuse"]]
            if entry["result"] == "relief":
                binding_index.setdefault((diffuse, normal), int(entry["mask_id"], 16))
            resolved.append(dict(row, previous_result=row["result"], **entry))
        pending = scratch / "MaterialOcclusion.bin"
        write_pack(textures, pending, [(d, n, m) for (d, n), m in binding_index.items()])
        pending.replace(output / pending.name)
    (output / "coverage.json").write_text(json.dumps({
        "base_masks": len(ordinary), "total_masks": len(textures), "pairs": len(binding_index),
        "neutral_fallbacks_replaced": replaced,
        "outcomes": dict(Counter(row["result"] for row in resolved)), "bindings": resolved,
    }, indent=2), encoding="utf-8")
    print(f"{len(missing)} audited bindings, {len(SURFACES)} authored relief maps, "
          f"{len(FLAT)} flat references and {len(textures)} total masks.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for parameter in ("game", "previous", "previous_audit", "output"):
        parser.add_argument(parameter, type=Path)
    stage(**vars(parser.parse_args()))
