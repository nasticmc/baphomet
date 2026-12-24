# Baphomet Aquarium

Baphomet 0.14.0 adds egg adoption, the Guess game, reward timers and depth rendering. **Downgrading to 0.13.0 can erase your upgraded pet.**

Baphomet includes the pet system in all 56 web profiles. The 20 screenless profiles use the browser. On radios with a display, open the tank on demand or show it in place of the idle clock. The clock and unread count remain visible on companion displays.

## Development build after 0.14.0

The updated catalogue, power settings and display timings below apply to the development build. [0.14.0 aquarium guide](https://github.com/nasticmc/baphomet/blob/v0.14.0-1.19.0/docs/aquarium.md) covers the published firmware.

## Install

Choose the exact [board, memory and display variant](companion-web.md#supported-boards) on the [release page](https://github.com/nasticmc/baphomet/releases/latest). T-Deck and T-Deck Plus share an image. Back up the radio identity, channel keys and settings before flashing.

- **Standard Max** — Open **Settings → Firmware → Check for updates**, or manually upload the matching `baphomet-<build>.bin`. Keep power connected during reboot.
- **Individual editions** — For the M5 or T-Deck, unpack the [0.14.0 pet editions archive](https://raw.githubusercontent.com/nasticmc/baphomet/pet-builds/baphomet-0.14.0-pet-editions-M5-TDeck.zip) and open the folder for the edition you want. Use its non-merged file for manual upload. The same board filename appears in each folder. Automatic updates return you to Max.
- **USB installation** — Follow the [flashing guide](local-builds.md). A full flash can replace partitions and data. Use `-merged.bin` only for USB.
- **Verification** — Download the release checksum file alongside the images or use the checksum file inside the archive. Run `sha256sum --ignore-missing -c SHA256SUMS` from the matching directory and confirm the selected image passes.

## Animal editions

**Max** is the default build. It combines the [LoRagotchi DX-Pro](https://github.com/DarkButterfly85/LoRagotchi-DX/blob/4dbc01ff7997d329a622bc221a303974c3637bb0/docs/dxpro.md) species catalogue with Baphomet’s own artwork, controls and storage. All sets work offline.

| Edition | Animals | Default for new saves |
| --- | ---: | --- |
| Max | 76 | Tropical fish |
| Water | 15 | Tropical fish |
| Air | 18 | Eagle |
| Land | 43 | Dog |
| DX | 1 | Tropical fish |

See [building pet editions](local-builds.md#animal-editions) for individual firmware choices. Max lets you switch between all three habitats without reflashing.

- **Web companion** — Open Aquarium and enable the pet. Under Appearance choose a habitat, select an animal and press **Apply animal**. Mystery egg chooses randomly from that habitat. Pick **All habitats** for a random choice across the entire catalogue. Selection preserves age and care. A hatched pet changes immediately.
- **Radio** — Open **Choose animal** below the tank. Select a habitat and then a species. A single-set build opens the species list directly. Choose **Back** to cancel. T-Deck users can press **0** to open the picker. Classic DX has one animal and skips the picker.
- **Colour** — Use Change colour, Markings, Eyes and Surprise colours on the device. In the browser select a body part and use the slider to apply one of 240 hues. Monochrome screens use patterns. Colour choices still travel with the pet to compatible displays.
- **Safety** — Finish visits and hatch any pending egg before changing species. Switching to firmware without the saved species shows that edition’s default while preserving the original choice. Return to Max to restore it. Applying another animal explicitly replaces the saved choice. Breeding requires the stored species to be available.
- **Upgrading** — Baphomet 0.14.0 migrates versions 1–3 to version 4, preserving species, traits, pending eggs and progress. Version 4 adds reward timers, display preferences and the last completed adoption receipt. Firmware 0.13.0 and earlier cannot read version 4. Downgrading may overwrite the pet. This format is specific to Baphomet.

[View all 76 animal sprites](./_assets/animal-catalogue.png)

## Raise a pet

1. Open the device web companion and choose **Aquarium → Enable pet**. Set a web password first on shared networks. By default Baphomet allows access without a password. The radio owns the fish, so all browsers see the same state.
2. Choose **Show clock** and a nonzero screen timeout to see the aquarium when idle. Screen-off and night settings still take priority.
3. The egg hatches after five minutes of enabled uptime. Expect Young at one hour, Adult at six hours and Elder at three days. The pet continues aging with the display off. It does not die or age during power loss. Progress checkpoints every five minutes with additional writes after actions. Allow several seconds for settings to save. The original Aquarium settings migrate on first boot. Back up before switching firmware. The browser settings export does not include the pet.
4. Feed, clean and change colour through the controls. Every ten mesh events can earn a meal while the hatched pet is home and awake. Sleeping hours are 21:00 to 07:00 at the radio’s local time. Check the time zone if travel is locked. Without a valid clock the fish stays awake.

## Rewards and Guess game

Incoming messages, new contacts and matched outgoing acknowledgements count towards meals. Each tenth event offers a meal. Missed opportunities during sleep or cooldown do not accumulate.

- The first credited meal adds three happiness points and schedules waste 30–90 seconds later. Manual feeding can still replenish food during the hour before the next bonus.
- Every 30 awake minutes subtracts one point plus one per piece of waste, up to four points total. Cleaning a dirty tank earns three points.
- A confirmed community return with the exact `C|AQUARIUM1` marker can earn five points every six powered-on hours. This limit persists across generations.
- Start **Guess game** on the device or in the browser. Choose **Higher** or **Lower** for each of five rounds. Correct guesses earn one point each. On a single-button radio, tap to switch choices and hold to submit. Happiness caps at 100.

## Adopt an external egg

Adoption requires a compatible sender implementing [LEG1](https://github.com/DarkButterfly85/LoRagotchi-DX/blob/4dbc01ff7997d329a622bc221a303974c3637bb0/EGG-ADOPTION.md). An ordinary visit or an unmodified RX does not offer eggs. The egg symbol is a discovery hint. Choose a sender you trust.

1. Save the sender as a chat companion with 🥚 in its advertised name. Bring your pet and any visitors home and hatch any pending egg first.
2. In **Aquarium → Adopt an egg**, select the contact, choose **Connect** and confirm. On the radio, cycle to the contact with **Next destination** or **Next contact**, then choose **Adopt egg** twice within eight seconds.
3. When the radio displays **Choose egg in app**, select the egg in the sender’s app. The two-minute window starts when you connect. You can cancel until saving begins. If the sender never responds, your current pet stays intact.
4. A valid egg permanently replaces the current pet. The radio preserves the species because LEG1 carries the generation and colour genes only. The five-minute hatch timer starts over. The radio sends **SAVED** only after reading back the new save and receipt. If the response is lost, the sender can repeat the identical transfer after a reboot.

## Radio controls

With the pet enabled, the aquarium is the first page after startup. Advance one page for the usual home screen or Chats. If the pet is off, the radio starts on that screen instead. You can still open the tank with the idle clock off. To turn the pet off, use **Aquarium → Disable pet** in the web companion.

- **ThinkNode M5** — After the first eight seconds of startup, hold button 2 for one second to switch between the tank and home. If the pet is disabled, hold the main button on Enable pet to start. A short press of button 2 still controls the light, a double press requests a full refresh and a triple press switches off the screen.
- **Single-button controls including M5** — Hold the main button on the tank or idle clock to open care controls. The selected action appears below the pet. Tap to advance, double-tap to go back, hold to select and triple-tap to leave the menu. For other input layouts use the browser for care.
- **T-Deck and T-Deck Plus** — Choose **Tank** in the top bar or **Aquarium** from quick settings. Tap **Enable Aquarium** if needed. Tap the arrows below the pet or roll up and down to browse actions. Tap the centre, click the trackball or press Enter to select. Number keys 1–9 run actions directly. Roll sideways to switch tabs. Backspace returns to Chats.

### T-Deck controls

| Keys | Actions |
| --- | --- |
| 0 | Choose an animal in Max, Air, Land or Water. |
| 1–3 | Feed, clean the tank or change colour. |
| 4–5 | Cycle through saved chat contacts, then visit the displayed destination or recall your pet. |
| 6–7 | Allow or stop new visits, or send the current guest home. |
| 8–9 | Breed eligible adults. After the visitor leaves, press 9 twice within eight seconds to retire the current pet and hatch its successor. |

The animated tank uses the same pet as the web page. The radio switches to its usual idle display after the configured timeout.

### Depth view

On T-Deck cycle to **Depth view** or **Pixel view** under the tank. In the browser, use the switch beside **Appearance** for Water animals. Both share the radio’s preference. Tropical fish vary with the marking colour. Blowfish use a rounded body. Other water animals keep their silhouettes with animated shading. Monochrome radios retain their high-contrast sprites.

![Simulated T-Deck views of three tropical fish variants and a blowfish](./_assets/animal-depth.png)

### Display motion

| Display | Open Aquarium | Idle tank |
| --- | --- | --- |
| ThinkNode M5 | The egg rocks, bubbles rise, and fish turn, blink and change their tail position. Visitors face the resident. | The same scene moves more slowly. |
| Heltec E213, E290 and Wireless Paper | Compact swimming fish, moving bubbles and a rocking egg. | Slower steps on the same layout. |
| OLED and compact LCD | Four frames per second while awake, one every two seconds while the pet sleeps. Food is the left meter, happiness the right. Colour drivers show inherited colours. | One scheduled frame per minute with the clock. |
| T-Deck and T-Deck Plus | Depth mode for water animals runs at up to 12.5 frames per second. After 30 seconds without input, animation slows to one frame per second. | The compact animation scales up to the colour screen. |

The WebUI caches the current pet, visitor and terrain. Switching tabs or hiding the browser pauses aquarium polling and animation. The system reduced-motion preference keeps the scene still between state updates.

For battery testing, compare the same board on 0.14.0 and the development build. Match brightness, Wi-Fi signal and power setting, screen timeout and mesh traffic. Measure average current over at least 15 minutes each with the display off, showing the idle clock and showing the open tank. Repeat with [Wi-Fi power saving](companion-web.md#wi-fi-power-saving) set to Balanced and check chat latency and missed packets. Scheduled redraws and timer counts alone cannot predict battery life.

These simulations use the firmware renderer. The M5 preview speeds up motion and shows only the tank area. Both previews compress growth and visiting into a few seconds.

![Accelerated M5 tank animation](./_assets/aquarium_m5.gif)

![Compact colour screen with care meters](./_assets/aquarium_compact.gif)

The M5 egg starts cracking after two minutes and opens further at four. The fish hatches after five minutes, grows through three sizes and closes its eye when asleep.

E-paper advances about every four seconds on the open page and every 30 seconds while the pet sleeps on that page. The idle tank advances once per minute. An idle clock interval above one minute also slows the idle animation to that interval. Incoming messages, clock changes and full refreshes can cause extra redraws. Motion uses uptime even before the clock syncs.

More frequent updates use more power and may leave faint outlines. In **Settings → Display**, use **Partial updates per full refresh** to set how often the panel clears. Zero disables periodic clearing. On the M5, double-press button 2 for a manual refresh. For minimum idle activity select **Turn screen off**.

## Raising another generation

Host an adult of the same species while your adult or elder is home. Choose Breed to save one egg. Body, scale and eye colours are inherited using the DX colour rules. After the guest returns, Retire and hatch permanently replaces the current pet with the next generation. Confirm only if you are ready to retire the parent. On the radio repeat the selection within eight seconds. The new egg follows the usual five-minute hatch cycle.

## Visit another device

Use matching MeshCore radio settings. Exchange adverts and add each radio to the other’s contacts. Choose a destination in the Aquarium control and select Visit once the fish has hatched. A visit sends the node name, fish identifier, life stage and appearance to the recipient. Hosting is off initially. **Allow visitors** accepts one visiting pet at a time. The local pet can travel while hosting.

- **LoRagotchi-DX** — Wait for Visiting. Use Recall to bring the pet back. Test the opposite direction by allowing visitors in Baphomet and starting the visit from DX.
- **LoRagotchi-Aquarium** — Connect the desktop application to a separate LoRagotchi-RX running its normal USB, BLE or bridge setup. Visit that RX contact from Baphomet. RX holds the original for about four seconds before starting its return. Allow for mesh delays. “Aquarium saved a copy” confirms RX storage. Check the desktop roster separately to confirm sync. The copy can remain after the original comes home. Baphomet acts as the visiting DX peer and does not replace the RX adapter.
- **Recovery** — A busy host declines the request. Lost replies trigger bounded retries. If a visit remains unconfirmed, retry Recall. Use Recover locally only when the peer cannot return the pet. Restarting clears visits as in classic DX. A remote copy may remain. Guest reservations expire after five minutes and a guest stays until its return is acknowledged or the radio restarts.

## Validation and limits

Host tests use the DX handlers from flackrat/LoRagotchi-DX 28ae9d4 and DarkButterfly85/LoRagotchi-DX 4dbc01ff, DrToxic/LoRagotchi-RX 9980ac2 and DrToxic/LoRagotchi-Aquarium 59127cc. They substitute in-memory messages and pipes for physical transport. Baphomet supports classic visits, extended H1 colours, S1 species identification and RX snapshot sharing. Air and Land pets send their species to hosts advertising A1 and L1 respectively. The host advertises its active habitat, including in Max. Older receivers and incompatible habitats may show a tropical fish. Unknown incoming IDs display as fish and cannot breed. Species are carried by compatible visits, not by legacy snapshot storage.

These are Baphomet builds with original 16 × 16 animal sprites and a separate high-resolution M5 fish. The animations differ from upstream. LEG1 adoption has been tested with simulated sender messages and storage failures. Physical transfers remain unverified. Native USB RX is a separate receiver role. Use a dedicated LoRagotchi-RX for the desktop Aquarium.

Run from the Baphomet checkout with the three source checkouts available locally.

```sh
g++ -std=c++17 -Isrc/helpers/ui tests/pet_state.cpp -o /tmp/pet-state
/tmp/pet-state
python3 tests/pet_interop.py /path/to/DX /path/to/RX /path/to/Aquarium
python3 tools/build-companion-panel.py --check
uv run pio run -e Heltec_v3_companion_radio_web
uv run pio run -e Heltec_v3_companion_radio_web -t mergebin
python3 tools/check-ota.py Heltec_v3_companion_radio_web
```

Hardware validation remains open. Start with one spare radio. Verify screen wake, Wi-Fi, history, incoming and outgoing chat, saved identity after reboot, idle current, free heap under traffic, visits in both directions, RX capture and a second OTA update before wider use.
