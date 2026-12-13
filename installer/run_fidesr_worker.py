"""Run the upstream FiDeSR CLI with deterministic, unique inputs on Windows."""

import glob
import hashlib
import json
import os
from pathlib import Path
import runpy
import sys

from PIL import Image
import torch

from texture_job_state import LiveStatus


def main():
    budget = int(sys.argv[1])
    script = Path(sys.argv[2]).resolve()
    args = sys.argv[3:]
    source = Path(args[args.index("--input_image") + 1]).resolve()
    torch.set_num_threads(2)
    torch.cuda.set_per_process_memory_fraction(budget / torch.cuda.get_device_properties(0).total_memory)
    original_glob = glob.glob
    original_open = Image.open
    seen = set()
    telemetry_path = os.environ.get("MW_TEXTURE_TELEMETRY")
    telemetry = json.loads(Path(telemetry_path).read_text("utf-8")) if telemetry_path else None
    live = LiveStatus(Path(telemetry["status"]), telemetry["state"]) if telemetry else None
    labels = telemetry["inputs"] if telemetry else {}

    def unique_glob(pattern, *positional, **options):
        matches = original_glob(pattern, *positional, **options)
        if not source.is_dir() or Path(pattern).parent.resolve() != source:
            return matches
        unique = []
        for filename in matches:
            key = os.path.normcase(os.path.realpath(filename))
            if key not in seen:
                unique.append(filename)
                seen.add(key)
        return unique

    def seeded_open(file, *positional, **options):
        if isinstance(file, (str, os.PathLike)):
            path = Path(file).resolve()
            if path == source or path.parent == source:
                if live and path.name in labels:
                    live.update("fidesr", current=labels[path.name])
                with path.open("rb") as stream:
                    digest = hashlib.file_digest(stream, "sha256").digest()
                torch.manual_seed(int.from_bytes(digest[:8], "little"))
        return original_open(file, *positional, **options)

    glob.glob, Image.open = unique_glob, seeded_open
    sys.argv = [str(script), *args]
    sys.path.insert(0, str(script.parent))
    try:
        runpy.run_path(str(script), run_name="__main__")
    finally:
        glob.glob, Image.open = original_glob, original_open
    print(f"FiDeSR VRAM peak: {torch.cuda.max_memory_reserved() / 2**30:.2f} GiB", flush=True)


if __name__ == "__main__":
    main()
