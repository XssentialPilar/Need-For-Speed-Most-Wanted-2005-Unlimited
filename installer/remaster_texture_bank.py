"""Inventory and upscale selected Most Wanted textures outside the existing 8K bank."""

import argparse
from collections import Counter, defaultdict
import hashlib
from io import BytesIO
import json
import mmap
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

from PIL import Image as PillowImage

from compile_console_materials import unpack_jdlz
from compile_textures import (
    FOURCC, HEADER, L8, MATERIAL_PAIR, MAX_EDGE, RECORD, chunks, game_hash,
    image, mip_size, native_table, read_dds, write_pack,
)
from texture_job_state import LiveStatus, texture_info, write_json

PROJECT = Path(__file__).resolve().parents[1]
WORK = PROJECT / "dist" / "texture-remaster-local"
RESOURCE_LOCK = PROJECT / "dist" / "cinematics-ai-lab" / "remaster"
TPK = struct.pack("<I", 0xB3300000)
TABLES = {0x33310004, 0x33310005, 0x33320002}
FIDESR_RECIPE = b"fidesr-wavelet-lf12-hf22-content-seed/v2"
DXT3 = int.from_bytes(b"DXT3", "little")
SOLID = struct.pack("<I", 0x80134010)
MATERIAL_CHUNKS = {0x134011, 0x134012, 0x134B02}
MATERIAL_ROLES = ("normal", "height", "specular", "opacity")
COLOR_EFFECTS = {0, 1, 3, 7, 8, 15, 29}
SURFACE_DETAIL = re.compile(r"BRICK|CONCRET|METAL|STONE|WOOD|ASPHALT|ROOF|GRAVEL|DIRT|"
                            r"PLASTER|CARPET|WALL|FLOOR|TILE|SIDING|PAVEMENT", re.IGNORECASE)
GRAPHIC_DETAIL = re.compile(r"^(?:SFX|SGN|HUD|DECAL|FX)_|(?:^|_)(?:LIC|LICENSE|LOGO|SIGN|"
                            r"TEXT|LIGHT|SKY|MASK|SPEC|NORM|NORMAL|NRM|ALPHA)(?:_|$)", re.IGNORECASE)


class ColorDrift(ValueError):
    def __init__(self, key, mae):
        self.key = key
        super().__init__(f"Color reconstruction drift {mae:.2f} for {key:08x}")


class ShadowDrift(ValueError):
    pass


def bank(path, binding_index=None):
    with path.open("rb") as stream:
        magic, version, count, length = HEADER.unpack(stream.read(HEADER.size))
        if magic != b"ULTX" or version not in (1, 2) or stream.seek(0, 2) != length:
            raise ValueError(f"Invalid texture bank {path}")
        if not 0 < count <= 2048 or HEADER.size + count * RECORD.size > length:
            raise ValueError(f"Invalid texture index {path}")
        stream.seek(HEADER.size)
        entries = {}
        first_pixel = HEADER.size + count * RECORD.size
        table = stream.read(RECORD.size * count)
        pairs = []
        if version == 2:
            counts = stream.read(4)
            if len(counts) != 4:
                raise ValueError(f"Truncated material binding index {path}")
            pair_count, = struct.unpack("<I", counts)
            size = MATERIAL_PAIR.size * pair_count
            first_pixel += 4 + size
            if not 0 < pair_count <= 4096 or first_pixel > length:
                raise ValueError(f"Invalid material binding index {path}")
            pairs = list(MATERIAL_PAIR.iter_unpack(stream.read(size)))
            identities = [(diffuse, normal) for diffuse, normal, _ in pairs]
            if identities != sorted(set(identities)) or any(not d or not n for d, n in identities):
                raise ValueError(f"Invalid material identities {path}")
        for key, offset, size, fmt, width, height, levels in RECORD.iter_unpack(table):
            asset = image(path, offset, fmt, width, height, levels)
            if (not key or key in entries or asset.size != size
                    or not first_pixel <= offset <= length - size):
                raise ValueError(f"Invalid texture entry {key:08x} in {path}")
            entries[key] = asset
        if len(entries) != count:
            raise ValueError(f"Truncated texture index {path}")
        if any(key not in entries or entries[key].format != L8 for _, _, key in pairs):
            raise ValueError(f"Missing material visibility texture in {path}")
        if binding_index is not None:
            binding_index.extend(pairs)
        return entries


def stock_tables(path):
    if path.stat().st_size < 8:
        return
    with path.open("rb") as source, mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
        cursor = 0
        while (offset := data.find(TPK, cursor)) >= 0:
            cursor = offset + 4
            if offset + 8 > len(data):
                break
            size, = struct.unpack_from("<I", data, offset + 4)
            start, end = offset + 8, offset + 8 + size
            if not 32 <= size <= len(data) - start:
                continue
            try:
                sections = {tag: (lo, hi) for tag, lo, hi in chunks(data, start, end) if tag in TABLES}
                if not TABLES.issubset(sections):
                    continue
                entries = list(native_table(path, data, sections, None, True))
            except (ValueError, struct.error, RecursionError):
                continue
            names, flags = {}, {}
            lo, hi = sections[0x33310004]
            for record in range(lo, hi, 124):
                key, = struct.unpack_from("<I", data, record + 0x24)
                flags[key] = data[record + 0x4F]
                for value in re.findall(rb"[A-Za-z_][A-Za-z_0-9.-]{3,63}", data[record:record + 124]):
                    candidate = value.decode("ascii")
                    if game_hash(candidate) == key:
                        names[key] = candidate
                        break
            cursor = end
            for key, asset in entries:
                yield key, asset, names.get(key), flags[key]


def solid_materials(path):
    if path.stat().st_size < 8:
        return
    with path.open("rb") as source, mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
        cursor = 0
        while (offset := data.find(SOLID, cursor)) >= 0:
            cursor = offset + 4
            if offset + 8 > len(data):
                break
            size, = struct.unpack_from("<I", data, offset + 4)
            start, end = offset + 8, offset + 8 + size
            if not 0 < size <= len(data) - start:
                continue
            try:
                indexes = {tag: (lo, hi) for tag, lo, hi in chunks(data, start, end) if tag in MATERIAL_CHUNKS}
            except (ValueError, RecursionError):
                continue
            if not MATERIAL_CHUNKS.issubset(indexes):
                continue
            header, header_end = indexes[0x134011]
            header = (header + 15) & ~15
            lo, hi = indexes[0x134012]
            begin, stop = indexes[0x134B02]
            begin = (begin + 15) & ~15
            if (header + 28 > header_end or data[header + 12] != 0x16
                    or hi - lo != data[header + 25] * 8 or (stop - begin) % 0x68):
                continue
            hashes = [key for key, _ in struct.iter_unpack("<II", data[lo:hi])]
            cursor = end
            for position in range(begin, stop, 0x68):
                diffuse, *auxiliary = data[position + 0x18:position + 0x1D]
                if diffuse >= len(hashes):
                    continue
                effect, = struct.unpack_from("<I", data, position + 0x30)
                maps = {role: hashes[index] for role, index in zip(MATERIAL_ROLES, auxiliary)
                        if index < len(hashes) and hashes[index] and hashes[index] != hashes[diffuse]}
                yield hashes[diffuse], effect, maps


