"""Reduce repeated Rockport road cracks while preserving markings, reflectivity and mip layout."""

import argparse
from io import BytesIO
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import cv2
import numpy as np
from PIL import Image

from bake_material_occlusion import encode_mask
from compile_textures import image, mip_size, write_pack
from remaster_texture_bank import bank, metadata, pixels, solid_materials
from stage_material_cracks import SURFACES, crack_depth, previous_mask


def restoration(frame, surface, name):
    depth, paint = crack_depth(frame, surface)
    # Reconstruct continuous dark grooves from the road atlas. Paint, bright
    # aggregate and warm debris stay outside the repair.
    span = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7))
    core = cv2.dilate((depth > 0.9).astype(np.uint8), span)
    core[paint] = 0
    rgb = np.asarray(frame.convert("RGB"))
    pad = 12
    padded = np.pad(rgb, ((pad, pad), (pad, pad), (0, 0)), mode="wrap")
    filled = cv2.inpaint(padded, np.pad(core, pad, mode="wrap"), 5, cv2.INPAINT_TELEA)[pad:-pad, pad:-pad]
    settings = (0.28, 0.40) if "CLIFF" in name else (0.63, 0.33) if "PAVEMENTB" in name else (0.88, 0.12)
    y, x = np.indices(depth.shape, dtype=np.float32)
    v = 2 * np.pi * (y / frame.height)
    u = 2 * np.pi * (x / frame.width)
    resurfacing = settings[0] + settings[1] * (0.5 + 0.5 * np.sin(2 * v + 0.8 * np.cos(u)))
    mask = cv2.GaussianBlur(core.astype(np.float32), (0, 0), 0.8) * resurfacing
    mask[paint] = 0
    # Bake a color correction, which lets the high-resolution base retain its
    # aggregate instead of importing the low-resolution retouch as an image.
    delta = (filled.astype(np.float32) - rgb) * mask[:, :, None]
    return delta, np.clip(mask, 0, 1)


def mapped(channel, size):
    return np.asarray(Image.fromarray(channel.astype(np.float32)).resize(size, Image.Resampling.BILINEAR))


