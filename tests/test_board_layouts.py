import configparser
import os
import re
import runpy
import struct
import unittest
from pathlib import Path
from unittest.mock import patch


check = runpy.run_path("tools/check-ota.py")["check"]


class BoardPetTests(unittest.TestCase):
    def test_station_g3_only_builds_the_16mb_layout(self):
        config = configparser.ConfigParser(interpolation=None)
        config.read("variants/station_g3_esp32/platformio.ini")
        targets = [s for s in config if s.startswith("env:")]
        self.assertEqual(targets, ["env:Station_G3_ESP32_16MB_companion_radio_web"])
        self.assertEqual(config[targets[0]]["board_build.partitions"], "default_16MB.csv")

    def test_all_web_targets_enable_pets(self):
        config = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
        config.read(["platformio.ini", *sorted(Path("variants").glob("*/platformio.ini"))])
        targets = [name for name in config if name.startswith("env:") and name.endswith("_companion_radio_web")]
        self.assertTrue(targets)

        def has_pet_flag(target):
            options = config[target]
            flags = options.get("build_flags")
            if flags is None:
                return any(has_pet_flag(parent) for parent in options.get("extends", "").split())
            if re.search(r"(?m)^\s*-D\s*SERENITY_PET(?:=1)?\s*$", flags):
                return True
            return any(has_pet_flag(parent) for parent in re.findall(r"\$\{([^}]+)\.build_flags\}", flags))

        for target in targets:
            with self.subTest(target=target):
                self.assertTrue(has_pet_flag(target))


@patch.dict(os.environ, GITHUB_STEP_SUMMARY="")
@patch("builtins.print")
class BoardLayoutTests(unittest.TestCase):
    def verify(self, name, slot, fs, shift=0, flash_code=4):
        def entry(kind, subtype, offset, size):
            return struct.pack("<HBBII20x", 0x50AA, kind, subtype, offset, size)

        table = (entry(0, 16, 0x10000, slot)
                 + entry(0, 17, 0x10000 + slot, slot)
                 + entry(1, 0x82, 0x10000 + 2 * slot + shift, fs))
        image = bytes([0xe9, 1, 2, flash_code << 4]) + name.encode() + b"\0"
        with patch.object(Path, "read_bytes", side_effect=[image, table]):
            check(name)

    def test_layouts_are_bound_to_ota_identifiers(self, _print):
        for board, slot, fs in (("Station_G3_ESP32", 0x140000, 0x160000),
                                ("LilyGo_TBeam_1W", 0x330000, 0x180000)):
            legacy = board + "_companion_radio_web"
            full = board + "_16MB_companion_radio_web"
            with self.subTest(board=board):
                self.verify(legacy, slot, fs)
                self.verify(full, 0x640000, 0x360000)
                with self.assertRaisesRegex(SystemExit, "incompatible"):
                    self.verify(legacy, 0x640000, 0x360000)
                with self.assertRaisesRegex(SystemExit, "incompatible"):
                    self.verify(full, slot, fs)
                with self.assertRaisesRegex(SystemExit, "incompatible"):
                    self.verify(legacy, slot, fs, shift=4096)

    def test_flash_bounds_and_overlap(self, _print):
        with self.assertRaisesRegex(SystemExit, "out-of-flash"):
            self.verify("small", 0x330000, 0x180000, flash_code=2)
        with self.assertRaisesRegex(SystemExit, "overlapping"):
            self.verify("overlap", 0x140000, 0x160000, shift=-4096)
