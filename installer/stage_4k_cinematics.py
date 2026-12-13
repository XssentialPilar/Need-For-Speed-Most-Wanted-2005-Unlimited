"""Stage finished Xbox cinematic restorations and fill uncovered frames from the verified 4K masters."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def checksum(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def probe(path, entries):
    return json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_entries", entries, "-show_data_hash", "sha256",
        "-of", "json", str(path)
    ]))


def inspect_video(path, frames):
    data = probe(path, "stream=codec_name,codec_tag_string,width,height,pix_fmt,nb_frames,time_base,has_b_frames,"
                 "r_frame_rate,color_space,color_transfer,color_primaries,color_range,extradata_hash:"
                 "packet=pts,dts,duration,flags")
    streams, packets = data["streams"], data["packets"]
    require(len(streams) == 1, f"Expected one video track in {path}")
    info = streams[0]
    expected = {"codec_name": "hevc", "codec_tag_string": "hvc1", "width": 3840, "height": 2160,
                "pix_fmt": "yuv420p", "time_base": "1/120000", "r_frame_rate": "30/1", "color_space": "bt709",
                "color_transfer": "bt709", "color_primaries": "bt709", "color_range": "tv", "has_b_frames": 0}
    require(all(info.get(k) == v for k, v in expected.items()), f"Incompatible video format in {path}")
    require(int(info["nb_frames"]) == len(packets) == frames, f"Incorrect frame count in {path}")
    require(all(p["pts"] == p["dts"] == n*4000 and p["duration"] == 4000
                for n, p in enumerate(packets)), f"Broken frame clock in {path}")
    return info, packets


def run_ffmpeg(args):
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-xerror", "-nostdin", "-n", *map(str, args)], check=True)


def packets(path):
    return [p["data_hash"] for p in probe(path, "packet=data_hash")["packets"]]


def join_partial(base, frames, blocks, output):
    base_info, timing = inspect_video(base, frames)
    restored = sum(count for _, count in blocks)
    # Copy intact HEVC packets up to the latest independent frame of the base stream.
    cut = max(i for i, p in enumerate(timing) if i <= restored and "K" in p["flags"])
    require(cut > 0, "Restored prefix ends before the first usable switch point")
    with TemporaryDirectory(dir=output.parent) as scratch:
        tmp = Path(scratch)
        inputs, expected = [], []
        for path, count in blocks:
            if len(expected) == cut:
                break
            info, _ = inspect_video(path, count)
            require(info["extradata_hash"] == base_info["extradata_hash"], f"HEVC parameter sets differ for {path}")
            take = min(count, cut-len(expected))
            dest = tmp / f"part-{len(inputs):04d}.mp4"
            if take < count:
                run_ffmpeg(["-i", path, "-map", "0:v:0", "-frames:v", take, "-c", "copy", dest])
            else:
                link_or_copy(path, dest)
            expected.extend(packets(path)[:take])
            inputs.append(dest)
        tail = tmp / "tail.mp4"
        # Input seeking starts at the selected keyframe (the stream has no B frames).
        run_ffmpeg(["-ss", f"{cut/30:.9f}", "-i", base, "-map", "0:v:0", "-c", "copy", tail])
        inputs.append(tail)
        listing = tmp / "parts.ffconcat"
        listing.write_text("".join(f"file '{p.name}'\n" for p in inputs), encoding="ascii")
        run_ffmpeg(["-f", "concat", "-safe", "1", "-i", listing, "-map", "0:v:0", "-c", "copy",
                    "-bsf:v", "setts=pts=N*4000:dts=N*4000:duration=4000:time_base=1/120000",
                    "-tag:v", "hvc1", "-video_track_timescale", "120000", "-movflags", "+faststart+write_colr", output])
        inspect_video(output, frames)
        require(packets(output) == expected + packets(base)[cut:], "Compressed frames changed at restoration join")
    return cut


def choose(scene, root, partial_dir):
    name, frames, base_sha = scene["scene"], scene["frames"], scene["master_sha256"]
    base = root / "esrgan-original-rate" / "MOVIES_HEVC" / scene["game_files"][0]
    require(checksum(base) == base_sha, f"4K base checksum mismatch for {name}")
    restored_dir = root / "esrgan-restored" / name
    for method, cas in [("deh264", 0.25), ("hfgat", 0.15)]:
        stem = f"{name}-4K30-{method}-CAS{cas:.3f}"
        marker = restored_dir / f"{stem}-verified.json"
        if marker.is_file():
            m = load(marker)
            video = restored_dir / f"{stem}.mp4"
            require((m["frames"], m["fps"], m["method"], m["cas_mix"], m["input_sha256"], m["audio_pcm_sha256"])
                    == (frames, 30, method, cas, base_sha, scene["audio_pcm_sha256"]), f"Wrong master metadata for {name}")
            require(checksum(video) == m["master_sha256"], f"Restored master checksum mismatch for {name}")
            return video, m["master_sha256"], {"method": method, "cas_mix": cas, "restored_frames": frames,
                                               "hfgat_frames": frames if method == "hfgat" else m.get("hfgat_frames", 0)}
    work = restored_dir / f"{name}-4K30-deh264-CAS0.250-{base_sha[:12]}-12-1280"
    blocks = []
    for start in range(0, frames, 12):
        video = work / f"part-{start:05d}.mp4"
        marker = video.with_suffix(".json")
        if not marker.is_file():
            break
        info = load(marker)
        count = min(12, frames-start)
        require(info["frames"] == count and checksum(video) == info["sha256"], f"Invalid restored block {video}")
        blocks.append((video, count))
    if blocks:
        video = partial_dir / f"{name}.mp4"
        cut = join_partial(base, frames, blocks, video)
        return video, checksum(video), {"method": "deh264+base", "cas_mix": 0.25, "restored_frames": cut,
                                        "verified_prefix_frames": sum(n for _, n in blocks)}
    return base, base_sha, {"method": "4k-base", "restored_frames": 0}


def link_or_copy(source, target):
    try:
        os.link(source, target)
    except OSError:
        shutil.copyfile(source, target)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("remaster", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("codec", type=Path)
    args = cli.parse_args()
    root = args.remaster.resolve()
    output = args.output.resolve()
    require(not output.exists(), f"Choose an unused staging directory: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    base = root / "esrgan-original-rate"
    catalog, manifest = load(base / "catalog-verified.json"), load(base / "integration-verified.json")
    require(catalog["fps"] == manifest["fps"] == 30 and catalog["size"] == "3840x2160", "Wrong source catalog")
    rows = {r["filename"]: r for r in manifest["files"]}
    aliases = {f for s in catalog["verified"] for f in s["game_files"]}
    require(len(set(s["scene"] for s in catalog["verified"])) == catalog["scenes"] == manifest["scenes"] and
            len(catalog["verified"]) == catalog["scenes"] and
            sum(s["frames"] for s in catalog["verified"]) == catalog["frames"] and
            sum(len(s["game_files"]) for s in catalog["verified"]) == len(rows) and
            len(rows) == manifest["companions"] == len(manifest["files"]) and set(rows) == aliases, "Catalog mismatch")
    counts = Counter()
    with TemporaryDirectory(dir=output.parent) as scratch:
        work = Path(scratch)
        stage = work / "bundle"
        tracks = stage / "MOVIES_HEVC"
        tracks.mkdir(parents=True)
        for scene in catalog["verified"]:
            video, sha, treatment = choose(scene, root, work)
            inspect_video(video, scene["frames"])
            for alias in scene["game_files"]:
                row = rows[alias]
                require(Path(alias).name == alias and alias.endswith(".mp4") and row["scene"] == scene["scene"] and
                        row["video_sha256"] == scene["master_sha256"], f"Invalid alias {alias}")
                link_or_copy(video, tracks / alias)
                row.update(video_sha256=sha, restoration=treatment)
            counts[treatment["method"]] += 1
            print(f"{scene['scene']}: {treatment['method']} ({scene['frames']} frames)", flush=True)
        manifest.update(size=catalog["size"], frames=catalog["frames"], treatments=dict(counts))
        (stage / "integration-verified.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
        shutil.copytree(args.codec, tracks / "codec")
        stage.rename(output)
    print(f"{manifest['scenes']} unique scenes, {len(rows)} localized names: {output}", flush=True)


if __name__ == "__main__":
    main()
