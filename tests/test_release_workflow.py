from pathlib import Path
import unittest


class ReleaseWorkflowTests(unittest.TestCase):
    def test_only_release_tag_pushes_trigger_builds(self):
        workflow = Path(".github/workflows/build.yml").read_text()
        triggers = workflow.split("\non:\n", 1)[1].split("\n\n", 1)[0]
        self.assertEqual(triggers, "  push:\n    tags:\n      - 'v*'")
        self.assertNotIn("pull_request", workflow)
        self.assertNotIn("workflow_dispatch", workflow)
        self.assertNotIn("branches:", workflow)

    def test_release_workflow_runs_checks_and_per_board_builds(self):
        workflow = Path(".github/workflows/build.yml").read_text()

        self.assertIn("softprops/action-gh-release@v2", workflow)
        self.assertIn("actions/download-artifact@v4", workflow)
        self.assertIn("needs: [check, build]", workflow)
        self.assertIn("contents: write", workflow)
        self.assertIn("SHA256SUMS", workflow)
        self.assertIn("{path.name}", workflow)

    def test_release_workflow_publishes_only_after_every_per_board_image_exists(self):
        workflow = Path(".github/workflows/build.yml").read_text()
        publish = workflow.split("publish-release:", 1)[-1]

        self.assertIn("needs: [check, build]", publish)
        self.assertIn("refs/tags/v", publish)
        self.assertIn("expected_ota", publish)
        self.assertIn("len(merged)", publish)
        self.assertIn("release-assets/*.bin", publish)
        self.assertIn("firmware-merged.bin", workflow)
        self.assertIn('expected_ota = {f"baphomet-{env}.bin" for env in expected}', publish)
        self.assertIn('expected_merged = {f"baphomet-{env}-merged.bin" for env in expected}', publish)
        self.assertIn("builds firmware only when a release tag matching `v*` is pushed", Path("README.md").read_text())

    def test_release_assets_and_title_carry_the_baphomet_name(self):
        workflow = Path(".github/workflows/build.yml").read_text()

        self.assertIn('"out/baphomet-${{ matrix.env }}.bin"', workflow)
        self.assertIn('"out/baphomet-${{ matrix.env }}-merged.bin"', workflow)
        self.assertIn("name: baphomet-${{ matrix.env }}", workflow)
        self.assertIn("name: Baphomet Firmware ${{ github.ref_name }}", workflow)
        self.assertNotIn("Farscape", workflow)

    def test_release_tag_matches_both_firmware_versions(self):
        import subprocess
        import sys

        script = [sys.executable, "tools/release_version.py"]
        tag = subprocess.check_output(script, text=True).strip()
        self.assertRegex(tag, r"^v\d+\.\d+\.\d+-\d+\.\d+\.\d+$")
        subprocess.run(script + ["--check", tag], check=True, capture_output=True)
        bad_tag = tag.split("-")[0]
        self.assertNotEqual(subprocess.run(script + ["--check", bad_tag], capture_output=True).returncode, 0)
        self.assertIn('tools/release_version.py --check "$GITHUB_REF_NAME"',
                      Path(".github/workflows/build.yml").read_text())