def stock_sources(game, work):
    for scope in ("GLOBAL", "FRONTEND", "TRACKS", "CARS"):
        for path in sorted((game / scope).rglob("*")):
            if not path.is_file() or path.suffix.lower() not in {".bin", ".bun", ".lzc", ".tpk"}:
                continue
            if (any(part.casefold().startswith("unlimited") for part in path.relative_to(game).parts)
                    or path.name.casefold().startswith(("xenoneffects", "glob36", "ingam36"))
                    or path.name == "STREAML2X6.BUN"):
                continue
            with path.open("rb") as stream:
                signature = stream.read(4)
            if signature == b"JDLZ":
                expanded = work / "decoded" / path.relative_to(game)
                expanded.parent.mkdir(parents=True, exist_ok=True)
                expanded.write_bytes(unpack_jdlz(path.read_bytes(), max_output=128 * 1024 * 1024))
                yield path.relative_to(game), expanded
            else:
                yield path.relative_to(game), path


def metadata():
    mod = PROJECT / "Complex Installation" / "ModData"
    file = mod / "Files" / "TRACKS" / "TexWizardX360" / "meta.json"
    text = re.sub(r"(?m)^\s*//[^\r\n]*", "", file.read_text(encoding="utf-8-sig"))
    names = {game_hash(name): name for name, _ in json.loads(text)["textures"]}
    names.update({game_hash(path.stem): path.stem for path in (mod / "Textures").rglob("*.dds")})
    return names


def inventory(game, work, report_path, material_index=None):
    global_dir = game / "GLOBAL"
    protected = set(bank(global_dir / "UnlimitedTextures.bin"))
    names = metadata()
    assets = {}
    conflicting = set()
    signatures = {}
    already_at_limit = set()
    engine_owned = {0x0BDDF918, 0xD97A7DA0}
    for relative, path in stock_sources(game, work):
        if material_index is not None:
            for diffuse, effect, companions in solid_materials(path):
                uses, roles, pairs, tiling = material_index
                uses[diffuse][effect] += 1
                for role, companion in companions.items():
                    roles[companion].add(role)
                    pairs[diffuse].add((role, companion))
        for key, asset, name, tile_flag in stock_tables(path):
            if material_index is not None:
                material_index[3][key].add(tile_flag)
            if max(asset.width, asset.height) >= MAX_EDGE:
                already_at_limit.add(key)
                assets.pop(key, None)
            if key not in already_at_limit and key not in protected and key not in engine_owned and max(asset.width, asset.height) < MAX_EDGE:
                if key in conflicting:
                    continue
                entry = assets.get(key)
                if entry is None:
                    assets[key] = (asset, "PC", str(relative), name or names.get(key))
                elif entry[0] != asset:
                    if key not in signatures:
                        signatures[key] = image_signature(entry[0])
                    if signatures[key] != image_signature(asset):
                        conflicting.add(key)
                        del assets[key]
    pc_count = len(assets)
    console_path = global_dir / "UnlimitedXboxTextures.bin"
    console_count = 0
    comparisons = {}
    for key, asset in bank(console_path).items():
        if max(asset.width, asset.height) >= MAX_EDGE:
            already_at_limit.add(key)
            assets.pop(key, None)
        if key not in already_at_limit and key not in protected and key not in engine_owned and max(asset.width, asset.height) < MAX_EDGE:
            console_count += 1
            if key in conflicting:
                continue
            pc = assets.get(key)
            if pc:
                comparison = compare_sources(pc[0], asset)
                comparisons[f"{key:08x}"] = comparison
                if comparison["decision"] != "higher_matching_xbox":
                    continue
            assets[key] = (asset, "Xbox 360", str(console_path.relative_to(game)),
                           pc[3] if pc and pc[3] else names.get(key))
    data = [{"id": f"{key:08x}", "source": source, "archive": archive, "name": name,
             "width": asset.width, "height": asset.height,
             "format": ("ARGB" if asset.format == 21 else "XRGB" if asset.format == 22
                        else asset.format.to_bytes(4, "little").decode("ascii"))}
            for key, (asset, source, archive, name) in sorted(assets.items())]
    report_path.write_text(json.dumps(
        {"protected_8k_bank": len(protected), "pc": pc_count, "console_candidates": console_count,
         "conflicting_pc_ids": [f"{key:08x}" for key in sorted(conflicting)],
         "other_8k_ids": [f"{key:08x}" for key in sorted(already_at_limit - protected)],
         "pc_xbox_comparisons": comparisons, "records": data},
        ensure_ascii=False, indent=2), encoding="utf-8")
    promoted = sum(row["decision"] == "higher_matching_xbox" for row in comparisons.values())
    print(f"Protected: {len(protected)}, PC: {pc_count}, eligible Xbox: {console_count}, "
          f"Xbox matches promoted: {promoted}, unique: {len(assets)}", flush=True)
    return protected, assets


def image_signature(asset):
    size = mip_size(asset.width, asset.height, asset.format, 1)
    with asset.source.open("rb") as source:
        source.seek(asset.offset)
        top_level = source.read(size)
    if len(top_level) != size:
        raise ValueError(f"Truncated texture in {asset.source}")
    return asset.format, asset.width, asset.height, hashlib.sha256(top_level).digest()


