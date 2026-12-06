"""Mux Xbox 360 NTSC VP6 video with the matching retail PC language tracks."""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from stage_console_movies import CHUNK, HEADER, VIDEO, pc_header

STOCK_MOVIE = re.compile(r"(?P<scene>[a-z0-9_]+)_(?P<language>[a-z]+)_(?P<region>pal|ntsc)\.vp6")
AUDIO_COUNT = struct.Struct(">I")


def read_packets(stream, length):
    stream.seek(HEADER.size)
    while stream.tell() < length:
        position = stream.tell()
        raw = stream.read(CHUNK.size)
        if len(raw) != CHUNK.size:
            raise ValueError(f"incomplete chunk at {position}")
        tag, size = CHUNK.unpack(raw)
        if size < CHUNK.size or size > length - position:
            raise ValueError(f"invalid chunk at {position}")
        yield tag, position, size
        stream.seek(position + size)


def copy_packet(source, destination, position, size):
    source.seek(position)
    packet = source.read(size)
    if len(packet) != size:
        raise ValueError("source changed during mux")
    destination.write(packet)


def audio_index(stream, length):
    audio = []
    header = None
    end = None
    samples = 0
    for tag, position, size in read_packets(stream, length):
        if tag == b"SCHl" and header is None:
            header = position, size
        elif tag == b"SCDl" and size > CHUNK.size + AUDIO_COUNT.size:
            stream.seek(position + CHUNK.size)
            count = AUDIO_COUNT.unpack(stream.read(AUDIO_COUNT.size))[0]
            if not 0 < count <= 192000:
                raise ValueError(f"invalid audio sample count at {position}")
            audio.append((samples, position, size))
            samples += count
        elif tag == b"SCEl" and end is None:
            end = position, size
    if not (header and end and audio):
        raise ValueError("incomplete EA audio")
    return header, audio, end, samples


def read_sample_rate(path):
    args = ["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
            "stream=codec_name,sample_rate", "-of", "default=noprint_wrappers=1", str(path)]
    fields = dict(line.split("=", 1) for line in subprocess.check_output(args, text=True).splitlines())
    if fields.get("codec_name") != "adpcm_ea_r3":
        raise ValueError("expected the stock EA ADPCM audio format")
    rate = int(fields["sample_rate"])
    if rate not in (44100, 48000):
        raise ValueError("unexpected audio sample rate")
    return rate


def mux(source, track, output):
    sample_rate = read_sample_rate(track)
    temporary = None
    try:
        with source.open("rb") as video, track.open("rb") as audio:
            video_size = source.stat().st_size
            header = pc_header(video, video_size, pal=False)
            _, _, _, width, height, frames, _, rate, scale = HEADER.unpack(header)
            intro, packets, end, samples = audio_index(audio, track.stat().st_size)
            with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as destination:
                temporary = Path(destination.name)
                destination.write(header)
                copy_packet(audio, destination, *intro)
                picture = 0
                next_audio = 0
                for tag, position, size in read_packets(video, video_size):
                    if tag not in VIDEO:
                        continue
                    copy_packet(video, destination, position, size)
                    if picture == 0:
                        destination.write(CHUNK.pack(b"SCCl", CHUNK.size + AUDIO_COUNT.size))
                        destination.write(AUDIO_COUNT.pack(len(packets)))
                    picture += 1
                    # Keep approximately one picture of audio ready while the
                    # decoder reads the next picture, using each stream's clock.
                    while next_audio < len(packets):
                        timestamp, audio_position, audio_size = packets[next_audio]
                        if timestamp * rate >= (picture + 1) * scale * sample_rate:
                            break
                        copy_packet(audio, destination, audio_position, audio_size)
                        next_audio += 1
                for _, position, size in packets[next_audio:]:
                    copy_packet(audio, destination, position, size)
                copy_packet(audio, destination, *end)
        temporary.rename(output)
    finally:
        if temporary and temporary.is_file():
            temporary.unlink()
    print(f"{output.name} {width}x{height}, {rate / scale:.5f} fps, "
          f"{frames * scale / rate:.4f} s video, {samples / sample_rate:.4f} s audio", flush=True)


def copy_ntsc_intro(source, output):
    # The EA HD ident has sound effects timed to its own edit and no localized dialogue.
    read_sample_rate(source)
    with source.open("rb") as video:
        header = pc_header(video, source.stat().st_size, pal=False)
        video.seek(HEADER.size)
        with output.open("xb") as destination:
            destination.write(header)
            destination.write(video.read())
    print(f"{output.name}: EA HD ident with original NTSC audio", flush=True)


def stage(source, stock, output, match, ealogo_intro=None):
    inputs = []
    for track in sorted(stock.glob("*.vp6")):
        name = STOCK_MOVIE.fullmatch(track.name)
        if not name or (match and name.group("scene") not in match):
            continue
        alternate_intro = ealogo_intro if name.group("scene") == "ealogo" else None
        video = alternate_intro or source / (name.group("scene") + "_english_ntsc.vp6")
        if not video.is_file():
            raise ValueError(f"no Xbox 360 NTSC video for {track.name}")
        target = output / track.name
        if target.exists():
            raise ValueError(f"output already exists for {track.name}")
        inputs.append((video, track, target, bool(alternate_intro)))
    if not inputs:
        raise ValueError("no matching retail movies")
    output.mkdir(parents=True, exist_ok=True)
    for video, track, target, alternate_intro in inputs:
        if alternate_intro:
            copy_ntsc_intro(video, target)
        else:
            mux(video, track, target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ntsc", type=Path)
    parser.add_argument("stock", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scene", action="append", default=[])
    parser.add_argument("--ealogo-intro", type=Path)
    args = parser.parse_args()
    stage(args.ntsc, args.stock, args.output, args.scene, args.ealogo_intro)
