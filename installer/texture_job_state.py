"""Shared job events for the texture workers and the local monitor."""

import json
import os
from pathlib import Path
import time


def write_json(path, data):
    path = Path(path)
    temporary = path.with_name(f".{path.name}.{os.getpid()}.tmp")
    temporary.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    for attempt in range(20):
        try:
            temporary.replace(path)
            return
        except PermissionError:
            if attempt == 19:
                raise
            time.sleep(0.025)


def texture_info(key, asset, source, name):
    return {"id": f"{key:08x}", "name": name, "source": source, "size": [asset.width, asset.height]}


class LiveStatus:
    def __init__(self, path, state=None):
        self.path = path
        self.state = state or {"pid": os.getpid(), "phase": "inventory", "current": None}

    def update(self, phase, **fields):
        self.state.update(phase=phase, time=time.time(), **fields)
        write_json(self.path, self.state)
