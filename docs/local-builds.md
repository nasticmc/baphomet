# Build and Flash

GitHub Actions builds firmware only when a release tag matching `v*` is pushed. Run `python3 tools/release_version.py` to print the expected tag from the Baphomet and MeshCore versions in `examples/companion_radio/MyMesh.h`. CI rejects a mismatch. Pushing the matching tag, for example `v0.16.0-1.19.0`, builds every target and publishes a GitHub release with individual OTA `.bin` files, merged full-flash `.bin` files, and `SHA256SUMS`. The artifacts and release files are named after the build: `baphomet-<build>.bin` is the image for updating from the page, and `baphomet-<build>-merged.bin` is the full-flash image to write at `0x0`. Or build the firmware from source as below. The repository uses [uv](https://docs.astral.sh/uv/getting-started/installation/) for Python tooling and runs PlatformIO through `uv run`.

Each release build checks the compiled board identifier and both OTA slots with `python3 tools/check-ota.py <build>`. The release job publishes the usual binaries and checksums. For the latest stable release it then runs `tools/publish-ota.sh` from the checkout. This creates or fast-forwards the generated `ota` branch with the unmerged images and a `.baphomet-ota` marker containing the tag. Reserve this branch for the workflow and permit pushes from GitHub Actions. It keeps Git history of published images.

Each release job includes a size report showing the image size, OTA slot size and free space. The Station G3 uses the standard profile with mDNS, VL53L0X ranging and BME680 support. You can override the profile with `SERENITY_PROFILE=standard` or `SERENITY_PROFILE=compact` at build time. Run `tools/check-ota.py` before installing any custom build.

## Station G3 and T-Beam 1W migration

For fresh installs on the [Station G3](https://wiki.bqvoy.com/en/devkits/station-g3) and [T-Beam 1W](https://lilygo.cc/products/t-beam-1w), choose the corresponding `_16MB_` target. Both use two 6.25 MiB application slots and a 3.375 MiB filesystem. Baphomet 0.13.0 was the last release to include a legacy Station G3 image. Current builds support only `Station_G3_ESP32_16MB_companion_radio_web`. Do not rename or upload a 16 MiB image to a legacy device. The original 8 MiB T-Beam 1W profile remains available.

**Changing layouts requires a one-time USB flash.** Confirm the device has 16 MiB of flash. Back up your identity/private key and channel keys separately, export settings and contacts, and save any messages you need. The web backup alone is incomplete. Erase the flash and write the matching `-merged.bin` at `0x0`, then restore your data. This erases local data and relocates the filesystem. Use the same target for future OTA updates. If the hardware has only 4 MiB of physical flash, stay on the last compatible G3 release. A partition change cannot add flash capacity.

## Web assets and updates

After editing the web pages, run `uv run --with zopfli python tools/build-companion-panel.py --compact` to keep them small. The generator removes standalone comment lines and indentation from eligible scripts before compression. It keeps line breaks and skips scripts containing template literals, line continuations or block comments. The pages share one cached copy of the wordmark. Enlarging slots in a new partition table does not change the partition table of devices already in use.

The browser gets the tag, exact filename, byte count and digest from the GitHub Releases API. GitHub’s release asset redirect lacks the cross-origin headers required by browser pages, so downloads use `raw.githubusercontent.com/nasticmc/baphomet/ota/`. A missing or stale file fails verification. If publication fails, check the branch permissions and rerun the failed release job. Never substitute an unverified download.

## Setup

From the repository folder:

```bash
uv sync
```

## Animal editions

The normal command builds Max. To build all five [animal editions](aquarium.md#animal-editions) for one or more boards, run the following after setup. Replace the profile names with the exact targets for your devices.

```bash
uv run python tools/build-pets.py ThinkNode_M5_companion_radio_web LilyGo_TDeck_companion_radio_web
uv run python tools/build-pets.py --edition land Heltec_v3_companion_radio_web
```

Choose `max`, `water`, `air`, `land`, `dx` or `all`. The helper checks the board ID, both OTA slots, the exact animal tiles in the binary and the merged application. Preview a single edition locally with `python3 tools/companion-panel-mock.py --pets air`. Each edition gets a separate folder and SHA256SUMS under `.pio/pets/`. The filenames inside each folder stay identical so older WebUIs recognise the board. Use only a matching non-merged file for OTA. The automatic update channel follows the standard release, so use manual uploads to stay on a particular smaller edition.

For a direct build set the environment variable, for example `BAPHOMET_PETS=air uv run pio run -e ThinkNode_M5_companion_radio_web`. Standard firmware retains the same board identifiers and partitions across editions. A single-set build excludes other sets’ tile data. To edit artwork or the catalogue, install Pillow, run `python3 tools/build-animals.py`, then `python3 tools/build-companion-panel.py` and commit the updated sources and generated headers.

## Build and flash

Every build is named `<board>_companion_radio_web`. List them:

```bash
grep -ho '^\[env:[^]]*' variants/*/platformio.ini | cut -c6-
```

Build and flash one over USB:

```bash
uv run pio run -e heltec_v4_companion_radio_web -t upload
```

Add `--upload-port <port>` when more than one serial device is connected. The first build downloads the ESP32 toolchain, which takes a few minutes.

Build without flashing; the firmware for updating from the page is then `.pio/build/<build>/firmware.bin`:

```bash
uv run pio run -e heltec_v4_companion_radio_web
```

After a full flash erase, flash the merged image at `0x0` instead (use your board's chip: `esp32`, `esp32s3`, `esp32c3` or `esp32c6`):

```bash
uv run pio run -e heltec_v4_companion_radio_web -t mergebin
uv run pio pkg exec -p tool-esptoolpy -- esptool.py --chip esp32s3 --port <port> write_flash 0x0 .pio/build/heltec_v4_companion_radio_web/firmware-merged.bin
```

Watch the serial log:

```bash
uv run pio device monitor --port <port> --baud 115200
```

## Message history size

The device keeps 2,000 messages on boards with PSRAM and 160 on boards without, and saves them in flash (`/farscape_history` in SPIFFS) so they survive a restart, with which messages have been read in `/farscape_read`. The file is made at first start as large as the history, or smaller when the flash is short of room (it keeps a quarter of the file system free for contacts and channels); with less room than 32 messages the history isn't saved and starts again at each restart. Set `-D FARSCAPE_HISTORY_SIZE=<n>` in a build's `build_flags` to change it. Without PSRAM, the history comes from the same internal RAM Wi-Fi and the web server need, so raise it with care.

## Working on the page

The page's source is in `src/helpers/web/companion/`. After changing it, regenerate the header the firmware embeds, and commit both:

```bash
python3 tools/build-companion-panel.py
python3 tools/build-companion-panel.py --check   # fails if the header is out of date
```

The header holds the pages gzipped (about a quarter of their size), and the device sends them as they are with `Content-Encoding: gzip`.

Try the page without a device, with made-up contacts and traffic, at `http://127.0.0.1:8080/` (password `password`):

```bash
python3 tools/companion-panel-mock.py
```

## TLS

The firmware makes no TLS connections, but ESP-IDF's MQTT client links its TLS code anyway. `examples/companion_radio/NoTls.cpp` stands in for it on ESP-IDF 4 boards, which saves about 100 KB of flash on builds with the MQTT bridge. Remove that file before adding anything that connects with `https://` or `mqtts://`, as those connections fail while it's there.

## Adding a board

Each board's `variants/<board>/platformio.ini` has its shared settings and one or more `*_companion_radio_web` builds. To add an ESP32 board, start from the build of a similar board (same chip, and PSRAM or not) and change `extends` and the board-specific flags. A board needs Wi-Fi, so ESP32, ESP32-S3, ESP32-C3 and ESP32-C6 boards can be added; nRF52 and RP2040 boards can't.

## Docs

The docs site is built from `docs/` with [Zensical](https://zensical.org/):

```bash
uv run --group docs zensical serve
```
