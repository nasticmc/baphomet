# Site survey

Baphomet measures how well a spot can reach the mesh. Take a reading, move, and take another: each one records the link to every repeater in direct range, in both directions. Readings stay on the radio through restarts and export as CSV or GeoJSON.

![The survey page with eight readings on its map](./_assets/companion_web_survey.png)

## Take a reading

1. Set the radio to your mesh's settings in **Settings → Radio**. A reading only covers repeaters on the same settings.
2. Connect your phone to the radio. Away from your Wi-Fi, use [the radio's own network](companion-web.md#keeping-the-devices-own-network-on).
3. Open **Survey**, type a label and choose **Take a reading**. Keep the radio still until it finishes.

- **Position** — With a GPS fix less than a minute old, the radio fills it in. Otherwise paste a latitude and longitude from a maps app. The page can't ask the phone, because browsers only share a location over HTTPS. **Edit** changes a reading's label and position later.
- **Measure** — **All in range** finds the repeaters, then pings each one, keeping the best six. Choose one repeater to measure that link alone, for example while aiming an antenna.
- **Pings** — How many go to each repeater. More give a better loss figure and use more airtime.
- **Repeat** — Takes a reading every 1 to 10 minutes, labelled Auto, until you stop it or restart the radio. This suits a drive with GPS, or watching one spot over a day.

Repeaters answer at most four discovery requests in two minutes, from everyone. After four readings the page counts down until the next. Another person surveying nearby uses up the same allowance and can make a good spot look dead. Readings of one chosen repeater have no such limit.

## Read the results

| Column | Meaning |
| --- | --- |
| SNR there | How well the repeater hears this radio, in dB |
| SNR here | How well this radio hears the repeater |
| RSSI | Signal strength at this radio, in dBm |
| Margin | How far the weaker direction is above the lowest SNR LoRa can decode at this spreading factor (-7.5 dB at SF7, -20 dB at SF12) |
| Pings | Answered out of sent. A ping is a round trip, so one lost either way counts |

| Link | Margin | Pings answered (with 3 or more sent) |
| --- | --- | --- |
| Good | 10 dB or more | 90% or more |
| Usable | 5 dB or more | half or more |
| Weak | under 5 dB | or under half |
| No link | not heard | |

A reading takes the grade of its best link. These grades are rules of thumb. Weather, foliage and traffic change a link, so leave margin and repeat readings that matter.

- If **SNR there** is much worse than **SNR here**, the repeater can't hear you well. Look at your transmit power and antenna, or noise at its site.
- LoRa radios stop reporting higher SNR at around 10 dB. Close to a repeater, compare RSSI instead.
- A high noise floor (shown at the top) points to interference at your spot.
- A repeater that answers discovery and never a ping may have repeating turned off, or run firmware older than MeshCore 1.11.

A reading that can't be sent, because the channel is busy or the transmit time allowance is used up, stops with a message and isn't saved as a dead spot.

## On the radio

- **OLED, LCD and e-ink screens** — Survey is the first page. Hold the button (or press Enter on a joystick) to take a reading, and again to stop. Each row shows a repeater, its SNR there and here in whole dB, and pings answered. On the ThinkNode M5, hold button 2 on any page to jump to Survey and take a reading. Wait eight seconds after switching on, as holding the button before then opens the rescue command line.
- **T-Deck** — Open the **Survey** tab and press Space, or tap **Take a reading**.

Readings from the radio have no label. Add one later with **Edit**. A radio without a screen is surveyed from the browser.

## Storage and export

The radio keeps up to 250 readings, fewer when its flash is nearly full. When the log is full it refuses new readings rather than dropping old ones. Export, then **Clear**. Deleted readings free their space only when you clear the log.

- **CSV** has a row for each repeater in each reading, for spreadsheets.
- **GeoJSON** opens in QGIS, geojson.io and similar tools, with a point for each reading.

Exports contain the locations you surveyed and the names and key prefixes of the repeaters heard. Anyone who can open the radio's page can read, export and clear the survey, so [set a web password](companion-web.md#security) on shared networks.
