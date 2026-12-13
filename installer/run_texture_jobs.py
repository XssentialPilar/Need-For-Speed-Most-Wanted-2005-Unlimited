"""Keep the approved texture queues running independently of the monitor."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import time

from texture_job_state import write_json


PROJECT = Path(__file__).resolve().parents[1]
WORK = PROJECT / "dist" / "texture-remaster-local"
GAME = Path(os.environ.get("ProgramFiles(x86)", os.environ.get("ProgramFiles", "."))) / "Need for Speed Most Wanted 2005"
WORKER = Path(__file__).with_name("remaster_texture_bank.py")


def revision(path):
    try:
        return path.stat().st_mtime_ns
    except FileNotFoundError:
        return 0


class Queue:
    def __init__(self, directory, flag, trigger=None):
        self.directory = directory
        self.flag = flag
        self.trigger = trigger
        self.revision = None
        self.process = None
        self.state = "pending"
        self.exit_code = None
        self.retries = 0
        self.rerun_at = 0

    def advance(self, game, work):
        requested = revision(self.trigger) if self.trigger else 0
        if self.process is not None:
            code = self.process.poll()
            if code is None:
                return
            self.process = None
            self.exit_code = code
            if code == 0:
                self.state = "complete"
            elif self.retries < 2:
                self.retries += 1
                self.rerun_at = time.time() + 10 * self.retries
                self.state = "retry"
            else:
                self.state = "error"
        if requested != self.revision:
            self.revision = requested
            self.retries = 0
            self.state = "pending"
            self.rerun_at = 0
        if self.state not in {"pending", "retry"} or time.time() < self.rerun_at:
            return
        self.directory.mkdir(parents=True, exist_ok=True)
        log = self.directory / "worker.log"
        flags = subprocess.CREATE_NO_WINDOW
        if self.flag == "--shadow-production":
            flags |= subprocess.BELOW_NORMAL_PRIORITY_CLASS
        with log.open("ab", buffering=0) as out:
            out.write(f"\n--- {time.strftime('%Y-%m-%d %H:%M:%S')} {self.flag} ---\n".encode("utf-8"))
            self.process = subprocess.Popen(
                [sys.executable, "-u", str(WORKER), str(game), "--work", str(work), self.flag],
                cwd=PROJECT, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                env=dict(os.environ, PYTHONIOENCODING="utf-8"),
            )
        self.state = "running"
        self.exit_code = None

    def snapshot(self):
        return {"state": self.state, "pid": self.process.pid if self.process else None,
                "retries": self.retries, "exit_code": self.exit_code, "retry_at": self.rerun_at}


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--game", type=Path, default=GAME)
    cli.add_argument("--work", type=Path, default=WORK)
    args = cli.parse_args()
    game, work = args.game.resolve(), args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(PROJECT / "dist" / "cinematics-ai-lab" / "remaster"))
    from resources import exclusive

    with exclusive(work / "supervisor.lock"):
        queues = {
            "color": Queue(work / "production", "--production", work / "production" / "reviewed-surfaces.json"),
            "shadow": Queue(work / "shadow-pilot", "--shadow-production"),
        }
        while True:
            for queue in queues.values():
                queue.advance(game, work)
            write_json(work / "supervisor.json",
                       {"pid": os.getpid(), "time": time.time(),
                        "jobs": {name: queue.snapshot() for name, queue in queues.items()}})
            time.sleep(2)


if __name__ == "__main__":
    main()
