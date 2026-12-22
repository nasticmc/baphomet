"""OTA publishing tests use a local bare remote and never touch GitHub."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class PublishTests(unittest.TestCase):
    def test_ota_branch_tracks_only_current_application_images(self):
        script = Path("tools/publish-ota.sh").resolve()
        with tempfile.TemporaryDirectory() as root:
            base = Path(root)
            assets = base / "assets"
            assets.mkdir()
            remote = base / "test.git"

            def git(*args):
                return subprocess.check_output(["git", *args], cwd=base, text=True).strip()

            def publish(tag):
                subprocess.run(["bash", str(script), str(assets), tag], cwd=base, check=True, capture_output=True)

            git("init", "-q", "--bare", str(remote))
            git("init", "-q")
            git("remote", "add", "origin", str(remote))
            name = "baphomet-heltec_v4_companion_radio_web.bin"
            old = assets / "baphomet-old_companion_radio_web.bin"
            old.write_bytes(b"old")
            (assets / name).write_bytes(b"first")
            (assets / name.replace(".bin", "-merged.bin")).write_bytes(b"merged")
            publish("v0.7.3-1.19.0")
            head = git("rev-parse", "origin/ota")
            publish("v0.7.3-1.19.0")
            self.assertEqual(head, git("rev-parse", "origin/ota"))
            old.unlink()
            (assets / name).write_bytes(b"second")
            publish("v0.7.4-1.19.0")
            self.assertEqual(git("ls-tree", "--name-only", "origin/ota").splitlines(), [".baphomet-ota", name])
            self.assertEqual(git("show", "origin/ota:" + name), "second")
            self.assertEqual(git("show", "origin/ota:.baphomet-ota"), "v0.7.4-1.19.0")
