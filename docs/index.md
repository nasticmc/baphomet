# Baphomet Firmware Docs

Baphomet is MeshCore companion firmware for ESP32 boards with a chat page built in. The radio joins your home Wi-Fi, or opens its own setup network when it can't, and any phone or computer on that network can read and send messages from a browser. It includes a web companion inspired by the [Farscape app](https://github.com/eastmesh/farscape).

![The Baphomet web companion's chat page](./_assets/companion_web_chat_dark.png)

## Start here

- **Set up and use it, and find your board's build:** [Baphomet Web Companion](./companion-web.md)
- [Raise a pet and visit another radio](./aquarium.md)
- **Build and flash it:** [Build and Flash](./local-builds.md)

## Baphomet 0.16.0

[Download the firmware for MeshCore 1.19.0](https://github.com/nasticmc/baphomet/releases/tag/v0.16.0-1.19.0). Existing users can open **Settings → Firmware → Check for updates**. For a first installation, [find the exact board, memory and display variant](./companion-web.md#supported-boards) before flashing.

- Contact changes now use a journal to reduce flash writes. Back up your radio before downgrading because earlier firmware ignores up to 64 recent changes.
- The web companion caches unchanged pages and loads message history in batches.
- Browse [the updated creature artwork](./_assets/animal-catalogue.png) and adjust [Wi-Fi power saving](./companion-web.md#wi-fi-power-saving). Idle aquarium displays now follow the clock interval.
- [Adopt an egg](./aquarium.md#adopt-an-external-egg), earn care rewards, play Guess or try the new depth view. Firmware 0.13.0 cannot read an upgraded pet save.
- Check signal quality, packet activity, routes, airtime and delivery outcomes in [Diagnostics](./companion-web.md#mesh-diagnostics).
- Choose from [76 animals](./_assets/animal-catalogue.png) in the standard Max firmware. When enabled, the aquarium opens first and stays visible as you cycle through actions.
- Read the [pet save migration notes](./aquarium.md#animal-editions) before switching editions or downgrading.

## Current scope

These docs cover what this firmware adds to MeshCore. For general MeshCore behaviour, radio operation and the companion protocol the apps use, see [meshcore-dev/MeshCore](https://github.com/meshcore-dev/MeshCore).

## Australian regional references

These references are community-maintained rather than official project documentation, but they are useful for Australian regional setup notes, local conventions and area-specific MeshCore references.

### ACT / NSW / QLD / SA / TAS / VIC

- [wiki.eastmesh.au](https://wiki.eastmesh.au/)
- [wiki.meshcoreaus.org](https://wiki.meshcoreaus.org/)

### Sydney

- [nswmesh.au](https://nswmesh.au/)
- [github.com/nswmesh](https://github.com/nswmesh/)

### Brisbane

- [wiki.mbug.com.au/en/Meshcore/Settings](https://wiki.mbug.com.au/en/Meshcore/Settings)
