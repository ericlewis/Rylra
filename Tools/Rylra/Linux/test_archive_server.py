"""Check a disposable Linux stage without starting Unreal or using the network."""

from contextlib import redirect_stdout
import hashlib
import io
from pathlib import Path
import tarfile
import tempfile
import unittest

import archive_server


class ServerArchiveTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name).resolve() / "Saved/Builds"
        self.stage = self.out / "LinuxServer"
        self.server = self.stage / "Rylra/Binaries/Linux/RylraServer-Linux-Shipping"
        self.server.parent.mkdir(parents=True)
        # The packer checks the ELF header but never executes the input.
        self.server.write_bytes(b"\x7fELF\x02\x01\x01" + bytes(9) + b"\x03\x00\x3e\x00")
        self.server.chmod(0o755)
        self.loose = self.stage / "Manifest_NonUFSFiles_Linux.txt"
        self.loose.write_text(self.server.relative_to(self.stage).as_posix() + "\t0\n")
        self.paks = self.stage / "Rylra/Content/Paks"
        self.paks.mkdir(parents=True)
        for name in ("level.pak", "level.utoc", "level.ucas", "global.utoc", "global.ucas"):
            (self.paks / name).write_text(name)
        (self.stage / "Manifest_UFSFiles_Linux.txt").write_text("Rylra/Content/Paks/level.pak\t0\n")

    def test_round_trip_permissions_and_no_overwrite(self):
        with redirect_stdout(io.StringIO()):
            archive_server.archive(self.stage, self.out)
        path, = self.out.glob("*.tar.gz")
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                         path.with_name(path.name + ".sha256").read_text().split()[0])
        with tarfile.open(path) as tar:
            files = tar.getmembers()
            self.assertTrue(all(f.isfile() and not f.name.startswith("/") and ".." not in Path(f.name).parts
                                for f in files))
            exe, = [f for f in files if f.name.endswith("/" + self.server.name)]
            self.assertTrue(exe.mode & 0o100)
            self.assertEqual(tar.extractfile(exe).read(), self.server.read_bytes())
            self.assertTrue(any(f.name.endswith("/Tools/Rylra/host_camp.py") for f in files))
        with self.assertRaises(FileExistsError):
            archive_server.archive(self.stage, self.out)

    def test_refuse_extra_data_and_listed_camp_keys(self):
        stray = self.stage / "meadow.access"
        stray.write_text("test-only")
        with self.assertRaises(ValueError):
            archive_server.archive(self.stage, self.out)
        with self.loose.open("a") as handle:
            handle.write("meadow.access\t0\n")
        with self.assertRaises(ValueError):
            archive_server.archive(self.stage, self.out)
        self.assertFalse(list(self.out.glob("*.tar.gz")))

    def test_incomplete_container_and_external_link(self):
        sidecar = self.paks / "level.utoc"
        sidecar.unlink()
        with self.assertRaises(ValueError):
            archive_server.archive(self.stage, self.out)
        external = self.out / "separate-file"
        external.touch()
        sidecar.symlink_to(external)
        with self.assertRaises(ValueError):
            archive_server.archive(self.stage, self.out)


if __name__ == "__main__":
    unittest.main()
