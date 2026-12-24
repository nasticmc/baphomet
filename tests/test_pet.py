"""Exercise the actual radio state machine and display renderer without an ESP32."""
import subprocess
import tempfile
import unittest
from pathlib import Path


class PetTests(unittest.TestCase):
    def test_pet_state_and_screens(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "pet"
            for source in ("pet_state", "pet_screen", "pet_tdeck", "pet_dx"):
                for colour in (False, True):
                    with self.subTest(source=source, colour=colour):
                        flags = ["-DPET_COLOR"] if colour else []
                        subprocess.run(["g++", "-std=c++17", *flags, "-Itests/pet_mocks",
                                        "-Itest/mocks", "-Isrc", "-Isrc/helpers/ui",
                                        f"tests/{source}.cpp", "-o", binary], cwd=root, check=True)
                        subprocess.run([binary], cwd=tmp, check=True)

    def test_animal_editions(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "animals"
            for edition in range(5):
                with self.subTest(edition=edition):
                    subprocess.run(["g++", "-std=c++17", f"-DBAPHOMET_PET_SET={edition}",
                                    "-Isrc/helpers/ui", "tests/animal_sets.cpp", "-o", binary],
                                   cwd=root, check=True)
                    subprocess.run([binary], cwd=tmp, check=True)
