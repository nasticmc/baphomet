"""Read the generated two-bit animal tiles for the simulator and binary checks."""
from pathlib import Path
import re

PET_EDITIONS = ("max", "water", "air", "land", "dx")
ANIMALS = [*range(15), *range(256,274), *range(512,555)]
header = Path(__file__).resolve().parents[1] / "src/helpers/ui/AnimalTiles.h"
rows = re.findall(r"^  \{([0-9,]+)\}, //", header.read_text(), re.M)
if len(rows) != len(ANIMALS):
    raise ValueError("Regenerate AnimalTiles.h with tools/build-animals.py")
TILES = {key: bytes(map(int, row.split(","))) for key, row in zip(ANIMALS,rows)}


def verify_catalogue(image, edition):
    """Detect a stale PlatformIO build, even when the board and flash sizes match."""
    expected = PET_EDITIONS.index(edition)
    for key, tile in TILES.items():
        included = expected == 0 or (key >> 8) + 1 == expected
        if (tile in image) != included:
            raise ValueError(f"Animal {key} does not match the requested {edition} build")
