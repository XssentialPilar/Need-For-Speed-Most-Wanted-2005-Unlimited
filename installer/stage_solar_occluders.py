"""Extract opaque roof and bridge shadow casters from the installed Rockport track."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
import mmap
from pathlib import Path
import re
import struct
import zlib

import numpy as np

from compile_textures import chunks
from remaster_texture_bank import SOLID, metadata


# Physical roofs, bridge decks and tunnels. Exclude proxy objects, sound
# emitters, barriers, moving bridges, LOD scenery and light fixtures.
TUNNELS = re.compile(
    r"^(?:TRN_.*(?:TUNN|SEWERROOF|SEWERENTRANCE|SEWERA_01|EASTPARK_SEWER)|TRN_CT_PROPS_(?:HIGHWAY[14]|HIGHLANDS)|"
    r"TRN_TC_COLLEGEHIGHWAY(?:A|_T|_P)|TRN_TC_STADIUM(?:PKG_|A_CHOP|_POLICE_A)|"
    r"TRN_TC_88902_DEINST|TRN_CP_IT_TERRAIN_A_(?:14|22)|XB_STADIUM(?:HALL|OUT)_TC_|XS_.*TUNNEL|"
    r"XO_TUNNELENTRANCE|XB_TC_STADIUM_TUNNELUP)", re.I)
STRUCTURES = re.compile(
    r"^(?:XO_(?:OVERPASS_(?:[12]B|FRATHOUSES)|ARCHOVERPASS|PEDESTRIANOVERPASS|IRONBRIDGEA_1B|"
    r"CT_FOOTBRIDGE(?:_CAMPUS|FILL|SIDE)|TRUSSBRIDGEA|BLUESTRIPGASD_ROOF|DONUTSHOPROOF|"
    r"OVERPASS(?:_PILLAR|CURV|HYDROSUP)|BRIDGEARCH|BRIDGESUPPORT|STADIUMRABRIDGE|"
    r"IRONBRIDGEA_BEAM|TUNNEL_CEILING_DUCT|TUNNELBEAMA|TUNNELCOLUMN|PARKTRAILSBRIDGE|PARKINGBOOTH)|"
    r"XS_(?:PC_(?:SEASIDEBRIDGE|BEACONBRIDGE)|POLICEOVERHANG|IP_PARKING(?:ENTER|EXIT))|"
    r"XB_(?:CP_(?:TRAINBRIDGE|PARKGARAGE)|CT_PARKGARAGE|PARKGARAGE|TC_PARKING)|"
    r"TRN_(?:CONDOROWLOT_ROOF|CP_CANNERYBRIDGE|BRIDGESEAM))", re.I)
# The track also contains authored shadow meshes for these covered structures.
AUTHORED_SHADOWS = re.compile(
    r"^SHADOW_(?:TC_SEWER|TUNNEL(?:MD|ROOF|WALL)|HIGHLAND_TUNNEL|CP_CANNERYTUNNEL|"
    r"TC_STADIUM_TUNNE|GARAGEMD02|UGPARKING01_DEIN|"
    r"OVERPASS(?:_MD_01|HIGHLAND|BUSSTATI))", re.I)
TRANSPARENT = re.compile(r"GLASS|GRATE|GRILLE|FENCE|RFL_|PAN_|EMISS|LAMP|LIGHT|DECAL|OPACITY", re.I)
PLAT = 0x80134100
SCENERY = 0x80034100
HEADER = struct.Struct("<4sIIIII")
GROUP = struct.Struct("<6fII")


def check_pack(path):
    with path.open("rb") as stream:
        magic, version, _, _, groups, triangles = HEADER.unpack(stream.read(HEADER.size))
    return (magic == b"USUN" and version == 1 and 0 < groups <= 4096 and 0 < triangles <= 250000
            and path.stat().st_size == HEADER.size + groups * GROUP.size + triangles * 36)


def align(offset, boundary):
    return (offset + boundary - 1) & -boundary


def stream_sections(master):
    for tag, start, end in chunks(master, 0, len(master)):
        if tag == 0x34110 and (end - start) % 92 == 0:
            for at in range(start, end, 92):
                yield struct.unpack_from("<II", master, at + 20)


def instances(stream, sections):
    for offset, size in sections:
        if not size or offset + size > len(stream):
            continue
        for tag, start, end in chunks(stream, offset, offset + size):
            if tag != SCENERY:
                continue
            fields = {tag: (a, b) for tag, a, b in chunks(stream, start, end)}
            if not fields.keys() >= {0x34102, 0x34103}:
                continue
            first, last = fields[0x34102]
            if (last - first) % 72:
                continue
            models = []
            for at in range(first, last, 72):
                name = stream[at:at + 24].split(b"\0", 1)[0].decode("ascii", errors="replace")
                models.append((name, struct.unpack_from("<I", stream, at + 24)[0]))
            first, last = fields[0x34103]
            for at in range(align(first, 16), last - 63, 64):
                model, = struct.unpack_from("<h", stream, at + 62)
                if not 0 <= model < len(models):
                    continue
                name, key = models[model]
                if not key or not (TUNNELS.search(name) or STRUCTURES.search(name) or AUTHORED_SHADOWS.search(name)):
                    continue
                flags, = struct.unpack_from("<I", stream, at + 24)
                if flags & 0x10:
                    continue
                values = np.asarray(struct.unpack_from("<6f", stream, at), dtype=np.float32)
                origin = np.asarray(struct.unpack_from("<3f", stream, at + 32), dtype=np.float32)
                rotation = np.asarray(struct.unpack_from("<9h", stream, at + 44), dtype=np.float32).reshape(3, 3) / 8192
                if np.isfinite(values).all() and np.isfinite(origin).all():
                    yield name, key, origin, rotation, values.reshape(2, 3)


def models(stream, wanted):
    cursor = 0
    while (offset := stream.find(SOLID, cursor)) >= 0:
        cursor = offset + 4
        if offset + 8 >= len(stream):
            break
        length, = struct.unpack_from("<I", stream, offset + 4)
        first, last = offset + 8, offset + 8 + length
        if not 40 <= length <= len(stream) - first:
            continue
        try:
            fields = {tag: (a, b) for tag, a, b in chunks(stream, first, last)}
        except (ValueError, RecursionError, struct.error):
            continue
        if not fields.keys() >= {0x134011, 0x134012, PLAT}:
            continue
        head, end = fields[0x134011]
        head = align(head, 16)
        if head + 28 > end or stream[head + 12] != 0x16:
            continue
        key, = struct.unpack_from("<I", stream, head + 16)
        cursor = last
        if key in wanted:
            yield key, fields


def mesh(stream, fields, names):
    a, b = fields[0x134012]
    if (b - a) % 8:
        return ()
    texture_ids = [key for key, _ in struct.iter_unpack("<II", stream[a:b])]
    a, b = fields[PLAT]
    fields = defaultdict(list)
    for kind, start, end in chunks(stream, a, b):
        fields[kind].append((start, end))
    if not fields[0x134B01] or len(fields[0x134B02]) != 1 or len(fields[0x134B03]) != 1:
        return ()
    start, end = fields[0x134B02][0]
    start = align(start, 16)
    if (end - start) % 0x68:
        return ()
    materials, counts = [], []
    for at in range(start, end, 0x68):
        material = stream[at + 0x18]
        effect, = struct.unpack_from("<I", stream, at + 0x30)
        verts, faces = struct.unpack_from("<II", stream, at + 0x3C)
        if not counts or effect != materials[-1][0]:
            counts.append(0)
        counts[-1] += verts
        materials.append((effect, material, faces, len(counts) - 1))
    if len(counts) != len(fields[0x134B01]):
        return ()
    streams = []
    for n, (start, end) in zip(counts, fields[0x134B01]):
        start = align(start, 128)
        size = end - start
        if not n or size % n or size // n < 12:
            return ()
        streams.append(np.ndarray((n, 3), dtype="<f4", buffer=stream, offset=start,
                                  strides=(size // n, 4)).copy())
    first, end = fields[0x134B03][0]
    first = align(first, 16)
    result = []
    for effect, index, faces, vertices in materials:
        size = faces * 6
        if first + size > end or index >= len(texture_ids):
            return ()
        positions = streams[vertices]
        ids = np.frombuffer(stream, dtype="<u2", count=faces * 3, offset=first).copy()
        first += size
        if effect not in (0, 1, 3, 7, 8, 17) or TRANSPARENT.search(names.get(texture_ids[index], "")):
            continue
        if not ids.size or ids.max() >= len(positions) or not np.isfinite(positions).all():
            continue
        result.append(positions[ids].reshape(-1, 3, 3))
    return np.concatenate(result) if result else ()


def covered_geometry(track, master, names):
    placements = {}
    with track.open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as stream:
        for name, key, origin, rotation, bounds in instances(stream, stream_sections(master)):
            stamp = (key, tuple(np.rint(bounds.ravel() * 16).astype(int)))
            placements.setdefault(stamp, (name, key, origin, rotation, bounds))
        wanted = {row[1] for row in placements.values()}
        geometry = {}
        for key, info in models(stream, wanted):
            if key not in geometry:
                triangles = mesh(stream, info, names)
                if len(triangles):
                    geometry[key] = triangles

        groups = []
        counter = Counter()
        skipped = Counter()
        all_triangles = set()
        for name, key, origin, rotation, bounds in placements.values():
            if key not in geometry:
                skipped[name] += 1
                continue
            world = geometry[key] @ rotation + origin
            if np.any(np.min(world, axis=(0, 1)) < bounds[0] - 3) or np.any(np.max(world, axis=(0, 1)) > bounds[1] + 3):
                skipped[name] += 1
                continue
            normals = np.cross(world[:, 1] - world[:, 0], world[:, 2] - world[:, 0])
            area = np.linalg.norm(normals, axis=1)
            keep = area > 0.00002  # Keep the narrow strips joining roofs and walls.
            if TUNNELS.search(name):
                # The inside of a roof often faces down. Outdoor deck sections
                # face up, including the plaza over the stadium approach.
                upper_deck = (world[:, :, 2].min(axis=1) >= bounds[0, 2] + 2.0)
                stadium_deck = name.upper().startswith(("TRN_TC_STADIUMA_CHOP", "TRN_TC_STADIUMPKG"))
                keep &= (normals[:, 2] < area * 0.30) | upper_deck | stadium_deck
            world = world[keep]
            if not len(world):
                skipped[name] += 1
                continue
            triangles = []
            # Deduplicate only coincident faces. Preserve the original float positions
            # at shared boundaries, including seams narrower than one shadow texel.
            for tri in world:
                identity = tuple(sorted(vertex.tobytes() for vertex in tri))
                if identity not in all_triangles:
                    all_triangles.add(identity)
                    triangles.append(tri)
            if triangles:
                packed = np.asarray(triangles, dtype="<f4")
                counter[name] += len(packed)
                # Keep compact parts of large bridges and tunnel strips independently cullable.
                if len(packed) > 48:
                    centers = packed.mean(axis=1)
                    span = np.ptp(centers, axis=0) / (56, 56, 32)
                    axis = int(span.argmax())
                    sections = max(1, min(3, int(np.ceil(span[axis])), len(packed) // 48))
                    order = np.argsort(centers[:, axis], kind="stable")
                    groups.extend(np.array_split(packed[order], sections))
                else:
                    groups.append(packed)
        groups.sort(key=lambda group: tuple(np.floor(group.mean(axis=(0, 1)) / (64, 64, 32))))
        return groups, counter, skipped, zlib.crc32(stream[:65536]), len(stream)


def stage(game, output):
    output.mkdir(parents=True, exist_ok=True)
    tracks = game / "TRACKS"
    master = (tracks / "L2RA.BUN").read_bytes()
    names = metadata()
    report = {}
    for tag, filename in enumerate(("STREAML2RA.BUN", "STREAML2X6.BUN")):
        track = tracks / filename
        if not track.is_file():
            continue
        groups, materials, skipped, signature, size = covered_geometry(track, master, names)
        if not 0 < len(groups) <= 4096:
            raise ValueError(f"No roof geometry resolved for {filename}")
        count = sum(len(g) for g in groups)
        path = output / ("SolarOccluders360.bin" if tag else "SolarOccluders.bin")
        with path.open("wb") as stream:
            stream.write(HEADER.pack(b"USUN", 1, size, signature, len(groups), count))
            first = 0
            for group in groups:
                bounds = [*group.min(axis=(0, 1)), *group.max(axis=(0, 1))]
                stream.write(GROUP.pack(*bounds, first, len(group)))
                first += len(group)
            for group in groups:
                stream.write(group.tobytes())
        report[filename] = {"groups": len(groups), "triangles": count, "objects": dict(materials),
                            "unresolved": dict(skipped), "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
        print(filename, len(groups), "instances,", count, "shadow triangles", len(skipped), "unresolved model names")
    (output / "coverage.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    stage(**vars(parser.parse_args()))