def pixels(asset):
    top = mip_size(asset.width, asset.height, asset.format, 1)
    with asset.source.open("rb") as stream:
        stream.seek(asset.offset)
        data = stream.read(top)
    if len(data) != top:
        raise ValueError(f"Truncated texture in {asset.source}")
    if asset.format not in FOURCC:
        frame = PillowImage.frombytes("RGBA", (asset.width, asset.height), data, "raw", "BGRA")
        if asset.format == 22:
            frame.putalpha(255)
        return frame
    header = struct.pack("<31I", 124, 0x81007, asset.height, asset.width, top, 0, 1,
                         *([0] * 11), 32, 4, asset.format, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
    with PillowImage.open(BytesIO(b"DDS " + header + data)) as dds:
        return dds.convert("RGBA")


def compare_sources(pc, xbox):
    import numpy as np

    row = {"pc_size": [pc.width, pc.height], "xbox_size": [xbox.width, xbox.height]}
    if pc.width * xbox.height != xbox.width * pc.height:
        return dict(row, decision="different_aspect")
    if xbox.width <= pc.width:
        return dict(row, decision="pc_at_least_as_large")

    scale = min(1.0, 128 / max(pc.width, pc.height))
    size = (max(1, round(pc.width * scale)), max(1, round(pc.height * scale)))
    a, b = (np.asarray(pixels(asset).resize(size, PillowImage.Resampling.BOX), dtype=np.float32)
            for asset in (pc, xbox))
    # Composite both rasters against the same color so invisible texels cannot affect the match.
    error = np.abs(a[:, :, 3] - b[:, :, 3])
    alpha_mae = float(error.mean())
    alpha_p90 = float(np.quantile(error, 0.9))
    rgb_a, rgb_b = (v[:, :, :3] * (v[:, :, 3:] / 255) for v in (a, b))
    rgb_error = np.abs(rgb_a - rgb_b)
    color_mae = float(rgb_error.mean())
    color_p90 = float(np.quantile(rgb_error, 0.9))
    edges = []
    for rgb in (rgb_a, rgb_b):
        gray = rgb.mean(axis=2)
        edges.append(np.concatenate((np.diff(gray, axis=0).ravel(), np.diff(gray, axis=1).ravel())))
    std_a, std_b = (float(edge.std()) if edge.size else 0.0 for edge in edges)
    correlation = float(np.corrcoef(*edges)[0, 1]) if min(std_a, std_b) > 0.001 else 0.0
    same_alpha = alpha_mae <= 3 and alpha_p90 <= 10
    near_flat_match = max(std_a, std_b) < 3 and color_mae <= 2 and color_p90 <= 5
    detailed_match = ((correlation >= 0.65 and color_mae <= 6 and color_p90 <= 15)
                      or (correlation >= 0.92 and color_mae <= 9 and color_p90 <= 20))
    decision = "higher_matching_xbox" if same_alpha and (near_flat_match or detailed_match) else "review_content"
    return dict(row, decision=decision, color_mae=round(color_mae, 3),
                color_p90=round(color_p90, 3), edge_correlation=round(correlation, 3),
                alpha_mae=round(alpha_mae, 3), alpha_p90=round(alpha_p90, 3))


def model_load(work, budget):
    sys.path.insert(0, str(work / "python"))
    import torch
    from spandrel import ImageModelDescriptor, ModelLoader
    torch.set_num_threads(2)
    torch.cuda.set_per_process_memory_fraction(min(1.0, budget / torch.cuda.get_device_properties(0).total_memory))
    model = ModelLoader().load_from_file(str(work / "Real_HAT_GAN_SRx4.pth"))
    if not isinstance(model, ImageModelDescriptor) or model.scale != 4:
        raise ValueError("The verified checkpoint is not 4× HAT")
    return model.eval().to(device="cuda", dtype=torch.bfloat16)


def upscale(source, model, wrap):
    import numpy as np
    import torch
    rgb = np.asarray(source.convert("RGB"))
    h, w = rgb.shape[:2]
    output = np.empty((h * 4, w * 4, 3), dtype=np.uint8)
    tile, pad = 256, 64
    with torch.inference_mode():
        for y in range(0, h, tile):
            for x in range(0, w, tile):
                bottom, right = min(y + tile, h), min(x + tile, w)
                if wrap:
                    rows = np.arange(y - pad, bottom + pad) % h
                    cols = np.arange(x - pad, right + pad) % w
                    crop = rgb[np.ix_(rows, cols)]
                    oy = ox = pad * 4
                else:
                    y0, x0 = max(0, y - pad), max(0, x - pad)
                    crop = rgb[y0:min(h, bottom + pad), x0:min(w, right + pad)].copy()
                    oy, ox = (y - y0) * 4, (x - x0) * 4
                tensor = torch.from_numpy(crop).permute(2, 0, 1)[None]
                tensor = tensor.to(device="cuda", dtype=torch.bfloat16).div_(255)
                sr = model(tensor)[0, :, oy:oy + (bottom - y) * 4, ox:ox + (right - x) * 4]
                if not torch.isfinite(sr).all():
                    raise ValueError("HAT produced non-finite pixels")
                output[y * 4:bottom * 4, x * 4:right * 4] = (
                    sr.float().clamp_(0, 1).mul_(255).round_().byte().permute(1, 2, 0).cpu().numpy()
                )
    return PillowImage.fromarray(output)


def render_hat(work, scratch, original, wrap):
    from resources import gpu_turn

    source = scratch / "hat-input.png"
    target = scratch / "hat-output.png"
    original.save(source)
    # A fresh process returns both the CUDA context and host memory to the next render.
    launcher = (
        "import sys, torch; from pathlib import Path; from PIL import Image; "
        "from remaster_texture_bank import model_load, upscale; "
        "model = model_load(Path(sys.argv[1]), int(sys.argv[2])); torch.cuda.reset_peak_memory_stats(); "
        "source = Image.open(sys.argv[3]); upscale(source, model, sys.argv[5] == 'wrap').save(sys.argv[4]); "
        "print(f'HAT VRAM peak: {torch.cuda.max_memory_reserved() / 2**30:.2f} GiB')"
    )
    with gpu_turn(RESOURCE_LOCK, "texture") as budget:
        subprocess.run(
            [sys.executable, "-u", "-c", launcher, str(work), str(budget), str(source),
             str(target), "wrap" if wrap else "clamp"],
            cwd=Path(__file__).resolve().parent, check=True, timeout=300,
        )
    with PillowImage.open(target) as restored:
        return restored.copy()


def fidesr_cache_path(work, original, wrap):
    edge = b"/wrap16" if wrap else b"/clamp"
    signature = hashlib.sha256(FIDESR_RECIPE + edge + struct.pack("<II", *original.size) + original.tobytes())
    return work / "fidesr-cache" / (signature.hexdigest() + ".png")


def run_fidesr(work, input_path, output, *, live=None, labels=None):
    from resources import gpu_turn, stop_worker

    repo = work / "FiDeSR"
    weights = work / "weights"
    launcher = Path(__file__).with_name("run_fidesr_worker.py").resolve()
    env = dict(os.environ, PYTHONPATH=str(work / "FiDeSR-runtime"), HF_HUB_OFFLINE="1",
               TRANSFORMERS_OFFLINE="1", TQDM_DISABLE="1")
    if live:
        live.update("gpu", current=next(iter(labels.values()), None))
        config = output.parent / "telemetry.json"
        write_json(config, {"status": str(live.path), "state": live.state, "inputs": labels})
        env["MW_TEXTURE_TELEMETRY"] = str(config)
    with gpu_turn(RESOURCE_LOCK, "texture") as budget:
        if live:
            live.update("loading")
        command = [sys.executable, "-u", str(launcher), str(budget), str(repo / "test_fidesr.py"),
                   "--input_image", str(input_path), "--output_dir", str(output),
                   "--pretrained_model_path", str(weights / "stable-diffusion-2-1-base"),
                   "--pretrained_path", str(weights / "fidesr.pkl"), "--align_method", "wavelet",
                   "--process_size", "32",
                   "--vae_encoder_tiled_size", "384", "--vae_decoder_tiled_size", "96",
                   "--latent_tiled_size", "72", "--latent_tiled_overlap", "24",
                   "--lf_scale", "0.12", "--hf_scale", "0.22"]
        with subprocess.Popen(command, cwd=repo, env=env) as worker:
            try:
                code = worker.wait(timeout=300)
            finally:
                if worker.poll() is None:
                    stop_worker(worker)
            if code:
                raise subprocess.CalledProcessError(code, command)


def cached_fidesr_batch(work, scratch, images, *, live=None, labels=None):
    import numpy as np

    pending = [(path, frame) for path, frame in images.items() if not path.is_file()]
    offset = 0
    while offset < len(pending):
        part = pending[offset:offset + 8]
        if any(max(frame.size) > 192 for _, frame in part):
            part = part[:4]
        offset += len(part)
        with TemporaryDirectory(dir=scratch, prefix="fidesr-views-") as tmp:
            inputs, outputs = Path(tmp) / "in", Path(tmp) / "out"
            inputs.mkdir()
            padded = {}
            for path, frame in part:
                # The upstream latent stitcher assumes both axes can hold its 72px
                # Gaussian window. At 4x with an 8:1 VAE, that is 144 source texels.
                if min(frame.size) < 144 and (frame.width // 2) * (frame.height // 2) > 72**2:
                    margin_x = max(0, 144 - frame.width) // 2
                    margin_y = max(0, 144 - frame.height) // 2
                    padded[path] = (margin_x * 4, margin_y * 4, *frame.size)
                    frame = PillowImage.fromarray(np.pad(
                        np.asarray(frame),
                        ((margin_y, max(0, 144 - frame.height) - margin_y),
                         (margin_x, max(0, 144 - frame.width) - margin_x), (0, 0)),
                        mode="reflect",
                    ))
                frame.save(inputs / path.name)
            if live:
                current_labels = {path.name: labels[path] for path, _ in part}
                run_fidesr(work, inputs, outputs, live=live, labels=current_labels)
                live.update("cache", current=None)
            else:
                run_fidesr(work, inputs, outputs)
            for path, frame in part:
                candidate = outputs / path.name
                with PillowImage.open(candidate) as result:
                    if path in padded:
                        x, y, width, height = padded[path]
                        if result.size != (max(144, width) * 4, max(144, height) * 4):
                            raise ValueError(f"FiDeSR returned an incompatible padded raster for {path.name}")
                        result.crop((x, y, x + width * 4, y + height * 4)).save(outputs / "cropped.png")
                        candidate = outputs / "cropped.png"
                    elif result.size != (frame.width * 4, frame.height * 4):
                        raise ValueError(f"FiDeSR returned an incompatible raster for {path.name}")
                    result.load()
                path.parent.mkdir(exist_ok=True)
                candidate.replace(path)


def tiled_fidesr(work, scratch, original, wrap, *, live=None, label=None):
    import numpy as np

    tile, overlap, context = 288, 32, 16
    source = np.asarray(original.convert("RGB"))
    h, w = source.shape[:2]

    def origins(length):
        end = max(0, length - tile)
        count = (end + tile - overlap - 1) // (tile - overlap) + 1
        return np.linspace(0, end, count).round().astype(int)

    pictures, positions = {}, []
    for top in origins(h):
        for left in origins(w):
            bottom, right = min(top + tile, h), min(left + tile, w)
            ys = np.arange(top - context, bottom + context)
            xs = np.arange(left - context, right + context)
            ys = ys % h if wrap else ys.clip(0, h - 1)
            xs = xs % w if wrap else xs.clip(0, w - 1)
            frame = PillowImage.fromarray(source[np.ix_(ys, xs)])
            path = fidesr_cache_path(work, frame, False)
            pictures[path] = frame
            positions.append((top, left, bottom, right, path))
    labels = {path: dict(label, tile=index, tiles=len(pictures), cached=path.exists())
              for index, path in enumerate(pictures, 1)} if live else None
    cached_fidesr_batch(work, scratch, pictures, live=live, labels=labels)
    if live:
        live.update("stitch", current=label)
    combined = np.zeros((h * 4, w * 4, 3), dtype=np.float32)
    coverage = np.zeros(combined.shape[:2], dtype=np.float32)

    def feather(start, stop, length):
        values = np.ones((stop - start) * 4, dtype=np.float32)
        size = min(overlap * 4, values.size)
        ramp = np.linspace(0.02, 1.0, size, dtype=np.float32)
        if start:
            values[:size] *= ramp
        if stop < length:
            values[-size:] *= ramp[::-1]
        return values

    margin = context * 4
    for top, left, bottom, right, path in positions:
        weight = feather(top, bottom, h)[:, None] * feather(left, right, w)[None, :]
        rect = np.s_[top * 4:bottom * 4, left * 4:right * 4]
        with PillowImage.open(path) as restored:
            patch = restored.crop((margin, margin, margin + weight.shape[1], margin + weight.shape[0]))
            combined[rect] += np.asarray(patch.convert("RGB")) * weight[:, :, None]
        coverage[rect] += weight
    if not np.all(coverage > 0):
        raise ValueError("FiDeSR tiles left uncovered texels")
    combined /= coverage[:, :, None]
    return PillowImage.fromarray(np.rint(combined).clip(0, 255).astype(np.uint8))


def small_fidesr_batch(work, scratch, requests, *, live=None, labels=None):
    import numpy as np

    inputs, crops, pending_labels = {}, {}, {}
    for cached, (original, wrap) in requests.items():
        if cached.is_file():
            continue
        rgb = original.convert("RGB")
        pad = 16 if wrap else 0
        if pad:
            rgb = PillowImage.fromarray(np.pad(np.asarray(rgb), ((pad, pad), (pad, pad), (0, 0)), mode="wrap"))
            raw_path = fidesr_cache_path(work, rgb, False)
            crops[cached] = (raw_path, (pad * 4, pad * 4, (pad + original.width) * 4, (pad + original.height) * 4))
        else:
            raw_path = cached
        inputs[raw_path] = rgb
        if live:
            pending_labels[raw_path] = labels[cached]
    cached_fidesr_batch(work, scratch, inputs, live=live, labels=pending_labels)
    for cached, (raw_path, box) in crops.items():
        temp = scratch / "cropped.png"
        with PillowImage.open(raw_path) as detail:
            detail.crop(box).save(temp)
        temp.replace(cached)


def fidesr_refinement(work, scratch, original, wrap, *, live=None, label=None):
    cached = fidesr_cache_path(work, original, wrap)
    if cached.is_file():
        return cached
    if original.width * original.height <= 160_000:
        small_fidesr_batch(work, scratch, {cached: (original, wrap)}, live=live, labels={cached: label})
    else:
        result = tiled_fidesr(work, scratch, original, wrap, live=live, label=label)
        temp = scratch / "fidesr-tiled.png"
        result.save(temp)
        cached.parent.mkdir(exist_ok=True)
        temp.replace(cached)
    return cached


def preserve_source_detail(original, restored, wrap):
    import numpy as np

    edge = "wrap" if wrap else "edge"
    output = []
    for source, candidate in zip(original.convert("RGB").split(), restored.split()):
        reduced = candidate.resize(source.size, PillowImage.Resampling.BOX)
        residual = np.asarray(source, dtype=np.int16) - np.asarray(reduced, dtype=np.int16)
        # Restore the detail already present in the source without sharpening new AI-only edges.
        padded = np.pad(residual, ((0, 0), (2, 2)), mode=edge).astype(np.float32)
        kernel = (1, 4, 6, 4, 1)
        width, height = source.size
        low = sum(weight * padded[:, i:i + width] for i, weight in enumerate(kernel)) / 16
        padded = np.pad(low, ((2, 2), (0, 0)), mode=edge)
        low = sum(weight * padded[i:i + height] for i, weight in enumerate(kernel)) / 16
        ordered = np.clip(0.95 * (residual - low) + 0.48 * low, -36, 36)
        encoded = np.rint(ordered + 128).astype(np.uint8)
        if wrap:
            # Supply bicubic interpolation with periodic neighbors on both sides of the UV seam.
            encoded = np.pad(encoded, 2, mode="wrap")
            w, h = restored.size
            correction = PillowImage.fromarray(encoded).resize((w + 16, h + 16), PillowImage.Resampling.BICUBIC)
            correction = correction.crop((8, 8, w + 8, h + 8))
        else:
            correction = PillowImage.fromarray(encoded).resize(restored.size, PillowImage.Resampling.BICUBIC)
        correction = np.asarray(correction, dtype=np.int16) - 128
        if wrap:
            margin = min(48, min(restored.size) // 2)
            t = np.maximum(np.arange(margin) - 3, 0) / max(margin - 4, 1)
            fade = t * t * (3 - 2 * t)
            correction[:margin] = np.rint(correction[:margin] * fade[:, None])
            correction[-margin:] = np.rint(correction[-margin:] * fade[::-1, None])
            correction[:, :margin] = np.rint(correction[:, :margin] * fade)
            correction[:, -margin:] = np.rint(correction[:, -margin:] * fade[::-1])
        corrected = np.asarray(candidate, dtype=np.int16) + correction
        output.append(PillowImage.fromarray(np.clip(corrected, 0, 255).astype(np.uint8)))
    return PillowImage.merge("RGB", output)


def native_mip_chain(asset, dds, result, scratch):
    upgraded = read_dds(dds)
    target = scratch / (dds.stem + ".pixels")
    fourcc = asset.format.to_bytes(4, "little").decode("ascii")
    if upgraded.format != asset.format or upgraded.levels != 1:
        raise ValueError(f"Unexpected DDS format or mip count for {dds.name}")

    def append_mip(stream, mip):
        encoded = BytesIO()
        mip.convert("RGBA").save(encoded, format="DDS", pixel_format=fourcc)
        data = encoded.getbuffer()[128:]
        if len(data) != mip_size(*mip.size, asset.format, 1):
            raise ValueError(f"Invalid {fourcc} mip for {dds.name}")
        stream.write(data)

    levels = max(result.size).bit_length()
    with target.open("wb") as out, dds.open("rb") as top, asset.source.open("rb") as source:
        top.seek(upgraded.offset)
        out.write(top.read(upgraded.size))
        append_mip(out, result.resize((asset.width * 2, asset.height * 2), PillowImage.Resampling.BOX))
        source.seek(asset.offset)
        raw = source.read(asset.size)
        if len(raw) != asset.size:
            raise ValueError(f"Truncated source mip chain for {dds.name}")
        out.write(raw)
        if 2 + asset.levels < levels:
            shift = asset.levels - 1
            w, h = max(1, asset.width >> shift), max(1, asset.height >> shift)
            last = mip_size(w, h, asset.format, 1)
            mip = pixels(image(asset.source, asset.offset + asset.size - last, asset.format, w, h, 1))
            for _ in range(2 + asset.levels, levels):
                mip = mip.resize((max(1, mip.width // 2), max(1, mip.height // 2)), PillowImage.Resampling.BOX)
                append_mip(out, mip)
    return image(target, 0, asset.format, upgraded.width, upgraded.height, levels)


def verify_original_mips(upgraded, original):
    if ((upgraded.width, upgraded.height) != (original.width * 4, original.height * 4)
            or upgraded.format != original.format or upgraded.levels < original.levels + 2):
        raise ValueError("Supplement changed the 4x scale, native format or original mip count")
    skip = mip_size(upgraded.width, upgraded.height, upgraded.format, 2)
    with upgraded.source.open("rb") as packed, original.source.open("rb") as source:
        packed.seek(upgraded.offset + skip)
        source.seek(original.offset)
        if packed.read(original.size) != source.read(original.size):
            raise ValueError("Supplement changed the original mip bytes")


def publish_bank(bank_assets, bank_path, protected, source_assets, selected):
    if bank_assets.keys() & protected:
        raise ValueError("Supplement unexpectedly contains a protected ID")
    staged = bank_path.with_suffix(".pending")
    write_pack(bank_assets, staged)
    written = bank(staged)
    if set(written) != set(bank_assets):
        raise ValueError("Written bank texture IDs did not round-trip")
    for key in selected:
        verify_original_mips(written[key], source_assets[key][0])
    staged.replace(bank_path)


def source_folder(source):
    return "Xbox-360" if source == "Xbox 360" else "PC"


def shadow_layout(key, asset, name, material_index):
    uses, roles, pairs, tiling = material_index
    return (asset.format == DXT3 and (name or "").startswith("SHD_") and set(uses.get(key, ())) == {0}
            and not roles.get(key) and not pairs.get(key) and tiling.get(key) == {0}
            and asset.width % 4 == 0 and asset.height % 4 == 0 and max(asset.width, asset.height) <= MAX_EDGE // 4)


def remaster_shadow(key, asset, scratch):
    import numpy as np

    original = pixels(asset)
    alpha = original.getchannel("A")
    native_alpha = np.asarray(alpha, dtype=np.int16)
    native_color = np.asarray(original)[:, :, :3]
    darkest, lightest = alpha.getextrema()
    if darkest == lightest or np.any(native_color != native_color[0, 0]):
        raise ShadowDrift(f"{key:08x} is not a constant-color shadow mask")

    with asset.source.open("rb") as stream:
        stream.seek(asset.offset)
        native_data = stream.read(asset.size)
    if len(native_data) != asset.size:
        raise ValueError(f"Truncated original mip chain for {key:08x}")
    color_block = np.frombuffer(native_data[8:16], dtype=np.uint8)
    top = scratch / f"{key:08x}.pixels"
    with top.open("wb") as stream:
        w, h = alpha.size
        for factor in (4, 2):
            enlarged = np.asarray(alpha.resize((w * factor, h * factor), PillowImage.Resampling.BICUBIC),
                                  dtype=np.float32)
            average = enlarged.reshape(h, factor, w, factor).mean(axis=(1, 3))
            residual = np.repeat(np.repeat(native_alpha - average, factor, axis=0), factor, axis=1)
            quantized = np.rint((enlarged + 0.65 * residual).clip(darkest, lightest) / 17).astype(np.uint8)
            tiles = quantized.reshape(h * factor // 4, 4, w * factor // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
            blocks = np.empty((tiles.shape[0], 16), np.uint8)
            # DXT3 stores pairs of explicit alpha nibbles before the RGB565 color block.
            blocks[:, :8] = tiles[:, 0::2] | (tiles[:, 1::2] << 4)
            blocks[:, 8:] = color_block
            stream.write(blocks.tobytes())
        stream.write(native_data)

    upgraded = image(top, 0, asset.format, asset.width * 4, asset.height * 4, asset.levels + 2)
    decoded = pixels(upgraded)
    roundtrip_alpha = decoded.getchannel("A")
    base_alpha = np.asarray(roundtrip_alpha.resize(alpha.size, PillowImage.Resampling.BOX), dtype=np.int16)
    mae = float(np.abs(base_alpha - native_alpha).mean())
    density_drift = abs(float(np.asarray(roundtrip_alpha).mean()) - float(native_alpha.mean()))
    if mae > 2.5 or density_drift > 0.6 or np.any(np.asarray(decoded)[:, :, :3] != native_color[0, 0]):
        raise ShadowDrift(f"Shadow {key:08x} changed coverage or color (MAE {mae:.2f}, mean {density_drift:.2f})")
    return upgraded, mae, density_drift


def shadow_pilot(assets, protected, material_index, selected, scratch, output, *, live=None, review=None):
    output.mkdir(parents=True, exist_ok=True)
    bank_path = output / "UnlimitedTextureSupplement.bin"
    report_path = output / "shadow-pilot.json"
    masks = bank(bank_path) if bank_path.is_file() else {}
    report = json.loads(report_path.read_text(encoding="utf-8")) if masks and report_path.is_file() else {}
    for key, entry in masks.items():
        if key not in assets or key in protected or not (assets[key][3] or "").startswith("SHD_"):
            raise ValueError(f"Existing bank at {bank_path} contains non-shadow or protected textures")
        verify_original_mips(entry, assets[key][0])
    report = {f"{key:08x}": report[f"{key:08x}"] for key in masks if f"{key:08x}" in report}
    verified = []
    for key in selected:
        if key not in assets or key in protected:
            raise ValueError(f"Protected or unknown shadow texture {key:08x}")
        asset, source, archive, name = assets[key]
        if not shadow_layout(key, asset, name, material_index):
            raise ValueError(f"Unverified native shadow layout for {key:08x}")
        if live:
            live.update("shadow", current=texture_info(key, asset, source, name))
        try:
            upgraded, mae, density_drift = remaster_shadow(key, asset, scratch)
        except ShadowDrift as exc:
            if review is None:
                raise
            review[f"{key:08x}"] = str(exc)
            print(str(exc), flush=True)
            continue
        masks[key] = upgraded
        verified.append(key)
        report[f"{key:08x}"] = {"name": name, "source": source, "archive": archive,
                               "size": [upgraded.width, upgraded.height], "alpha_mae": round(mae, 4),
                               "mean_alpha_drift": round(density_drift, 4)}
        print(f"{key:08x} {name}, alpha MAE={mae:.3f}, mean drift={density_drift:.3f}", flush=True)
    if verified:
        if live:
            live.update("verify")
        publish_bank(masks, bank_path, protected, assets, verified)
        write_json(report_path, report)


def shadow_production(assets, protected, material_index, scratch, output):
    sys.path.insert(0, str(RESOURCE_LOCK))
    from resources import exclusive

    output.mkdir(parents=True, exist_ok=True)
    with exclusive(output / "shadow.lock", wait=True):
        status_path = output / "shadow-progress.json"
        bank_path = output / "UnlimitedTextureSupplement.bin"
        review = json.loads(status_path.read_text("utf-8")).get("review", {}) if status_path.exists() else {}
        live = LiveStatus(output / "live.json")
        candidates = [key for key, (asset, _, _, name) in assets.items()
                      if key not in protected and shadow_layout(key, asset, name, material_index)]
        verified = set(bank(bank_path)) if bank_path.is_file() else set()
        if not verified <= set(candidates):
            raise ValueError("Existing shadow bank contains unexpected texture IDs")
        ready = [key for key in candidates if key not in verified and f"{key:08x}" not in review]

        def checkpoint(remaining):
            write_json(status_path, {"ready": [f"{key:08x}" for key in remaining],
                                     "verified": [f"{key:08x}" for key in sorted(verified)],
                                     "review": review, "total": len(candidates)})

        checkpoint(ready)
        for offset in range(0, len(ready), 24):
            group = ready[offset:offset + 24]
            extra = sum(mip_size(a.width * 4, a.height * 4, a.format, a.levels + 2)
                        for a in (assets[key][0] for key in group))
            needed = (bank_path.stat().st_size if bank_path.exists() else 0) + 2 * extra + 2**20
            live.update("preparing", current=None, batch=[f"{key:08x}" for key in group])
            while shutil.disk_usage(output).free < needed:
                live.update("disk", required_bytes=needed)
                time.sleep(5)
            with TemporaryDirectory(dir=scratch, prefix="shadows-") as part:
                shadow_pilot(assets, protected, material_index, group, Path(part), output, live=live, review=review)
            verified = set(bank(bank_path)) if bank_path.is_file() else set()
            checkpoint(ready[offset + len(group):])
        live.update("complete", current=None, batch=[])


def pilot(work, scratch, protected, assets, selected, wrapped, hat_fallback, output=None, *, previews=True, live=None):
    sys.path.insert(0, str(RESOURCE_LOCK))
    import numpy as np
    output = output or work / "pilot"
    output.mkdir(parents=True, exist_ok=True)
    bank_path = output / "UnlimitedTextureSupplement.bin"
    bank_assets = bank(bank_path) if bank_path.is_file() else {}
    together, labels = {}, {}
    for key in selected:
        if key in protected or key not in assets:
            raise ValueError(f"Protected or unknown texture {key:08x}")
        asset, platform, _, name = assets[key]
        if asset.format not in FOURCC or max(asset.width, asset.height) > MAX_EDGE // 4:
            raise ValueError(f"Pilot requires a 4×-compatible DDS color texture {key:08x}")
        source = pixels(asset)
        if source.getchannel("A").getextrema() != (255, 255):
            raise ValueError(f"Pilot cannot interpret the alpha role of {key:08x}")
        if key not in hat_fallback and asset.width * asset.height <= 160_000:
            repeat = key in wrapped
            cached = fidesr_cache_path(work, source, repeat)
            together[cached] = (source, repeat)
            labels[cached] = texture_info(key, asset, platform, name)
    print(f"Preparing batch: {' '.join(f'{key:08x}' for key in selected)}", flush=True)
    small_fidesr_batch(work, scratch, together, live=live, labels=labels)
    for key in selected:
        asset, source, _, name = assets[key]
        original = pixels(asset)
        repeat = key in wrapped
        label = texture_info(key, asset, source, name)
        method = "hat" if key in hat_fallback else "fidesr"
        print(f"Rendering {key:08x} {name or ''} [{source}] {original.size} with {method}", flush=True)
        if key in hat_fallback:
            result = render_hat(work, scratch, original, repeat)
        else:
            refinement = fidesr_refinement(work, scratch, original, repeat, live=live, label=label)
            with PillowImage.open(refinement) as model_output:
                result = model_output.convert("RGB")
        if method == "fidesr" and min(original.size) <= 64 and max(original.size) >= 4 * min(original.size):
            # Thin, heavily compressed strips can make the model amplify block noise
            # into large strokes. Constrain the AI contribution only for this shape.
            baseline = original.convert("RGB").resize(result.size, PillowImage.Resampling.LANCZOS)
            result = PillowImage.blend(baseline, result, 0.45)
        if live:
            live.update("encode", current=label)
        result = preserve_source_detail(original, result, repeat)
        rebuilt = np.asarray(result.resize(original.size, PillowImage.Resampling.BOX), dtype=np.int16)
        mae = float(np.abs(rebuilt - np.asarray(original.convert("RGB"), dtype=np.int16)).mean())
        if mae > 12:
            raise ColorDrift(key, mae)
        image_out = scratch
        if previews:
            platform = source_folder(source)
            original_out = work / "Originales" / platform / "Muestras"
            image_out = output / "Muestras" / platform
            original_out.mkdir(parents=True, exist_ok=True)
            image_out.mkdir(parents=True, exist_ok=True)
            original.save(original_out / f"{key:08x}-original.png")
            result.save(image_out / f"{key:08x}-{method}-detail.png")
        dds = image_out / f"{key:08x}.dds"
        fourcc = asset.format.to_bytes(4, "little").decode("ascii")
        result.convert("RGBA").save(dds, format="DDS", pixel_format=fourcc)
        bank_assets[key] = native_mip_chain(asset, dds, result, scratch)
        print(f"{key:08x} {original.size} -> {result.size}, {method}, RGB MAE={mae:.2f}", flush=True)
    if live:
        live.update("verify", current=None)
    publish_bank(bank_assets, bank_path, protected, assets, selected)


def production(work, scratch, protected, assets, material_index, output, plan_only):
    sys.path.insert(0, str(RESOURCE_LOCK))
    from resources import exclusive

    output.mkdir(parents=True, exist_ok=True)
    uses, roles, pairs, tiling = material_index
    with exclusive(output / "production.lock", wait=True):
        live = LiveStatus(output / "live.json")
        review_path = output / "reviewed-surfaces.json"
        reviewed = {}
        if review_path.is_file():
            for row in json.loads(review_path.read_text(encoding="utf-8")):
                key = int(row["id"], 16)
                if key in reviewed or key not in assets or key in protected:
                    raise ValueError(f"Unexpected reviewed texture ID {key:08x}")
                asset, source, archive, name = assets[key]
                if (row["name"], row["source"], row["archive"], row["size"]) != (
                        name, source, archive, [asset.width, asset.height]):
                    raise ValueError(f"Source changed since the visual review of {key:08x}")
                reviewed[key] = row["review"]

        bank_path = output / "UnlimitedTextureSupplement.bin"
        existing = bank(bank_path) if bank_path.is_file() else {}
        if set(existing) & protected or not set(existing) <= set(assets):
            raise ValueError("Staged texture bank contains a protected or unknown ID")
        for key, entry in existing.items():
            verify_original_mips(entry, assets[key][0])

        catalog = {}
        for key, (asset, source, archive, name) in assets.items():
            effect_ids = set(uses.get(key, ()))
            material_role = roles.get(key, set())
            companions = pairs.get(key, set())
            if key in existing:
                status = "verified_fidesr"
            elif material_role:
                status = "review_map_role"
            elif companions:
                status = "review_pbr_material"
            elif not effect_ids or not effect_ids <= COLOR_EFFECTS:
                status = "review_shader_or_ui"
            elif asset.format not in FOURCC or max(asset.width, asset.height) > MAX_EDGE // 4:
                status = "review_format_or_scale"
            elif pixels(asset).getchannel("A").getextrema() != (255, 255):
                status = "review_alpha"
            elif len(tiling.get(key, ())) > 1 or not tiling.get(key, set()) <= {0, 3}:
                status = "review_uv_wrap"
            elif key not in reviewed and (not name or min(asset.width, asset.height) < 32
                                          or not SURFACE_DETAIL.search(name) or GRAPHIC_DETAIL.search(name)):
                status = "review_texture_content"
            else:
                status = "ready_fidesr"
            catalog[key] = {"id": f"{key:08x}", "name": name, "source": source, "archive": archive,
                            "size": [asset.width, asset.height], "status": status,
                            "native_effect_ids": sorted(effect_ids), "roles": sorted(material_role),
                            "linked_maps": [[role, f"{companion:08x}"] for role, companion in sorted(companions)],
                            "repeat_uv": tiling.get(key) == {3}}
            if key in reviewed:
                catalog[key]["review"] = reviewed[key]
                if status not in {"ready_fidesr", "verified_fidesr"}:
                    raise ValueError(f"Reviewed texture {key:08x} still requires {status}")

        ready = [key for key, row in catalog.items() if row["status"] == "ready_fidesr"]
        ready.sort(key=lambda key: (max(assets[key][0].width, assets[key][0].height) > 512,
                                    not catalog[key]["repeat_uv"], catalog[key]["source"] != "Xbox 360",
                                    assets[key][0].width * assets[key][0].height, key))
        if len(ready) + len(existing) > 2048:
            raise ValueError("A production bank can hold at most 2048 texture IDs")

        def checkpoint(active=(), error=None):
            counts = dict(Counter(row["status"] for row in catalog.values()))
            current = [{field: catalog[key][field] for field in ("id", "name", "source", "size")} for key in active]
            status = {"protected_8k_bank": len(protected), "active": current,
                      "error": error, "counts": counts, "textures": list(catalog.values())}
            path = output / "progress.json"
            write_json(path, status)
            print(f"{counts} | active: {current}" if current else counts, flush=True)

        checkpoint()
        if plan_only:
            return
        wrapped = {key for key in ready if catalog[key]["repeat_uv"]}
        for offset in range(0, len(ready), 8):
            group = ready[offset:offset + 8]
            while group:
                checkpoint(group)
                live.update("preparing", current=None, batch=[f"{key:08x}" for key in group])
                try:
                    with TemporaryDirectory(dir=scratch, prefix="pack-") as batch_work:
                        pilot(work, Path(batch_work), protected, assets, group, wrapped, set(), output,
                              previews=False, live=live)
                except ColorDrift as exc:
                    catalog[exc.key]["status"] = "review_render_quality"
                    catalog[exc.key]["quality_error"] = str(exc)
                    group.remove(exc.key)
                    print(str(exc), flush=True)
                    continue
                except (ValueError, OSError, RuntimeError, subprocess.SubprocessError) as exc:
                    checkpoint(group, str(exc))
                    live.update("error", error=str(exc))
                    raise
                break
            for key in group:
                catalog[key]["status"] = "verified_fidesr"
            checkpoint()
        live.update("complete", current=None, batch=[])


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("game", type=Path)
    cli.add_argument("--work", type=Path, default=WORK)
    cli.add_argument("--preview", nargs="+", type=lambda value: int(value, 16))
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--pilot", nargs="+", type=lambda value: int(value, 16))
    mode.add_argument("--production", action="store_true", help="Resume the verified production queue")
    mode.add_argument("--shadow-pilot", nargs="+", type=lambda value: int(value, 16),
                      help="Stage separately verified DXT3 shadow masks")
    mode.add_argument("--shadow-production", action="store_true", help="Resume all verifiable DXT3 shadow masks")
    cli.add_argument("--output", type=Path, help="Separate output directory for the chosen pilot batch")
    cli.add_argument("--plan-only", action="store_true", help="Write the production queue without running inference")
    cli.add_argument("--console-source", nargs="*", type=lambda value: int(value, 16), default=[])
    cli.add_argument("--wrap", nargs="*", type=lambda value: int(value, 16), default=[])
    cli.add_argument("--hat", nargs="*", type=lambda value: int(value, 16), default=[],
                     help="Use the HAT fallback for these selected textures")
    args = cli.parse_args()
    args.work = args.work.resolve()
    args.work.mkdir(parents=True, exist_ok=True)
    if not set(args.hat) <= set(args.pilot or []):
        cli.error("--hat textures must also be supplied to --pilot")
    if args.plan_only and not args.production:
        cli.error("--plan-only requires --production")
    with TemporaryDirectory(dir=args.work, prefix="inventory-") as scratch:
        game = args.game.resolve()
        material_index = None
        if args.production or args.shadow_pilot or args.shadow_production:
            material_index = (defaultdict(Counter), defaultdict(set), defaultdict(set), defaultdict(set))
        shadow_mode = args.shadow_pilot or args.shadow_production
        report_path = (Path(scratch) if shadow_mode else args.work / "Originales") / "inventory.json"
        report_path.parent.mkdir(parents=True, exist_ok=True)
        protected, assets = inventory(game, Path(scratch), report_path, material_index)
        for key in args.console_source:
            if key not in assets or assets[key][1] != "Xbox 360":
                raise ValueError(f"Xbox 360 is not the verified source for {key:08x}")
        if args.preview:
            for key in args.preview:
                asset, source, archive, name = assets[key]
                frame = pixels(asset)
                frame.thumbnail((768, 768))
                path = args.work / "Originales" / source_folder(source) / "Muestras"
                path.mkdir(parents=True, exist_ok=True)
                frame.save(path / f"{key:08x}-inspection.png")
                print(f"{key:08x} [{source}] {archive} {name}", flush=True)
        if args.pilot:
            pilot(args.work, Path(scratch), protected, assets, args.pilot, set(args.wrap), set(args.hat),
                  args.output.resolve() if args.output else None)
        if args.production:
            production(args.work, Path(scratch), protected, assets, material_index,
                       args.output.resolve() if args.output else args.work / "production", args.plan_only)
        if args.shadow_pilot:
            sys.path.insert(0, str(RESOURCE_LOCK))
            from resources import exclusive

            target = args.output.resolve() if args.output else args.work / "shadow-pilot"
            target.mkdir(parents=True, exist_ok=True)
            with exclusive(target / "shadow.lock", wait=True):
                shadow_pilot(assets, protected, material_index, args.shadow_pilot, Path(scratch), target)
        if args.shadow_production:
            shadow_production(assets, protected, material_index, Path(scratch),
                              args.output.resolve() if args.output else args.work / "shadow-pilot")


if __name__ == "__main__":
    main()
