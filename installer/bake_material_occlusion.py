"""Compile linear ambient-visibility masks keyed by the game's diffuse texture IDs."""

import argparse
import json
import math
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image as PillowImage

from compile_textures import Image, L8, game_hash, write_pack


def reconstruct_height(image, green, validity=None):
    normals = np.asarray(image.convert("RGB"), dtype=np.float32) / 127.5 - 1
    nz = np.maximum(normals[..., 2], 0.15)
    dx = np.clip(-normals[..., 0] / nz, -2, 2)
    dy = np.clip(normals[..., 1] / nz, -2, 2)
    # Remove the overall tilt before integrating the repeating texel grid.
    if validity is None:
        dx -= dx.mean()
        dy -= dy.mean()
    else:
        dx = np.where(validity, dx - dx[validity].mean(), 0)
        dy = np.where(validity, dy - dy[validity].mean(), 0)
    fy = 2 * math.pi * np.fft.fftfreq(dx.shape[0])[:, None]
    fx = 2 * math.pi * np.fft.fftfreq(dx.shape[1])[None, :]
    dx_spectrum, dy_spectrum = np.fft.fft2(dx), np.fft.fft2(dy)
    # Limit drift from normals that are not the gradient of a single height field.
    denominator = fx**2 + fy**2 + (2 * math.pi / 64)**2
    direction = 1 if green == "up" else -1
    return np.fft.ifft2((-1j * fx * dx_spectrum - 1j * fy * direction * dy_spectrum) / denominator).real


def horizon_mask(height, radius, strength, wrap, validity=None):
    offsets = sorted({max(1, round(radius * f)) for f in (0.10, 0.20, 0.34, 0.53, 0.76, 1.0)})
    height = np.asarray(height, dtype=np.float32)
    rows, columns = height.shape
    padded = np.pad(height, radius, mode="wrap" if wrap else "edge")
    domain = np.pad(validity, radius, mode="wrap" if wrap else "edge") if validity is not None else None

    def shifted(x, y, field=padded):
        return field[radius + y:radius + y + rows, radius + x:radius + x + columns]

    dx = (shifted(1, 0) - shifted(-1, 0)) * 0.5
    dy = (shifted(0, 1) - shifted(0, -1)) * 0.5
    if domain is not None:
        dx = np.where(shifted(1, 0, domain) & shifted(-1, 0, domain), dx, 0.0)
        dy = np.where(shifted(0, 1, domain) & shifted(0, -1, domain), dy, 0.0)
    obscurance = np.zeros_like(height)
    for direction in range(16):
        angle = direction * math.tau / 16
        cos, sin = math.cos(angle), math.sin(angle)
        horizon = np.full_like(height, -math.pi / 2)
        for offset in offsets:
            x, y = round(offset * cos), round(offset * sin)
            distance = math.hypot(x, y)
            slope = (shifted(x, y) - height) / distance
            # Preserve the local tangent plane and suppress small normal-map compression steps.
            tangent = (dx * x + dy * y) / distance
            obstruction = np.arctan(slope) - np.arctan(tangent)
            falloff = 1 - 0.30 * (distance / radius)**2
            if domain is not None:
                obstruction = np.where(shifted(x, y, domain), obstruction, 0.0)
            np.maximum(horizon, obstruction * falloff, out=horizon)
        obscurance += np.sin(np.maximum(0.0, horizon - 0.035))**2
    if validity is not None:
        obscurance[~validity] = 0.0
    return np.rint(np.clip(1 - strength * obscurance / 16, 0, 1) * 255).astype(np.uint8)


def material_mask(entry, base):
    channels = [key for key in ("ao", "height", "normal") if key in entry]
    if len(channels) != 1:
        raise ValueError("Each material requires exactly one authored AO, height, or normal map.")
    channel, = channels
    validity = None
    with PillowImage.open(base / entry[channel]) as image:
        if not all(edge <= 2048 and edge >= 4 and (edge & (edge - 1)) == 0 for edge in image.size):
            raise ValueError("Material maps must use power-of-two dimensions between 4 and 2048.")
        if channel == "ao":
            return np.asarray(image.getchannel("R") if image.mode in ("RGB", "RGBA") else image.convert("L")).copy()
        if channel == "normal":
            green = entry.get("green")
            if green not in ("up", "down"):
                raise ValueError("A normal map needs an explicit green channel convention.")
            if entry.get("validity") == "alpha":
                validity = np.asarray(image.convert("RGBA").getchannel("A")) > 127
                if not np.any(validity):
                    return np.full((image.height, image.width), 255, dtype=np.uint8)
            height = reconstruct_height(image, green, validity)
        else:
            source = image if image.mode in ("I", "F") or image.mode.startswith("I;16") else image.convert("L")
            height = np.array(source, dtype=np.float32)
            relief = float(entry["relief_texels"])
            if height.ndim != 2 or not np.isfinite(height).all() or not math.isfinite(relief) or relief < 0:
                raise ValueError("Use a finite, single-channel height map and a non-negative relief scale.")
            height -= height.min()
            span = height.max()
            if span > 0:
                height *= relief / float(span)
    radius = int(entry.get("radius", 18))
    strength = float(entry.get("strength", 1.0))
    if not (2 <= radius <= 64 and 0 <= strength <= 2):
        raise ValueError("Radius must be 2–64 texels and strength must be 0–2.")
    return horizon_mask(height, radius, strength, entry.get("wrap", True), validity)


def encode_mask(samples, raw):
    mip = PillowImage.fromarray(samples)
    width, height = mip.size
    levels = max(width, height).bit_length()
    with raw.open("wb") as stream:
        for _ in range(levels):
            stream.write(mip.tobytes())
            mip = mip.resize((max(1, mip.width // 2), max(1, mip.height // 2)),
                             PillowImage.Resampling.BOX)
    return Image(raw, 0, raw.stat().st_size, L8, width, height, levels)


def build(manifest, output, previews):
    entries = json.loads(manifest.read_text(encoding="utf-8"))["materials"]
    if not 1 <= len(entries) <= 2048:
        raise ValueError("A pack must contain 1–2048 material texture IDs.")
    output.parent.mkdir(parents=True, exist_ok=True)
    if previews is not None:
        previews.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent, prefix="build-ao-") as directory:
        scratch = Path(directory)
        textures = {}
        for entry in entries:
            identifier = game_hash(entry["diffuse"])
            if not identifier or identifier in textures:
                raise ValueError(f"Repeated or invalid texture ID: {entry['diffuse']}")
            samples = material_mask(entry, manifest.parent)
            if previews is not None:
                PillowImage.fromarray(samples).save(previews / f"{identifier:08x}.png")
            textures[identifier] = encode_mask(samples, scratch / f"{identifier:08x}.l8")
            shadowed = np.count_nonzero(samples < 250)
            print(f"{entry['diffuse']} ({identifier:08x}): {shadowed:,}/{samples.size:,} shaded texels")
        pending = scratch / output.name
        write_pack(textures, pending)
        pending.replace(output)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("manifest", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("--previews", type=Path)
    options = cli.parse_args()
    build(options.manifest, options.output, options.previews)
