"""Stage validated console VP6 films for the PC player's MOVIES_HD folder."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import tempfile

HEADER = struct.Struct("<4sI4sHHIIII")
CHUNK = struct.Struct("<4sI")
FORMATS = {(1024, 576), (1280, 720), (1920, 1080), (1920, 1088)}
VIDEO = {b"MV0K", b"MV0F"}
AUDIO = {b"SCHl", b"SCCl", b"SCDl", b"SCEl"}


def pc_header(stream, length, pal):
    raw = stream.read(HEADER.size)
    if len(raw) != HEADER.size:
        raise ValueError("incomplete header")
    magic, header_size, tag, width, height, frames, maximum, rate, scale = HEADER.unpack(raw)
    target_rate = 25 if pal else 30000 / 1001
    if (magic != b"MVhd" or header_size != HEADER.size or tag not in (b"06PV", b"vp60", bytes(4))
            or (width, height) not in FORMATS or not 0 < frames or not 0 < maximum <= length
            or not scale or abs(rate / scale - target_rate) > 0.1 or length >= 2**31):
        raise ValueError("unsupported console stream")

    seen_frames, largest, audio_header, audio_packets = 0, 0, False, 0
    while stream.tell() < length:
        position = stream.tell()
        raw = stream.read(CHUNK.size)
        if len(raw) != CHUNK.size:
            raise ValueError(f"incomplete packet at {position}")
        tag, count = CHUNK.unpack(raw)
        if count < CHUNK.size or position + count > length:
            raise ValueError(f"invalid packet length at {position}")
        if tag in VIDEO:
            size = count - CHUNK.size
            if not size or size > (maximum + 3) & ~3 or (not seen_frames and tag != b"MV0K"):
                raise ValueError(f"invalid video packet at {position}")
            if tag == b"MV0K":
                key = stream.read(8)
                if size <= len(key) or key[0] & 0x80 or key[1] >> 3 > 8:
                    raise ValueError(f"invalid VP6 keyframe at {position}")
                offset = 4 if key[0] & 1 or not key[1] & 6 else 2
                if tuple(key[offset:offset + 2]) != ((height + 15) // 16, (width + 15) // 16):
                    raise ValueError(f"unexpected coded dimensions at {position}")
            largest = max(largest, size)
            seen_frames += 1
        elif tag in AUDIO:
            audio_header |= tag == b"SCHl"
            audio_packets += tag == b"SCDl"
        elif tag != bytes(4) or count != CHUNK.size:
            raise ValueError(f"unknown packet at {position}")
        stream.seek(position + count)
    if seen_frames != frames or not audio_header or not audio_packets:
        raise ValueError("incomplete video or audio")
    return HEADER.pack(magic, header_size, b"06PV", width, height, frames, max(maximum, largest), rate, scale)


def stage(source, stock, output):
    movies = sorted(source.glob("*.vp6"))
    if not movies:
        raise ValueError(f"no VP6 films in {source}")
    output.mkdir(parents=True, exist_ok=True)
    for movie in movies:
        pal = movie.name.endswith("_pal.vp6")
        if not (pal or movie.name.endswith("_ntsc.vp6")) or not (stock / movie.name).is_file():
            raise ValueError(f"no corresponding original for {movie.name}")
        if (output / movie.name).exists():
            raise ValueError(f"output already exists for {movie.name}")

    for movie in movies:
        pending = None
        try:
            with movie.open("rb") as stream:
                header = pc_header(stream, movie.stat().st_size, movie.name.endswith("_pal.vp6"))
                stream.seek(HEADER.size)
                with tempfile.NamedTemporaryFile(dir=output, delete=False) as candidate:
                    pending = Path(candidate.name)
                    candidate.write(header)
                    shutil.copyfileobj(stream, candidate, 1024 * 1024)
            os.rename(pending, output / movie.name)
        except ValueError as exc:
            raise ValueError(f"{movie.name}: {exc}") from exc
        finally:
            if pending and pending.is_file():
                pending.unlink()
        _, _, _, width, height, frames, _, _, _ = HEADER.unpack(header)
        print(f"{movie.name} {width}x{height} {frames} frames")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("stock", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    stage(args.source, args.stock, args.output)
