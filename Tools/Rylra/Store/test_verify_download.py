"""Offline regression checks for the player ZIP. No game or credentials required."""

from contextlib import redirect_stdout
import io
from pathlib import Path
import stat
import tempfile
import unittest
import zipfile

from verify_download import manifest, verify_zip


class BrowserDownloadTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.archive = Path(workspace.name) / "playtest.zip"
        self.folder = Path(workspace.name) / "download"
        self.game = self.folder / "Rylra.app/Contents/MacOS/game"
        self.game.parent.mkdir(parents=True)
        self.game.write_bytes(b"game")
        self.game.chmod(0o755)
        (self.folder / "Start Here.txt").write_bytes(b"start")
        self.expected = manifest(self.folder)

    def package(self):
        with zipfile.ZipFile(self.archive, "w") as archive:
            for item in self.folder.rglob("*"):
                archive.write(item, item.relative_to(self.folder))

    def test_archive_matches(self):
        self.package()
        with redirect_stdout(io.StringIO()):
            verify_zip(self.archive, self.expected)

    def test_missing_execute_bit(self):
        self.game.chmod(0o644)
        self.package()
        with self.assertRaisesRegex(RuntimeError, "executable flag"):
            verify_zip(self.archive, self.expected)

    def test_equal_length_replacement(self):
        self.game.write_bytes(b"edit")
        self.package()
        with self.assertRaisesRegex(RuntimeError, "file hash"):
            verify_zip(self.archive, self.expected)

    def test_unexpected_player_save(self):
        (self.folder / "private.sav").touch()
        self.package()
        with self.assertRaisesRegex(RuntimeError, "ZIP contents"):
            verify_zip(self.archive, self.expected)

    def test_symlink_masked_as_regular_file(self):
        with zipfile.ZipFile(self.archive, "w") as archive:
            archive.write(self.game, self.game.relative_to(self.folder))
            link = zipfile.ZipInfo("Start Here.txt")
            link.external_attr = (stat.S_IFLNK | 0o644) << 16
            archive.writestr(link, b"start")
        with self.assertRaisesRegex(RuntimeError, "file type"):
            verify_zip(self.archive, self.expected)


if __name__ == "__main__":
    unittest.main()
