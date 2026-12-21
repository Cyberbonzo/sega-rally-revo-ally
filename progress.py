"""Keep local versions of completed SEGA Rally saves outside the Proton prefix."""
import fcntl
import hashlib
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time


def atomic_write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as out:
        temp = Path(out.name)
        try:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
            out.close()
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)


class Saves:
    def __init__(self, root):
        users = root / "compatdata/pfx/drive_c/users"
        self.paths = {
            "profile": users / "steamuser/Documents/SEGA Rally/Saved Games",
            "shared": users / "Public/Documents/SEGA Rally/Shared Data",
        }
        self.history = root / "backups/progress"
        self.seen = {}

    def restore(self):
        for group, folder in self.paths.items():
            archive = self.history / group
            for source in sorted(archive.rglob("*.snap"), reverse=True):
                dest = folder / source.parent.relative_to(archive)
                if dest.exists() and dest.stat().st_size:
                    continue
                data = source.read_bytes()
                if data and hashlib.sha256(data).hexdigest() == source.stem.split("-")[-1]:
                    atomic_write(dest, data)
                    print("Recovered", dest.name, flush=True)

    def backup(self, force=False):
        for group, folder in self.paths.items():
            for path in folder.rglob("*"):
                if path.is_symlink() or not path.is_file() or path.suffix.lower() == ".tmp":
                    continue
                stat = path.stat()
                stamp = stat.st_mtime_ns, stat.st_size
                if not stat.st_size or self.seen.get(path) == stamp:
                    continue
                if not force and time.time() - stat.st_mtime < 1:
                    continue
                data = path.read_bytes()
                if len(data) != stat.st_size or path.stat().st_mtime_ns != stamp[0]:
                    continue
                out = self.history / group / path.relative_to(folder)
                versions = sorted(out.glob("*.snap"), reverse=True)
                digest = hashlib.sha256(data).hexdigest()
                if not versions or not versions[0].stem.endswith(digest) or versions[0].read_bytes() != data:
                    atomic_write(out / f"{time.time_ns()}-{digest}.snap", data)
                    print("Saved", path.name, flush=True)
                    for old in versions[4:]:
                        old.unlink()
                self.seen[path] = stamp


def run():
    root = Path(__file__).resolve().parent
    with (root / "logs/progress.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        saves = Saves(root)
        saves.restore()
        saves.backup(force=True)
        try:
            import track_watch
            track_watch.start(root)
        except (ImportError, OSError, AttributeError) as error:
            print("Using camera for route detection:", error, flush=True)
        game = subprocess.Popen(sys.argv[1:])
        signal.signal(signal.SIGTERM, lambda *_: game.terminate())
        while game.poll() is None:
            try:
                game.wait(timeout=2)
            except subprocess.TimeoutExpired:
                try:
                    saves.backup()
                except OSError as error:
                    print("Backup deferred:", error, flush=True)
        saves.backup(force=True)
        return game.returncode


if __name__ == "__main__":
    sys.exit(run())
