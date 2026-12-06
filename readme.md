<a href="https://ko-fi.com/mtiluk"><img src="./images/kofi-banner.png" alt="Support this project on Ko-fi" width="335"></a>

![Tracking Individual Flight](./images/flight-tracking.jpg)

# soko

A customisable display for RGB LED matrix panels. It started as a flight tracker and still is one: follow a single flight, or watch whatever is flying overhead. It now also shows the time, the weather, what's playing on Spotify, pictures and GIFs, your own data and notifications, all set up from a web page at **http://soko.local**.

There are two versions:

- **Firmware (C++)**, in [`firmware/`](./firmware): the current version, for the Adafruit MatrixPortal S3. Everything below is about this one.
- **CircuitPython**, in the repository root: the original flight tracker. It still works; see [CircuitPython version](#circuitpython-version).

## What it shows

soko plays a **playlist of apps**, one after another. Each app has its own settings, how long it stays on screen, and which days and hours it runs. Apps with nothing to show, like Spotify when nothing is playing, are skipped.

| App | What it does |
|---|---|
| **Flights** | **Radar** cycles through aircraft within a radius of home, with airline logo, route, aircraft type, and range and bearing. **Follow a flight** tracks one callsign: time since departure, time to arrival and a progress bar. A plane passing close can cut in straight away. |
| **Clock** | Large digits, 12 or 24-hour, with the date. |
| **Weather** | Conditions now and the next three days, from Open-Meteo. No account needed. |
| **Spotify** | The current song with album art. Needs a free Spotify developer app; the web panel walks you through it. |
| **Text** | Your own message, with an icon and colours. Long lines scroll. |
| **Image** | A picture or animated GIF you've uploaded. |
| **Custom** | Your own layout of text, icons, bars and boxes, filled with live data from any web address that returns JSON. |

**Notifications** can be sent from anything that makes web requests (Home Assistant, iPhone Shortcuts, scripts). They show over whatever is on screen:

```
curl -X POST http://soko.local/api/notify \
  -H "Content-Type: application/json" \
  -d '{"title":"Doorbell","text":"Someone is at the door","icon":"bell","colour":"#E0A000"}'
```

## The web panel

Open **http://soko.local** (or the board's IP address) from any device on the same Wi-Fi.

- **Now**: a live copy of the panel, memory and storage, and network details.
- **Apps**: add, reorder, switch on and off, and edit apps. Custom layouts have a drag-and-drop editor that can fetch your data and place values with a click.
- **Images**: upload pictures (resized for the panel in your browser) and GIFs.
- **Notify**: send a test notification, with examples for curl and Home Assistant.
- **Settings**: home location, time zone, units, brightness, night mode, Wi-Fi, a panel password, and firmware updates over Wi-Fi.
- **Info**: how everything works.

![The Now tab: a live copy of the panel](./images/web-now.png 'Now')
![Settings: home location, time zone and units](./images/web-settings.png 'Settings')
![The Info tab](./images/web-info.png 'Info')

## Hardware

- An RGB matrix panel with a HUB75 connector. I used a [high resolution 128x64 one.](https://s.click.aliexpress.com/e/_c3mOT811)
- An [Adafruit MatrixPortal S3](https://s.click.aliexpress.com/e/_c4bPcamx). It plugs straight into the back of the panel; no soldering needed.
- A 5V power supply that can deliver at least 4A.

The board only works with 2.4 GHz Wi-Fi.

## Installing the firmware

You'll need [PlatformIO](https://platformio.org/install) (the VS Code extension or the command line) and Python 3.

1. Plug the MatrixPortal S3 into your computer with a USB-C cable.
2. Build and flash the firmware:
   ```
   cd firmware
   pio run -t upload
   ```
3. Flash the airline logos to the board's storage. This only needs doing once, as it also erases any pictures uploaded in the web panel:
   ```
   pio run -t uploadfs
   ```

Before each build, the fonts and logos in [`fonts/`](./fonts) and [`logos/`](./logos) are converted, and the web panel ([`firmware/web/index.html`](./firmware/web/index.html)) is compressed into the firmware, automatically.

### Connecting to Wi-Fi

On first start soko has no Wi-Fi details, so it starts its own network called **soko-setup** and shows this on the panel.

1. Join **soko-setup** from your phone or computer.
2. Open **http://192.168.4.1** if a setup page doesn't appear by itself.
3. Under **Settings → Wi-Fi**, enter your network and save. soko restarts and joins it.
4. Open **http://soko.local**. Set your home location and time zone under **Settings → Home and time**, then build your playlist under **Apps**.

If soko can't join its network later, it starts **soko-setup** again so you can fix it.

You can also set Wi-Fi, home location and a panel password over USB, without the hotspot:

```
pip install pyserial
python firmware/tools/usb_setup.py
```

### Updating

Once soko is on your Wi-Fi, there's no need for the cable:

- **From the web panel**: Settings → Maintenance → Firmware, then choose `firmware/.pio/build/matrixportal_s3/firmware.bin`.
- **From the command line**: `pio run -e ota -t upload`. If you've set a panel password, add `upload_flags = --auth=your-password` to the `ota` section of [`platformio.ini`](./firmware/platformio.ini).

Your apps and settings are kept through updates.

### If the panel stays dark

Many high-resolution 128x64 panels use an FM6126A driver chip. If yours stays dark or shows noise, uncomment `cfg.driver = HUB75_I2S_CFG::FM6126A;` in [`firmware/src/display.cpp`](./firmware/src/display.cpp) and flash again.

## Data sources

- Aircraft positions: [adsb.lol](https://adsb.lol), a free, community-run ADS-B network.
- Routes and airlines: [adsbdb](https://www.adsbdb.com).
- Weather: [Open-Meteo](https://open-meteo.com).

None of these need an account or key. Please use them kindly: soko asks for flights every 15 seconds and the weather every 10 minutes.

## Project layout

```
firmware/
├── platformio.ini
├── partitions.csv          8MB layout: two app slots for updates, storage, settings
├── src/
│   ├── main.cpp            start-up, Wi-Fi, main loop
│   ├── playlist.cpp        which app is on screen
│   ├── display.cpp         drawing to the panel, ~40fps
│   ├── worker.cpp          network requests, on the second core
│   ├── web.cpp             the web panel and HTTP API
│   ├── config.cpp          apps and settings, saved as JSON
│   └── apps/               one file per app
├── web/
│   ├── index.html          the web panel
│   ├── icons.json          the 12x12 pixel icons
│   └── inter.woff2         the web panel's font (Inter, SIL Open Font License)
└── tools/                  build helpers and USB setup
```

Adding an app means writing a class with `configure`, `update` (runs on the network core) and `draw` (runs on the display core), then registering it in [`firmware/src/apps.cpp`](./firmware/src/apps.cpp).

## CircuitPython version

The original version, written in CircuitPython, is a flight tracker only.

**Flight mode** follows one callsign. The airline logo sits on the left with the callsign, route and aircraft type beside it. Below that is what the flight is currently doing, such as whether it's on the ground, how long since departure and how long remains, followed by a progress bar that fills as the aircraft covers the distance between its origin and destination.

**Radar mode** watches for all flights within a radius of your location and rotates through the aircraft inside it every ten seconds, nearest first. Each one shows its route with origin and destination cities, plus range and bearing from the device.

### Installation

Copy the project onto the CIRCUITPY drive:

```
CIRCUITPY/
├── code.py
├── settings.toml
├── fonts/
│   └── spleen.bdf
├── logos/
│   ├── BAW.bmp
│   ├── EZY.bmp
│   └── ...
└── soko/
    ├── api.py
    ├── app.py
    ├── config.py
    ├── hardware.py
    ├── model.py
    ├── net.py
    ├── system.py
    ├── theme.py
    └── screens/
```

Install the libraries with circup:

```
circup install adafruit_bitmap_font adafruit_display_text adafruit_display_shapes adafruit_requests
```

### Configuration

Everything lives in `settings.toml` (see [`settings.toml.example`](./settings.toml.example)). CircuitPython's TOML parser only handles integers and strings, so latitude and longitude must be quoted.

```toml
WIFI_SSID = "your-network"
WIFI_PASSWORD = "your-password"

# "flight" follows one aircraft, "radar" scans your area
MODE = "radar"

# Flight mode: the callsign to follow
CALLSIGN = "BAW117"

# Radar mode: where you are, and how far to look
HOME_LAT = "52.1328"
HOME_LON = "2.9731"
RADAR_NM = 50
```

Play around with `RADAR_NM` to find a balance between seeing aircraft and not overwhelming the board with too much data. Close to a major airport, 50nm is reasonable. Otherwise you may want 150nm, which covers most of the UK.

### Layout

All positioning lives in `theme.py` as named constants: row baselines, margins, logo origin and scale, and the brightness ladder. Adjusting the layout means editing numbers in one file rather than hunting through the screens.

The brightness values are multiples of `0x20` because the matrix runs at `bit_depth=3`, giving eight levels per channel. Anything between those steps rounds away on the panel, so intermediate values gain you nothing.

## Demo

![Loading Screen](./images/loading.jpg 'Loading Screen')
![Radar Screen One](./images/radar-one.jpg 'Radar Screen One')
![Radar Screen Two](./images/radar-two.jpg 'Radar Screen Two')

## Licence

soko is licensed under the [GNU General Public License v3.0](./LICENSE). You're free to use, change and share it; if you distribute a modified version, including on a device you sell, you must make its source available under the same licence.

Included work under its own licence:

- [Spleen](https://github.com/fcambus/spleen), the panel font, by Frederic Cambus: BSD 2-Clause.
- [Inter](https://github.com/rsms/inter), the web panel font, by Rasmus Andersson: SIL Open Font License 1.1.

The airline logos in [`logos/`](./logos) are trademarks of their owners and aren't covered by this licence.