def repair(source, mask, path, delta=None):
    normal = delta is None
    fourcc = "DXT1" if normal else "DXT5"
    if source.format != int.from_bytes(fourcc.encode(), "little"):
        raise ValueError(f"Road {'normal' if normal else 'diffuse'} must use {fourcc}")
    stride = 8 if normal else 16
    color = 0 if normal else 8
    offset = source.offset
    w, h = source.width, source.height
    touched = 0
    with source.source.open("rb") as original, path.open("wb") as output:
        for _ in range(source.levels):
            count = mip_size(w, h, source.format, 1)
            original.seek(offset)
            original_bytes = original.read(count)
            view = image(source.source, offset, source.format, w, h, 1)
            before = np.array(pixels(view))
            restored = np.array(before)
            weight = mapped(mask, (w, h))
            if normal:
                for channel, flat in enumerate((128, 128, 255)):
                    restored[..., channel] = np.rint(
                        before[..., channel] + weight * (flat - before[..., channel].astype(np.float32))
                    ).astype(np.uint8)
            else:
                gray = cv2.cvtColor(before, cv2.COLOR_RGBA2GRAY).astype(np.float32)
                sigma = max(0.6, 2.7 * w / mask.shape[1])
                ambient = cv2.GaussianBlur(gray, (0, 0), sigma)
                lift = np.maximum(0, ambient - gray) * weight * 0.96
                correction = np.stack([mapped(delta[..., channel], (w, h)) for channel in range(3)], axis=-1)
                mean = correction @ np.asarray((0.299, 0.587, 0.114), np.float32)
                extra = np.maximum(0, lift - np.maximum(mean, 0))
                for channel in range(3):
                    restored[..., channel] = np.clip(
                        np.rint(before[..., channel] + correction[..., channel] + extra), 0, 255
                    ).astype(np.uint8)
            changed = np.max(np.abs(restored[..., :3].astype(np.int16) - before[..., :3]), axis=-1) > 2
            padded = np.pad(changed, ((0, -h % 4), (0, -w % 4)))
            blocks = padded.reshape((h + 3) // 4, 4, (w + 3) // 4, 4).any(axis=(1, 3)).ravel()
            compressed = BytesIO()
            Image.fromarray(restored).save(compressed, "DDS", pixel_format=fourcc)
            encoded = np.frombuffer(compressed.getbuffer()[128:], np.uint8).reshape(-1, stride)
            result = np.frombuffer(original_bytes, np.uint8).reshape(-1, stride).copy()
            result[blocks, color:] = encoded[blocks, color:]
            # The first eight bytes are the original specular/alpha block.
            output.write(result.tobytes())
            touched += int(blocks.sum())
            offset += count
            w, h = max(1, w // 2), max(1, h // 2)
    return image(path, 0, source.format, source.width, source.height, source.levels), touched


def stage(game, output, material_base=None):
    output.mkdir(parents=True, exist_ok=True)
    global_dir = game / "GLOBAL"
    world = bank(global_dir / "UnlimitedTextures.bin")
    stock = bank(global_dir / "UnlimitedXboxTextures.bin")
    pairs = []
    ao = bank(material_base or (game / "UnlimitedCommunity" / "MaterialOcclusion.bin"), pairs)
    names = metadata()
    roads, report, repairs, material_repairs = {}, [], {}, {}
    # These crossing and verge variants are bound to the same asphalt family.
    surfaces = {kind: list(ids) for kind, ids in SURFACES.items() if kind != "sidewalk"}
    surfaces["striped_lane"] += ["843dae9c", "97fbd9bb", "97fbd9bc"]
    surfaces["lane"] += ["c48ab616", "df432877"]
    with TemporaryDirectory(dir=output) as work:
        scratch = Path(work)
        for surface, ids in surfaces.items():
            for identifier in ids:
                key = int(identifier, 16)
                delta, mask = restoration(pixels(stock[key]), surface, names[key])
                replacement, blocks = repair(world[key], mask, scratch / f"{identifier}.dxt5", delta)
                material_repairs[key] = mask
                if not blocks:
                    raise ValueError(f"No crack correction reached {identifier}")
                roads[key] = replacement
                for identity in {key} | {mask_id for diffuse, _, mask_id in pairs if diffuse == key}:
                    old = ao.get(identity)
                    if not old:
                        continue
                    repairs.setdefault(identity, []).append(mapped(mask, (old.width, old.height)))
                report.append({"kind": "diffuse", "name": names[key], "id": identifier, "blocks": blocks,
                               "average_repair_at_cracks": round(float(mask[mask > 0.05].mean()), 4)})
        normal_users = {}
        for diffuse, effect, maps in solid_materials(game / "TRACKS" / "STREAML2RA.BUN"):
            if effect in (1, 3) and maps.get("normal"):
                normal_users.setdefault(maps["normal"], set()).add(diffuse)
        for normal, users in normal_users.items():
            if not users <= material_repairs.keys():
                continue
            source = world.get(normal, stock.get(normal))
            if not source or source.format != int.from_bytes(b"DXT1", "little"):
                continue
            width = min(material_repairs[key].shape[1] for key in users)
            height = min(material_repairs[key].shape[0] for key in users)
            mask = np.minimum.reduce([mapped(material_repairs[key], (width, height)) for key in users])
            replacement, blocks = repair(source, mask, scratch / f"{normal:08x}.dxt1")
            if not blocks:
                continue
            roads[normal] = replacement
            report.append({"kind": "normal", "name": names.get(normal), "id": f"{normal:08x}", "blocks": blocks})
        for identity, masks in repairs.items():
            old = ao[identity]
            prior = previous_mask(old, (old.width, old.height))
            repaired = prior + (255 - prior) * np.minimum.reduce(masks)
            ao[identity] = encode_mask(np.rint(repaired).astype(np.uint8), scratch / f"{identity:08x}.l8")
        write_pack(roads, output / "RoadSurfaces.bin")
        write_pack(ao, output / "MaterialOcclusion.bin", pairs)
    (output / "road-coverage.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"{len(material_repairs)} road surfaces, {len(roads) - len(material_repairs)} aligned normal maps, "
          f"{len(repairs)} matched relief maps, {len(pairs)} material bindings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--material-base", type=Path, help="Unmodified AO pack to preserve when rebuilding")
    stage(**vars(parser.parse_args()))

