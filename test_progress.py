"""Exercise local save recovery using only synthetic data on Linux."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from progress import Saves


class SaveTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.store = Saves(self.root)
        self.profile = self.store.paths["profile"] / "SEGA Rally.dat"
        self.rank = self.store.paths["shared"] / "Rank Table/SR_RANKTABLES.DAT"
        self.ghost = self.store.paths["shared"] / "Ghosts/test.bin"
        for file in (self.profile, self.rank, self.ghost):
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(file.name.encode())
        self.store.backup(force=True)

    def test_recover_missing_and_empty_only(self):
        self.profile.write_bytes(b"new profile")
        self.rank.write_bytes(b"")
        self.ghost.unlink()
        self.store.restore()
        self.assertEqual(self.profile.read_bytes(), b"new profile")
        self.assertEqual(self.rank.read_bytes(), self.rank.name.encode())
        self.assertEqual(self.ghost.read_bytes(), self.ghost.name.encode())

    def test_rollover_and_corrupt_snapshot(self):
        for i in range(7):
            self.profile.write_bytes(b"x" * (i + 1))
            self.store.backup(force=True)
        versions = sorted((self.store.history / "profile" / self.profile.name).glob("*.snap"))
        self.assertEqual(len(versions), 5)
        versions[-1].write_bytes(b"broken")
        self.profile.unlink()
        self.store.restore()
        self.assertEqual(self.profile.read_bytes(), b"x" * 6)

    def test_exit_and_reopen(self):
        script = self.root / "progress.py"
        shutil.copyfile(Path(__file__).with_name("progress.py"), script)
        (self.root / "logs").mkdir()
        cmd = [sys.executable, str(script), sys.executable, "-c"]
        subprocess.run(cmd + ["open('SEGA Rally.dat', 'wb').write(b'done')"],
                       cwd=self.profile.parent, check=True)
        self.profile.unlink()
        subprocess.run(cmd + ["assert open('SEGA Rally.dat', 'rb').read() == b'done'"],
                       cwd=self.profile.parent, check=True)


if __name__ == "__main__":
    unittest.main()
