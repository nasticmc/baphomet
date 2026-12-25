# Baphomet Web Companion

The `*_companion_radio_web` builds are MeshCore companion radios with a chat page built in. The radio joins your Wi-Fi, or opens its own setup network when it can't, and any browser on that network can open it to read and send messages. No app or computer needs to stay connected.

It runs on ESP32 boards: ESP32, ESP32-S3, ESP32-C3 and ESP32-C6. nRF52 and RP2040 boards have no Wi-Fi, so they can't run it. See [Supported boards](#supported-boards) for the build to use.

The device keeps its message history in flash, so it's still there after a restart (as much as fits: all of it on most boards, fewer messages where the flash is small). Each browser also keeps its own copy of the last 1,500 messages it has seen.

![The chat page in dark mode: recent chats, channels and the radio's companions on the left, a channel's messages and the composer on the right](./_assets/companion_web_chat_dark.png)

*Screenshots on this page come from the page's test server, with made-up names and messages.*

## Get the firmware

[Download prebuilt firmware](https://github.com/nasticmc/baphomet/releases/latest) for your [board profile](#supported-boards). Confirm the memory, partition layout and display variant. For existing installations follow [Updating from GitHub](#updating-from-github). Use the matching `-merged.bin` only for a full USB flash at `0x0`. Back up the radio identity, channel keys and settings beforehand.

Baphomet 0.15.0 includes the Max animal set. [Read about pet save migration](aquarium.md#animal-editions) before upgrading or reverting.

### Build locally

To compile and upload over USB with [uv](https://docs.astral.sh/uv/getting-started/installation/), run the following from the repository folder.

```bash
uv sync
uv run pio run -e heltec_v4_companion_radio_web -t upload
```

Use your board's build from [Supported boards](#supported-boards) in place of `heltec_v4_companion_radio_web`, and add `--upload-port <port>` if more than one serial device is connected. The first build downloads the ESP32 toolchain, which takes a few minutes. See [Build and Flash](./local-builds.md) for more.

### Updating from GitHub

Open **Settings → Firmware** and press **Check for updates**. The browser needs access to both GitHub and your node. On the setup network, join the radio to your home Wi-Fi first if your browser has no internet connection. The node itself only needs to be reachable from the browser.

1. Review the available version, file size and **Release notes**. The Settings tab shows a dot when an update is available.
2. Press **Download and install** and confirm. Keep the page open and the node powered. The browser downloads the exact board variant from the Baphomet repository on GitHub and checks its SHA-256 against the latest stable GitHub Release. The device checks it again before activating the image.
3. The page reconnects after reboot. Sign in again if prompted and check the installed versions. If the connection drops during upload, check the running version before retrying.

Checks run when opening the companion. After a check finds no newer release, this browser skips automatic checks for 24 hours. You can turn off automatic checks here or check manually at any time. GitHub sees the browser’s IP address during checks and the board filename during downloads. Device credentials stay on the local network. Use a trusted network because the page and local upload use HTTP.

If GitHub is unavailable, the new file is still publishing, or your browser cannot verify the download, **Manual upload** still accepts the matching OTA file or a locally built `.pio/build/<build>/firmware.bin`. Verify manual downloads against the release’s `SHA256SUMS`. Never upload a merged full-flash image here.

**Meshimi migration.** The earlier single-application layout has no second slot. Back up your identity and settings first. Install the new merged image once by USB to change partitions. Repartitioning can erase device data. Later versions support browser updates.

## Supported boards

None of these builds has been tested on hardware yet. They all compile, except the three marked: those need an e-ink display library that couldn't be downloaded when the list was made. Boards with PSRAM keep 2,000 messages on the device and boards without keep 160. Boards marked *no screen* have no display support in this firmware.

| Board | Build | Chip | History on the device | Notes |
| --- | --- | --- | --- | --- |
| DakeFPV 2.4G Nano Pro (ExpressLRS receiver) | `DakeFPV_2_4G_Nano_Pro_companion_radio_web` | ESP32-C3 | 160 | no screen; 2.4 GHz |
| DFRobot LoRaWAN ESP32-S3 | `DFRobot_LoRaWAN_ESP32S3_companion_radio_web` | ESP32-S3 | 160 |  |
| Ebyte EoRa-S3 | `Ebyte_EoRa-S3_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Generic ESP32 + E22 module | `Generic_E22_sx1262_companion_radio_web`<br>`Generic_E22_sx1268_companion_radio_web` | ESP32 | 160 | no screen |
| Heltec CT62 | `Heltec_ct62_companion_radio_web` | ESP32-C3 | 160 |  |
| Heltec RC32 | `heltec_rc32_companion_radio_web`<br>`heltec_rc32_without_display_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Heltec V2 | `Heltec_v2_companion_radio_web` | ESP32 | 160 |  |
| Heltec V3 | `Heltec_v3_companion_radio_web` | ESP32-S3 | 160 |  |
| Heltec V4 (OLED or TFT) | `heltec_v4_companion_radio_web`<br>`heltec_v4_tft_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Heltec V4 R8 (OLED or TFT) | `heltec_v4_r8_companion_radio_web`<br>`heltec_v4_r8_tft_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Heltec Vision Master E213 | `Heltec_E213_companion_radio_web` | ESP32-S3 | 2,000 | e-ink |
| Heltec Vision Master E290 | `Heltec_E290_companion_radio_web` | ESP32-S3 | 2,000 | build not checked yet |
| Heltec Vision Master T190 | `Heltec_T190_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Heltec Wireless Paper | `Heltec_Wireless_Paper_companion_radio_web` | ESP32-S3 | 160 | build not checked yet |
| Heltec Wireless Stick Lite V3 | `Heltec_WSL3_companion_radio_web` | ESP32-S3 | 160 |  |
| Heltec Wireless Tracker | `Heltec_Wireless_Tracker_companion_radio_web` | ESP32-S3 | 160 |  |
| Heltec Wireless Tracker V2 | `heltec_tracker_v2_companion_radio_web` | ESP32-S3 | 160 |  |
| LilyGo T-Beam (SX1262 or SX1276) | `Tbeam_SX1262_companion_radio_web`<br>`Tbeam_SX1276_companion_radio_web` | ESP32 | 2,000 |  |
| LilyGo T-Beam 1W | `LilyGo_TBeam_1W_16MB_companion_radio_web`<br>`LilyGo_TBeam_1W_companion_radio_web` | ESP32-S3 | 2,000 | 16 MiB for new installs. Second target for legacy OTA. [Migration](local-builds.md#station-g3-and-t-beam-1w-migration) |
| LilyGo T-Beam Supreme | `T_Beam_S3_Supreme_SX1262_companion_radio_web` | ESP32-S3 | 2,000 |  |
| LilyGo T-Deck and T-Deck Plus (SX1262) | `LilyGo_TDeck_companion_radio_web` | ESP32-S3 | 2,000 | with [chat on the device](#chat-on-the-t-deck) |
| LilyGo T-ETH Elite | `LilyGo_TETH_Elite_sx1262_companion_radio_web` | ESP32-S3 | 2,000 |  |
| LilyGo T-LoRa C6 | `LilyGo_Tlora_C6_companion_radio_web` | ESP32-C6 | 160 |  |
| LilyGo T-LoRa V2.1-1.6 | `LilyGo_TLora_V2_1_1_6_companion_radio_web` | ESP32 | 160 |  |
| LilyGo T3-S3 (SX1262 or SX1276) | `LilyGo_T3S3_sx1262_companion_radio_web`<br>`LilyGo_T3S3_sx1276_companion_radio_web` | ESP32-S3 | 2,000 |  |
| M5Stack Unit C6L | `M5Stack_Unit_C6L_companion_radio_web` | ESP32-C6 | 160 |  |
| Meshadventurer (SX1262 or SX1268) | `Meshadventurer_sx1262_companion_radio_web`<br>`Meshadventurer_sx1268_companion_radio_web` | ESP32 | 160 |  |
| Meshimi | `Meshimi_companion_radio_web` | ESP32-C6 | 160 |  |
| Meshnology W12 | `meshnology_w12_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Nibble Screen Connect | `nibble_screen_connect_companion_radio_web` | ESP32-S3 | 160 |  |
| Nibble Zero Connect | `nibble_zero_connect_companion_radio_web` | ESP32-S3 | 160 |  |
| RAK3112 | `RAK_3112_companion_radio_web` | ESP32-S3 | 160 |  |
| Station G2 | `Station_G2_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Station G3 (ESP32) | `Station_G3_ESP32_16MB_companion_radio_web` | ESP32-S3 | 2,000 | 16 MiB only. The old 4 MiB layout requires a USB migration before upgrading. [Migration](local-builds.md#station-g3-and-t-beam-1w-migration) |
| Tenstar ESP32-C3 (SX1262 or SX1268) | `Tenstar_C3_sx1262_companion_radio_web`<br>`Tenstar_C3_sx1268_companion_radio_web` | ESP32-C3 | 160 | no screen |
| ThinkNode M2 | `ThinkNode_M2_companion_radio_web` | ESP32-S3 | 160 |  |
| ThinkNode M5 | `ThinkNode_M5_companion_radio_web` | ESP32-S3 | 160 | [E-ink and button controls](aquarium.md#radio-controls) |
| ThinkNode M7 | `ThinkNode_M7_companion_radio_web` | ESP32-S3 | 2,000 |  |
| ThinkNode M9 | `ThinkNode_M9_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Unified ESP32-C3 LR1121 (ExpressLRS receiver) | `unified_esp32c3_lr1121_rx_companion_radio_web` | ESP32-C3 | 160 | no screen; 2.4 GHz |
| Waveshare ESP32-S3 LR1121 | `Waveshare_S3_LR1121_companion_radio_web` | ESP32-S3 | 2,000 |  |
| WHY2025 badge | `WHY2025_badge_companion_radio_web` | ESP32-C6 | 160 |  |
| Xiao ESP32-C3 | `Xiao_C3_companion_radio_web` | ESP32-C3 | 160 |  |
| Xiao ESP32-C6 | `Xiao_C6_companion_radio_web` | ESP32-C6 | 160 |  |
| Xiao ESP32-S3 | `Xiao_S3_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Xiao ESP32-S3 + LoRa2021F33 (2.4 GHz) | `Xiao_S3_LoRa2021F33-2G4_companion_radio_web` | ESP32-S3 | 2,000 |  |
| Xiao ESP32-S3 + Wio-SX1262 | `Xiao_S3_WIO_companion_radio_web` | ESP32-S3 | 2,000 |  |

## First setup

1. Flash the build and power the radio.
2. With no Wi-Fi saved, it opens an open network called **Baphomet-XXXX** (`XXXX` is the start of its public key). Join it.
3. Most phones, tablets and laptops then show a sign-in window with the radio's landing page (see [The setup network's sign-in page](#the-setup-networks-sign-in-page)). Tap **Set up Wi-Fi**. If nothing pops up, open `http://192.168.4.1/`.
4. The companion opens automatically unless you previously saved a web password.
5. In **Settings → Wi-Fi**, enter your network name and password and press **Save and connect**. The page waits for the device to join, then shows its address on your network, such as `http://192.168.1.50/`, with a bar at the top to copy it. The setup network stays up a few minutes for anyone still on it, then closes.
6. Join your network again and open that address. You can also find it from your router, or open `http://meshcore_<name>.local/` where your system supports `.local` names. `<name>` is the device name with anything other than letters, digits, `-` and `_` removed.
7. Optionally choose **Settings → Web password → Set password** to require sign-in. Use **Remove password** there to restore open access.

If the saved Wi-Fi can't be reached for a minute, the setup network opens again so you can fix it. Turn that off with **Open a setup network when Wi-Fi can't connect** in Settings, or `set setup.ap off` from the CLI.

### Wi-Fi power saving

In Baphomet 0.15.0, open **Settings → Wi-Fi → Wi-Fi power saving**. New installations start on **Balanced**. Upgrades retain the saved preference. **Off** keeps the Wi-Fi modem awake. **Balanced** lets it sleep between router delivery intervals. **Maximum** requests longer sleep and can delay incoming updates or affect multicast discovery. Use Balanced or Off if the connection becomes unreliable.

This setting applies to the Wi-Fi station. It leaves LoRa reception enabled. Running the setup access point continuously can limit savings.

### On the radio display

The home screen shows **Setup 192.168.4.1** when the setup network is active and the radio hasn't joined Wi-Fi. Once connected, it shows the radio's address on your network. **Wi-Fi offline** means neither address is available.

On e-ink home screens, the clock, unread count, IP address and LoRa noise floor appear together. The clock uses the radio's time zone. The address shows the setup network when it's active.

On small displays, unread messages appear oldest first. A short press advances the preview. Open **Message history** from the radio's home screens to browse the last 32 previews, including messages you've dismissed. This list is kept while the radio is running. On T-Deck, use **Chats** to revisit messages.

Under **Settings → Display**, preview the idle screen and set the timeout, text size, inversion, and when message previews are visible. The default timeout is one minute on a fresh install. Choose **Never** to disable automatic sleep.

- **Show clock** displays the time, with battery, Wi-Fi and unread counts. For large digits alone, choose **Clock layout → Full-screen clock** and **Save display**. This also enlarges the clock if you previously turned off the status information. The clock shows `--:--` until the radio has the time. OLED clocks move slightly to spread wear.
- **Turn screen off** clears e-ink to white before powering down. **Dark when idle** applies this same behaviour during the hours you select and can span midnight. Select matching hours to disable the schedule.
- On supported e-ink displays, the dashboard keeps a preview of the latest message when privacy is off. Set the clock refresh interval and the number of partial updates between full refreshes.

The browser and radio displays use the time zone in **Settings → Time zone**. It is a fixed UTC offset. Adjust it when your local offset changes.

### The setup network's sign-in page

While the open setup network is up, the device answers every name lookup on it with its own address, so a phone's "is there internet?" check reaches the radio, and the phone shows its sign-in window ("Sign in to network" on Android) with the landing page. Any web address typed on the setup network also leads there.

- The landing page links to the sign-in for Wi-Fi setup, and gives the address to open for chatting, with a **Copy** button.
- The sign-in window is a cut-down browser: an iPhone or iPad forgets your sign-in when it closes, and it may close when you switch apps. Setting up Wi-Fi works there; for chatting, open `http://192.168.4.1/` in Safari, Chrome or another browser. In Safari, **Share → Add to Home Screen** creates a shortcut with the Baphomet S icon. Re-add an older shortcut if it still shows a page preview.
- **Done** tells the device that this phone is finished: from then on, its check is told the network works, so it stays on the setup network without asking again. The device remembers that by the phone's address until the setup network closes.
- The network kept on with a password (below) doesn't do this, so phones aren't asked every time they join it.

### Keeping the device's own network on

The device can keep its **Baphomet-XXXX** network up all the time, alongside your Wi-Fi, so a phone or laptop can reach the radio wherever it is, with or without your Wi-Fi. In **Settings → Wi-Fi → The device's own network**, tick **Keep it on, even when Wi-Fi works**, choose a password (8 to 63 characters) and press **Save**. From the CLI: `set setup.ap.pwd <password>`, then `set setup.ap always`.

- While it's kept on, the network needs that password. When it isn't kept on, the setup network stays open as before.
- On it, the device is at `http://192.168.4.1/`. Devices on it can reach the radio but not your Wi-Fi or the internet.
- The radio has one Wi-Fi radio, so its network uses your Wi-Fi's channel. If your router changes channel, devices on the radio's network drop off for a moment.
- While someone is on the radio's network and your Wi-Fi isn't connected, the device tries your Wi-Fi every five minutes rather than constantly, since each try can drop them.
- Turn it off by unticking the box, or `set setup.ap on`. If you've forgotten its password, `get setup.ap` and `set setup.ap on` work from the serial rescue console.

## Using it

- **Chats** has a side panel, as in Farscape's Chat, with four sections: **Recent chats** (the ten newest conversations, with their last message, time and unread count), **Channels**, **DMs** (every companion the radio knows) and **Rooms** (room servers). Each companion and room shows its route, when it was last heard and a dot that is green when it was heard in the last hour and yellow within a day. Pick any of them to read it and write in the box at the bottom, so you can start a chat with a contact you haven't messaged yet. Enter sends; Shift+Enter starts a new line. Repeaters and sensors can't be chatted with, so they're only on the Contacts tab.
- The search box filters every section. Tap a section's heading to fold it; the page remembers which are folded. **✓✓** marks every chat as read. New contacts the radio hears appear within about half a minute.
- The box shows how many bytes are left in the message. Longer messages are split between words and the parts are sent five seconds apart.
- Tap a message for **Reply** (starts your message with `@[name]`), **Copy**, and **Send again** for a direct message that failed or wasn't confirmed.
- **＋** (new chat) adds a contact or a channel:
    - **Add a contact** takes a 64-character public key (spaces and colons are ignored), a `meshcore://contact/add` link, a contact card (`meshcore://` and the hex of a signed advert, as the MeshCore app's Share contact gives) or a share code written as `<public key:type:name>` (type 1 companion, 2 repeater, 3 room server, 4 sensor), as in Farscape. For a bare key, give the name and type. The contact is saved on the radio, with no route until it's heard (messages go by flood until then). A companion or room server opens as a chat; a repeater or sensor is shown on the Contacts tab.
    - **Add a channel** takes `#name` for a hashtag channel, or a name and the 32-digit hex secret for a private one.
- Press and hold a chat, channel or contact in the list (or right-click it), or use **⋯** in a chat's header, for its menu:
    - **Delete message history** removes the conversation's messages from the device and from every browser showing the page, after asking.
    - **Remove contact** (or channel, room server, repeater or sensor) removes it from the radio. Its messages stay until you delete them.
- For **room servers**, open **⋯ → Log in to room** from a saved room’s chat or its entry in Contacts. Enter the room password (up to 15 UTF-8 bytes), or leave it blank if the room allows guests. Use trusted Wi-Fi because the browser talks to the radio over plain HTTP. Baphomet does not save the password. Wait for confirmation before opening the chat. No reply can mean the room is out of range or silently declined the login.
- **Big bubbles** are available in Chats. Hold or right-click a message to enlarge it. In Chats you can also tap the message and choose **Enlarge**. Swipe sideways or use the arrow keys to read other messages in the same conversation. Choose **Reply** to write in large type, or tap the counter beside **Send** to enlarge a new message. Closing the editor keeps your draft.
- **Find messages** searches the open conversation by message text and sender. Clear the field to restore the full chat.
- **Aquarium** opens the [pet controls](aquarium.md) for the radio. All connected browsers share the same pet.
- **Contacts** lists everything the radio knows, including repeaters and sensors. **Message** opens a direct conversation with a companion or room server, and **⋯** (or holding the row) opens the same menu as in Chats.
- **Diagnostics** shows live [mesh and radio statistics](#mesh-diagnostics) and a copyable troubleshooting report.
- **Settings** groups controls under Device, Messaging, Connections and Maintenance. Choose a section in the sidebar, or use **Jump to…** on narrow screens. The page has the device name, adverts, Wi-Fi (and keeping the device's own network on), the shared time zone, contacts, the web password, firmware updates (use `firmware.bin`, not the merged file) and restart.
- **Settings → Radio** lets you set up a node from a browser. Pick a regional preset or enter the frequency in MHz, bandwidth in kHz, spreading factor, coding rate and path hash size. Presets use the same list as the T-Deck. They retain your TX power and client repeat choice, and keep the saved path hash size if the preset omits it. Check your local mesh settings, antenna band and legal power limit. On amplified boards, including the Heltec V4, output can exceed the TX power setting.
    - Press **Save radio** and confirm to apply the settings immediately. Wi-Fi stays available if the new settings leave you unable to hear your mesh. **Discard edits** restores the latest saved values before you apply changes.
    - Client repeat only works on frequencies allowed by the firmware. If the new frequency is rejected, turn off client repeat or choose a permitted frequency.
- **Settings → Firmware** lists the Baphomet and MeshCore versions separately. Release tags put Baphomet first, followed by MeshCore, for example `v0.16.0-1.19.0`.
- **Settings → Contacts** shows how many contacts the radio holds and sets which nodes it saves when it hears them advertise (MeshCore's auto-add settings, the same ones the MeshCore app sets):
    - **Only save the kinds of node ticked below**: off, the radio saves every node it hears. On, it saves only the ticked kinds: companions, repeaters, room servers and sensors.
    - **Save nodes heard**: at any distance, only directly, or up to a number of hops away.
    - **When the list is full, replace the oldest contact that isn't a favourite**: off, new nodes aren't saved once the list is full.

    Contacts you add with **＋** are saved whatever these say, as long as there's room.

    Contacts are kept in `/contacts3`. The last few changes (up to 64) go to `/contacts3j` instead, so hearing an advert writes one contact to flash rather than all of them. Firmware from before this was added reads only `/contacts3`: after going back to it, those last changes are missing until the nodes are heard again.

### Search, contacts and messages

Search Chats by message text or conversation name. A conversation's menu lets you pin it, favourite a contact, or assign a contact group. Find groups by name in Contacts. Pins, browser favourites, group labels and alert preferences are stored in the current browser.

Open **Details** on a message for its timestamps and available signal and hop information. Direct messages show delivery status. You can retry a failed or unconfirmed send. Channel messages have no delivery receipt.

In a saved companion’s chat, open **⋯ → Auto-reply**. Choose **Reply once** for the next direct message or **Always on (AFK)** for every direct message from that person. For an AFK message to all saved companions, use **Settings → Auto-reply → Set AFK message**. Only one rule can be active on the radio at a time.

The radio replies even when the browser is closed. Always-on replies survive a restart. One-time replies clear on restart. Review the active message and audience in **Settings → Auto-reply**, where you can turn it off. The radio reserves seven bytes for the `[Auto] ` prefix and ignores incoming messages with that prefix to prevent loops. Channels, room servers and repeaters never trigger replies.

### Mesh diagnostics

Open **📊 Diagnostics** to check the radio without transmitting a test packet. The tab refreshes every five seconds while visible. **Refresh** requests an immediate snapshot. A failed refresh leaves the previous reading visible with a warning. **Copy report** copies the snapshot as plain text, including board and firmware versions, without names, messages, keys or Wi-Fi credentials.

![Diagnostics tab with simulated traffic](./_assets/companion_web_diagnostics.png)

- **Packet activity** plots receive and transmit rates from successive samples. The browser keeps 36 intervals, about three minutes. A reboot, falling counters or a gap over 15 seconds starts a new graph.
- **Recent packets** lists the last 16 parsed receptions, completed transmissions and transmit failures. The radio keeps metadata in RAM and clears it on reboot. A flood count is the number of recorded path entries. A direct packet carries a route that can change along the way, so it has no distance estimate here. Scroll sideways on small screens for the signal columns.
- **Signal** describes the final hop. RSSI measures received power in dBm. SNR measures signal relative to noise in dB. LoRa can decode negative SNR. Compare several samples and the noise floor before changing an antenna or radio settings. A dash indicates an unavailable value.
- **Radio totals** count packets, including traffic outside your chats. RX read errors cover frames the radio detected but could not read. They cannot measure packets missed entirely. Duplicate counts reflect mesh duplicate detection. Repeated copies are common on a flood.
- **Airtime and buffers** help diagnose delays. A growing queue with little remaining TX budget can mean the radio is waiting to send. The budget is the dispatcher’s last recorded value, updated when it checks a send or completes one. The offline queue holds frames for a companion app. Dispatcher flags can describe past events even after recovery.
- **Saved routes** summarizes paths to contacts. A zero-hop path means no repeater is recorded. No learned path means the radio may need to flood. Advert timestamps depend on node clocks and do not prove current reachability.
- **Chat history** uses the radio’s retained messages, which can span reboots. The confirmed share counts delivered direct messages among those marked delivered, unconfirmed or failed. A missing acknowledgement does not prove a message was lost.

The read-only request `GET /api/farscape?op=diagnostics` uses the web panel’s existing access controls. Set a web password before joining a shared network. The event fields in order are age in seconds, direction (0 RX, 1 TX, 2 failed TX), payload type, flood path count (−1 for direct), packet bytes, RSSI and SNR. Signal values apply only to RX.

### Health, backup and recovery

**Radio health** reports estimated battery level, uptime, free storage and memory, Wi-Fi strength, the radio noise floor and the most recent sample retained in browser history. The activity chart counts messages the browser has received over the last 24 hours. Under **Settings → Alerts**, set different sounds for direct and channel messages and opt into a low battery alert. Sounds require interaction with the page first.

**Backup** exports public contacts, display settings and browser preferences. Restore adds missing contacts and applies the preferences. Keep the file private if contact names or public keys are sensitive. The export excludes messages, private keys, channel secrets and passwords.

When the radio has a previous firmware image recorded by its web updater, **Firmware** offers a restart into that image. Recordkeeping begins with updates installed by firmware that supports this feature. The previous image must still occupy the other OTA slot. Keep a compatible merged image handy for USB recovery.

## Aquarium

Baphomet 0.14.0 adds [care rewards and a guessing game](aquarium.md#rewards-and-guess-game), [egg adoption](aquarium.md#adopt-an-external-egg) and a [depth view](aquarium.md#depth-view).

**Appearance** lets you choose an animal, apply a hue to its body, markings or eyes, and randomise colours. [Animal editions](aquarium.md#animal-editions) explains the available sets, mystery eggs and how saved species work across firmware changes.

![Aquarium page](./_assets/companion_web_aquarium.png)

![Contacts, with each contact's type, route and when it was last heard](./_assets/companion_web_contacts.png)

![Display settings with a live e-ink preview and idle clock controls](./_assets/companion_web_settings.png)

Direct messages are marked **Not confirmed** when no acknowledgement arrives and **Failed** when they couldn't be sent. A missing acknowledgement doesn't prove the message wasn't received.

The device's clock is set from network time while it's on your Wi-Fi. On the setup network, the page gives it your browser's time instead.

## Chat on the T-Deck

Use `LilyGo_TDeck_companion_radio_web` for both the original T-Deck and T-Deck Plus with an SX1262. Choose a radio preset that matches your module (433, 868 or 915 MHz), antenna and local network before transmitting. Boards without a radio cannot run this mesh build. T-Deck V2 and Pro use different hardware.

The original works without GPS or with a Grove UART NMEA receiver. The Plus uses that UART for its built-in GPS, so leave Grove free. At startup the firmware checks for GPS data and tries 38,400, 9,600 and 115,200 baud when data arrives. See [LilyGO’s hardware guide](https://github.com/Xinyuan-LilyGO/LilyGoLib/blob/master/docs/hardware/lilygo-t-deck.md).

**Capturing a T-Deck boot log.** Connect a USB data cable and open the USB serial monitor at **115200 baud**. Press reset once with the trackball released. Reopen the port if it disconnects and wait at least 15 seconds. Copy the `[TDECK` lines, any `ERROR: radio init failed:` number and any reset or panic text. Include the board model, radio band and whether the backlight came on. Leave out keys, passwords and personal data.

The timestamps are milliseconds since startup. Once the main loop runs, the firmware replays its checkpoints once when USB is connected and at least 10 seconds have elapsed. It also does this if both SX1262 startup attempts fail. A warm reset may preserve the previous boot’s last checkpoint. Power loss clears it.

- `ST7789 init` or `ST7789 clear` as the last line helps narrow down a display startup stall.
- `first UI frame sent` means the firmware finished sending the screen data. The panel cannot confirm that pixels were visible.
- `no GPS detected (optional)` is normal on the original T-Deck without a GPS receiver.
- If there are no `[TDECK` lines, check the USB port and cable and capture any ESP32 boot messages. A failure before the application starts cannot produce these checkpoints.

The T-Deck build lets you chat on the T-Deck itself, with its touch screen, keyboard and trackball, without a phone or browser. It uses the same message history, contacts and channels as the web page, which works alongside it: a message sent from either shows up on both.

The four tabs are **Tank**, **Chats**, **Contacts** and **Device**, with the clock, battery and Wi-Fi state on the right. The radio starts on Tank when the pet is enabled and Chats otherwise.

- **Tank** opens the live [Aquarium](aquarium.md#radio-controls). Tap the arrows beneath the fish or roll up and down to browse actions. Tap the centre, click or press Enter to select. Keys 1–9 run actions directly. Press 0 for the animal picker in multi-animal builds. Backspace returns to Chats.
- **Device → Settings → Open Aquarium** also opens Tank. To switch the pet off, use **Aquarium → Disable pet** in the web companion.
- **Quick settings:** hold the trackball down for half a second on any screen, or tap the clock and battery at the top right, for screen brightness, the keyboard light, Aquarium, turning the screen off and the rest of Settings. Roll to choose, roll sideways (or tap **-** and **+**) to change, and hold the trackball again, press Backspace or tap outside to close. A short click acts when the trackball is let go.
- Elsewhere, tap a tab to go to it and tap anything in a list to open it, or roll the trackball left or right to change tab (one tab a roll), up or down to move through a list, and press it (or Enter) to open what's selected.
- **Chats** lists every channel and each direct conversation or room server in the history, newest first, with the last message and an unread count. The Chats tab shows the total unread.
- **Contacts** lists every contact the radio holds, as the page and the apps do: favourites (marked **\***) first, then the most recently heard, each with its type, route and when it was last heard. Opening a companion or room server starts a direct conversation; repeaters and sensors can't be messaged.
- In either list, typing searches by name; Backspace removes letters from the search. Drag the list to scroll it.
- In a conversation, type and press Enter (or the trackball) to send. The number by the message box is how many bytes are left. Roll up to read earlier messages and right to jump back to the newest; roll left, or press Backspace with the box empty, to go back. Drag the messages to scroll, tap **Send** to send and the arrow at the top left to go back. Your direct messages show **sending**, **delivered**, **not confirmed** or **failed**.
- **Device** shows the device name, the web page's address (or the setup network to join), Wi-Fi, radio settings, battery and counts. From there you can send an advert to nearby nodes or across the mesh, set up Wi-Fi (network name, then password; an empty name forgets the network), run any [CLI](#cli) command, such as `get wifi.status` or `reboot`, and open **Settings**.
- **Settings** (tap a setting, or roll to it and click, to change it; rolling sideways steps a value up or down; Backspace goes back; it's kept on the device). The list scrolls:
    - **Radio preset**: the MeshCore community's suggested radio settings, as the MeshCore apps list them (frequency, spreading factor, bandwidth and coding rate, and the path hash size where the preset sets one). The one in use is marked. Choose one and click or tap it again to set the radio; it changes straight away. Settings made another way show as **Custom**.
    - **Text size**: Normal, Large or Extra large. The Chats and Contacts lists and conversations grow; the tabs, buttons and Device screen keep their size.
    - **Brightness**: the screen's backlight, in eight steps.
    - **Keyboard light**: off, low, medium or high. It goes off with the screen and comes back with it. It needs keyboard firmware that takes the command, as LilyGo's has since 2023; Alt+B on the keyboard also turns it on and off.
    - **Screen turns off after**: 30 seconds to 10 minutes, or never (a minute to start with).
    - **Wake for new messages** and **New message pop-ups**: whether a new message lights the screen, and whether it shows at the bottom.
    - **Clock**: 24-hour or 12-hour times, everywhere on the screen.
    - **Time zone**: hours from UTC. Click to type it (like `+10`, `-5` or `+5:30`), or roll sideways to step half an hour. The browser and device use the same setting (`set web.tz`).
    - **Date and time**: set the clock by typing the local date and time (like `2026-12-14 09:30`), for when there's no Wi-Fi. With Wi-Fi the clock comes from the network, and a MeshCore app or the web page also sets it when they connect.
    - **Trackball speed**: slow, normal or fast.
    - **Touch screen**: off ignores touches (the trackball and keyboard still work). **Calibrate the touch screen** is here too.
    - **Reset settings** (click twice) puts these back, apart from the radio.
- New messages light the screen and show for a few seconds at the bottom; Settings can turn either off. Tap one to dismiss it. After a minute without input, the screen shows the clock or turns off, according to the web display settings. Any key, touch or trackball move wakes it without acting on it.
- Text is drawn smoothed in DejaVu Serif (rendered into the firmware by `tools/build-tdeck-fonts.py`). The fonts only have plain letters, digits and punctuation. Accented letters are shown without their accents, and emoji and other scripts show as a small box. Typing is limited to what the keyboard gives (Alt and Sym for digits and symbols).
- If taps land in the wrong place (or the screen is the other way round), choose **Device**, **Settings**, then **Calibrate the touch screen** with the trackball, and tap the middle of each of the three crosses. The result is kept on the device. Touch hasn't been tried on hardware yet, so this is the fix if it's off. The bottom of the Device tab says whether the touch screen and keyboard were found.
- There's no sound. After a restart the messages kept from before count as read.

## MeshCore apps

The MeshCore apps can still connect over Wi-Fi on port 5000, as with MeshCore's own Wi-Fi companion firmware. Messages they send and receive also appear in the web page's history. A message is removed from the device's queue once an app collects it, but stays in the web history.

Contacts, channels and settings are stored once on the radio, so the page, the T-Deck's screen and the apps share them, and a change made in one reaches the others:

- A contact added or removed on the page shows up in a connected app straight away.
- A channel added or removed on the page is sent to a connected app the way the radio answers an app asking for that channel, and changes to the name, radio settings (including a T-Deck radio preset) and automatic contact saving are sent the way the radio describes itself when an app connects. MeshCore's companion protocol has no notice made for these, so how an app shows them is up to the app: MeshCore Open shows new channels and settings straight away but keeps listing a removed channel until it reconnects. Reconnecting the app always brings it up to date.
- Channels, settings and contacts changed in an app show on the page within a few seconds, and on the T-Deck's screen within a second.
- What has been read is kept on the radio too, so every browser and supported on-device display share the read state. Reading a chat in the browser clears that conversation from the device’s unread count and leaves other conversations unread. The MeshCore apps keep their own unread counts.

Messages work differently. Each app keeps its own message list, and the companion protocol only hands an app the messages the radio receives, so:

- messages received while an app is connected or collected later reach the app, the page and the T-Deck's screen alike;
- messages sent from an app show on the page and the T-Deck's screen;
- messages sent from the page or the T-Deck's screen don't show in an app, as the protocol has no way to tell an app about a message another client sent. Replies to them do.

## CLI

These work from the CLI in a MeshCore app and from the serial rescue console.

| Command | What it does |
| --- | --- |
| `set wifi.ssid <name>` / `set wifi.pwd <password>` | Join a network (each change reconnects) |
| `set wifi.clear` | Forget the network |
| `get wifi.status` | Connection, address and signal |
| `wifi.reconnect` | Reconnect now |
| `get ui.invert` / `set ui.invert 0\|1` | Use normal (0) or inverted (1) device colours |
| `get ui.auto_off_blank` / `set ui.auto_off_blank 0\|1` | Show the clock (0) or turn the screen off (1) when idle |
| `get setup.ap` / `set setup.ap on\|off` | Setup network state, and whether it may open (`on` also stops keeping it on) |
| `set setup.ap always` | Keep the device's network on, with its password (set that first) |
| `set setup.ap.pwd <password>` | The password it uses while kept on: 8 to 63 characters |
| `get web.tz` / `set web.tz <offset>` | The shared time zone, as hours from UTC: `+10`, `-5`, `+5:30` |
| `get web.status` | Web server state and address |
| `set web.password <password>` | Require sign-in (4 to 32 characters, no spaces) |
| `clear web.password` | Restore password-free access |

Wi-Fi settings from an earlier `*_companion_radio_wifi` build are kept.

## Security

- The page uses plain HTTP, not HTTPS. Your Wi-Fi's own encryption (WPA2 or WPA3) protects it from outsiders, but anyone already on the same network can see the web password, the session and messages as they cross it. Use it on a home network you trust, never on public Wi-Fi.
- By default anyone who can reach the page can read and send messages, change settings and install firmware. Set a web password to restrict access. Keep the device off the public internet.
- The setup network has no Wi-Fi password, so the Wi-Fi password you enter there can be read by anyone nearby who is watching. It only opens while Wi-Fi isn't working; set Wi-Fi up somewhere private, and change your Wi-Fi password if you think someone was listening.
- Kept on, the device's network has a password because anyone on it could otherwise use the radio: the MeshCore app connection on port 5000 has no password of its own. It allows WPA as well as WPA2 for old devices; WPA is weaker, so use a long password you don't use anywhere else.
- The browser keeps a copy of the page, and asks the device each time whether it has changed. After a firmware update it gets the new one.
- The device dropped HTTPS so the memory a TLS session needs can hold message history instead (see the boards table above).
- Browsers signed in at the same time share one session. It ends after 15 minutes with no page open. Setting, changing or removing the password ends the shared session.

## Working on the page

The page's source is `src/helpers/web/companion/login.html`, `app.html` and `portal.html` (the setup network's landing page). After editing them, run:

```bash
python3 tools/build-companion-panel.py
```

to regenerate `src/helpers/web/CompanionPanelHtml.h`, and commit both. To try the page without a device, run `python3 tools/companion-panel-mock.py` and open `http://127.0.0.1:8080/`. The mock answers the same requests as the firmware, with made-up contacts and traffic. With `--setup-network` it starts with no Wi-Fi saved, as on the setup network: `/portal` is the landing page, and requests sent with another site's `Host` header (a phone's check, such as `curl -H 'Host: captive.apple.com' http://127.0.0.1:8080/hotspot-detect.html`) get the captive portal's answers. After **Save and connect** it takes a few seconds to "join" and keeps the setup network up for five minutes.

The page avoids features missing from Safari 15 (iOS 15), such as `<dialog>`, `color-mix()` and `dvh` units, and falls back where `requestSubmit()` is missing.

## Aquarium compatibility

See [Aquarium](aquarium.md) for supported boards, setup, visits and recovery.
