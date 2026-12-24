![Baphomet](docs/_assets/baphomet.svg)

# Baphomet Firmware

MeshCore companion firmware for ESP32 boards with a chat page built in, for the [Farscape companion app](https://github.com/eastmesh/farscape) project. The radio joins your home Wi-Fi, or opens its own setup network when it can't, and any phone or computer on that network can open it in a browser to read and send messages. No app or always-on computer is needed.

![The Baphomet web companion's chat page in dark mode, showing a channel with sender-coloured messages and the composer](./docs/_assets/companion_web_chat_dark.png)

The current source adds [egg adoption](docs/aquarium.md#adopt-an-external-egg), [care rewards and a guessing game](docs/aquarium.md#rewards-and-guess-game) and [shaded water animals](docs/aquarium.md#depth-view) after the 0.13.0 release. Back up your radio before testing. The upgraded pet save cannot be read by 0.13.0.

## What it does

- **Wi-Fi with a setup fallback.** With no Wi-Fi saved, or when it can't connect for a minute, the radio opens an open network called `Baphomet-XXXX`. Join it and most phones pop up its sign-in page (or open `http://192.168.4.1/`), then enter your Wi-Fi details; the page then shows the radio's address on your network. It can also keep that network on all the time, with a WPA/WPA2 password, so devices can reach the radio away from your Wi-Fi.
- **Chat in the browser.** Recent chats, channels and every companion and room server on the radio in one list, as in Farscape's Chat, so you can message any contact. Unread counts, sender colours, and when each contact was last heard. Long messages are split between words and sent five seconds apart. Tap a message to reply, copy it or send it again.
- **[Mesh diagnostics](docs/companion-web.md#mesh-diagnostics).** Check packet activity, signal quality, routes, airtime and delivery outcomes from the browser.
- **Aquarium.** Choose from 76 Water, Air and Land animals, host visitors, breed matching adults and travel to LoRaGotchi-DX radios. The radio saves your pet. [See controls and compatibility](docs/aquarium.md).
- **Contacts, channels and settings.** Search the radio's contacts, add contacts by public key, link, contact card or share code, remove contacts and delete a chat's history (press and hold it), choose which kinds of node the radio saves automatically, add `#hashtag` or private channels, choose a regional radio preset or tune the radio manually, change the device name and web password, send adverts, and install firmware updates from the page.
- **Chat on a T-Deck.** A LilyGo T-Deck build has chats, contacts, device status and settings (radio presets, text size, brightness, keyboard light, clock and time zone, screen time-out) on its own screen, used by touch, its keyboard or the trackball, alongside the web page.
- **Shared history.** The device keeps recent messages (2,000 on boards with PSRAM, 160 without) in flash, so they survive a restart, including ones sent and received through MeshCore apps. Each browser also keeps its own copy of the last 1,500.
- **MeshCore apps still work.** They connect over Wi-Fi on port 5000, as with MeshCore's own Wi-Fi companion firmware.

The full guide is [Baphomet Web Companion](./docs/companion-web.md).

## Screenshots

These screenshots come from the page's test server (`tools/companion-panel-mock.py`), with made-up names and messages.

### Chat

The page follows the system's light or dark setting.

![Chat in light mode: recent chats, channels and DMs with unread counts beside a channel's messages](./docs/_assets/companion_web_chat_light.png)

### Aquarium

![Web aquarium with care and travel controls](./docs/_assets/companion_web_aquarium.png)

### Phone

<p>
  <img src="./docs/_assets/companion_web_phone_list.png" alt="Recent chats, channels and DMs on a phone" width="300">
  <img src="./docs/_assets/companion_web_phone_chat.png" alt="A channel on a phone with the Baphomet wordmark and message composer" width="300">
</p>

### Contacts

![Contacts list with type filter, route and when each was last heard](./docs/_assets/companion_web_contacts.png)

### Settings

![Display settings with a live e-ink preview and idle clock controls](./docs/_assets/companion_web_settings.png)

## Supported boards

Station G3 now supports only the 16 MiB layout. Version 0.13.0 was the final legacy G3 release. For new T-Beam 1W installs choose 16 MiB as well. Devices using the older layouts need a [USB migration](docs/local-builds.md#station-g3-and-t-beam-1w-migration) to use the larger slots. The T-Beam 1W retains its legacy OTA build.

There are web companion builds for 47 ESP32 boards (ESP32, ESP32-S3, ESP32-C3 and ESP32-C6), including:

- **Heltec:** V2, V3, V4 and V4 R8 (OLED or TFT), Wireless Stick Lite V3, Wireless Tracker and Tracker V2, Wireless Paper, Vision Master E213, E290 and T190, CT62, RC32
- **LilyGo:** T-Beam, T-Beam 1W, T-Beam Supreme, T-Deck and T-Deck Plus (SX1262), T3-S3, T-LoRa V2.1-1.6, T-LoRa C6, T-ETH Elite
- **Seeed Xiao:** ESP32-S3 (several radio add-ons), ESP32-C3, ESP32-C6
- **Elecrow ThinkNode:** M2, M5, M7, M9
- **Others:** Station G2 and G3, RAK3112, Ebyte EoRa-S3, DFRobot LoRaWAN ESP32-S3, Waveshare ESP32-S3 LR1121, Meshnology W12, Meshadventurer, M5Stack Unit C6L, Meshimi, WHY2025 badge, Nibble Screen and Zero Connect, Tenstar ESP32-C3, generic ESP32 with an E22 module, and two ESP32-C3 ExpressLRS receivers

The [full list](./docs/companion-web.md#supported-boards) gives each board's build name. None has been tested on hardware yet. Boards with PSRAM (Heltec V4, T-Beam, T-Deck and others) keep 2,000 messages on the device; boards without keep 160. nRF52 and RP2040 boards have no Wi-Fi, so they can't run this firmware.

## Get the firmware

[Download Baphomet 0.13.0 for MeshCore 1.19.0](https://github.com/nasticmc/baphomet/releases/tag/v0.13.0-1.19.0) or check [the latest release](https://github.com/nasticmc/baphomet/releases/latest). The standard images include all 76 animals. This release adds [mesh diagnostics](docs/companion-web.md#mesh-diagnostics) and opens the aquarium first on supported displays when your pet is enabled.

**Upgrading from 0.12.x?** The radio migrates your fish and any pending egg automatically. Older firmware cannot read the new save and may overwrite it. The settings export does not include pets.

- **Existing installation** — Open **Settings → Firmware → Check for updates**. For manual upload, choose the exact [board profile](docs/companion-web.md#supported-boards) and download `baphomet-<build>.bin`.
- **Full USB flash** — Use the matching `baphomet-<build>-merged.bin` at `0x0`. Back up your identity and settings first. Never upload a merged image through the browser.
- **Smaller animal sets** — See [animal editions](docs/aquarium.md#animal-editions) for Water, Air, Land and classic DX.

### Build from source

GitHub Actions builds firmware only when a release tag matching `v*` is pushed. Run `python3 tools/release_version.py` to check the expected tag. For a local build, follow the steps below.

1. Install [uv](https://docs.astral.sh/uv/getting-started/installation/).
2. From this folder, run `uv sync`.
3. Connect the board over USB and run:

   ```bash
   uv run pio run -e heltec_v4_companion_radio_web -t upload
   ```

   Use your board's build in place of `heltec_v4_companion_radio_web`, and add `--upload-port <port>` if more than one serial device is connected.

The first build downloads the ESP32 toolchain, which takes a few minutes. For later updates, open **Settings → Firmware**. Choose **Check for updates** and **Download and install** to get the matching stable release from GitHub. Manual uploads still work. See [Updating from GitHub](./docs/companion-web.md#updating-from-github) for checksum checks, browser requirements and the one-time Meshimi migration.

See [Build and Flash](./docs/local-builds.md) for more commands.

## Working on the page

The page's source is plain HTML in [`src/helpers/web/companion/`](./src/helpers/web/companion). After editing it, regenerate the header the firmware embeds:

```bash
python3 tools/build-companion-panel.py
```

To try the page without a device, run `python3 tools/companion-panel-mock.py` and open `http://127.0.0.1:8080/`. It answers the same requests as the firmware, with made-up contacts and traffic.

The firmware side is in:

- [`examples/companion_radio/FarscapeWeb.cpp`](./examples/companion_radio/FarscapeWeb.cpp): Wi-Fi, the web server, message history, and handing web requests to the main loop
- [`examples/companion_radio/MyMeshWeb.cpp`](./examples/companion_radio/MyMeshWeb.cpp): the `/api/farscape` JSON API
- [`src/helpers/web/WebPanelServer.cpp`](./src/helpers/web/WebPanelServer.cpp): the web server: sign-in, the pages and firmware upload over plain HTTP

## What's in this repository

Only the web companion and the MeshCore code it uses. The MeshCore-EastMesh builds this started from (repeater observers, ESP-NOW and MQTT bridges, room servers), MeshCore's other firmware (repeaters, room servers, sensors) and its nRF52, RP2040 and STM32 support have been removed. For those, use [MeshCore](https://github.com/meshcore-dev/MeshCore) or [MeshCore-EastMesh](https://github.com/xJARiD/MeshCore-EastMesh). MeshCore's own documentation, including the companion protocol the apps use, is in [MeshCore's `docs/`](https://github.com/meshcore-dev/MeshCore/tree/main/docs).

## Security

The web page opens without a password by default. You can require one in **Settings → Web password**. It uses plain HTTP (dropping HTTPS freed the memory for a larger message history), so anyone on that network can see the password and messages as they cross it, and Wi-Fi details typed on the open setup network can be overheard. Kept on, the device's own network needs a password, since the MeshCore app connection has none. Without a web password, anyone who can reach the page can read and send messages, change settings and install firmware. Keep the device on a trusted network. See [Security](./docs/companion-web.md#security) in the guide, and [SECURITY.md](./SECURITY.md) to report a vulnerability.

## Credits and license

Baphomet builds on [EastMesh/Serenity](https://github.com/Eastmesh/serenity), including its loragotchi-test branch. The colour helpers in src/helpers/ui/dx come from [LoRagotchi-DX](https://github.com/DarkButterfly85/LoRagotchi-DX) under the [MIT license](src/helpers/ui/dx/LICENSE).

Serenity is a fork of [xJARiD/MeshCore-EastMesh](https://github.com/xJARiD/MeshCore-EastMesh) at commit `6023dce74f72f309c5828ae3ea0314b21269fcaf` (4 December 2026), which is based on [MeshCore](https://github.com/meshcore-dev/MeshCore) by Scott Powell / Ripple Radios and the MeshCore contributors. ExpressLRS board support came to MeshCore-EastMesh from [f3sty/MeshCore](https://github.com/f3sty/MeshCore).

MIT licensed. The license and copyright notices are in [license.txt](./license.txt).
