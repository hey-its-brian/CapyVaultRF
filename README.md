<p align="center">
  <img src="art/readme/banner.png" alt="VaultRF: a capybara in a cog, green on black" width="100%"/>
</p>

> "War. War never changes."
> *Fallout*

Radio work doesn't change much either. You listen, you find out what is talking, and you poke at the things you own until they tell you how they work.

**VaultRF** is a handheld multi-band wireless toolkit for the ESP32. One device covers Wi-Fi, Bluetooth LE, 2.4 GHz (nRF24), sub-GHz (CC1101), infrared, RFID/NFC and GPS, driven from a 2.8" touchscreen that looks like it was pulled out of a fallout shelter.

It is my fork of [ESP32-DIV](https://github.com/cifertech/ESP32-DIV) by [CiferTech](https://github.com/cifertech). The radio tools are his. The interface, the name, the art and the build setup are mine, and they are different enough that this is its own thing. If VaultRF does something you don't like, that's on me, not on him. Full credit is [at the bottom](#credits).

> "With great power comes great responsibility."
> *Spider-Man*

**Use this on your own gear, or on gear you have written permission to test.** Several of these tools transmit, and a few of them are illegal to point at anything that isn't yours. Check your local laws before you press the button.

## Contents

- [What's different from ESP32-DIV](#whats-different-from-esp32-div)
- [First time? Start here](#first-time-start-here)
- [The tools](#the-tools)
- [Hardware](#hardware)
- [Build and flash](#build-and-flash)
- [SD card](#sd-card)
- [Make it yours](#make-it-yours)
- [Limits, read these](#limits-read-these)
- [What's in the repo](#whats-in-the-repo)
- [License](#license)
- [Credits](#credits)

## What's different from ESP32-DIV

| | ESP32-DIV | VaultRF |
|---|---|---|
| Look | Dark or light theme, orange accent, icon grid | One phosphor theme, green or amber, with optional CRT scanlines |
| Home screen | Grid of category icons | Six tabs, a figure with live condition bars, and a status footer |
| Radio menus | One list per radio | One Radios screen: tool list, figure and note, a tab per radio |
| Extras | | A clock |
| Art | Skull logo and skull loading animation | Original capybara art: splash, loading screens and menu icon |
| Name on the air | `ESP32-DIV` | `VaultRF` (Bluetooth name, access points, WiGLE uploads, logs) |
| Hardware targets | V1, V2, CYD | VaultRF v1 (the ESP32-DIV V2 board), plus my hand-wired and CYD builds |
| Build | Arduino IDE, prebuilt binaries, web flasher | PlatformIO, from source |
| Radio tools | The originals | The same tools, same behaviour |

The short version: same engine, different dashboard.

## First time? Start here

> "Don't Panic."
> *The Hitchhiker's Guide to the Galaxy*

Everything hangs off one home screen. Here it is with the parts labelled. This picture is drawn from the firmware's own layout code, fonts and art, so it is what you will see on the panel, give or take the readings.

<p align="center">
  <img src="art/readme/home-screen.png" alt="The VaultRF home screen with its status bar, category tabs, figure, condition bars and footer labelled" width="100%"/>
</p>

### What you're looking at

- **Status bar** (top strip): battery, a Bluetooth icon and Wi-Fi bars that light up when the background scan hears something, chip temperature, and the SD card. A satellite icon blinks here while the wardriver is running. This bar stays on screen inside most tools.
- **Tabs**: six tabs in two rows. The lit one is selected. Radios holds the Wi-Fi, Bluetooth, 2.4 GHz and Sub-GHz tools; More holds infrared, RFID and GPS.
- **Figure and condition bars**: the capybara in the middle is decoration. The bars around it are not. WIFI and BLE grow with the number of devices heard by the last background scan, SD shows whether a card is ready, and PWR is the battery. The 2.4G and SUBG bars are fixed labels for now.
- **Footer**: power (a percentage, or `PWR EXT` on boards with no battery sensing), the firmware version, and the SD card state.

### Getting around

| You want to | Touch | Buttons (VaultRF v1 board) |
|---|---|---|
| Open a tab | Tap it | LEFT and RIGHT step through the tabs, UP and DOWN change row, SELECT opens |
| Pick a tool in More or Tools | Tap its row | UP and DOWN move, SELECT opens |
| Go back | Tap `Back to Main Menu` | Same row, with SELECT |
| Drive a tool | Use the touch buttons along the bottom of the screen | The five buttons do the same jobs |

### The Radios screen

> "E.T. phone home."
> *E.T. the Extra-Terrestrial*

The four radios share one screen, laid out like a Pip-Boy 3000 page. It opens behind a loading card, and then looks like the second picture here.

<p align="center">
  <img src="art/readme/screens.png" alt="Four VaultRF screens: the loading card with a capybara in a trench coat, the Radios screen, the clock, and the Radios screen in amber" width="100%"/>
</p>

- **Title line**: where you are, and which row is highlighted out of how many.
- **List**: the tools for the selected radio. It scrolls when there are more than fit.
- **Detail box**: a figure and a one-line note for the highlighted tool, and an OPEN button.
- **Tabs along the bottom**: `<` goes home; WIFI, BT, 2.4G and SUBG pick the radio.

| You want to | Touch | Buttons |
|---|---|---|
| Read about a tool | Tap its row | UP and DOWN |
| Start it | Tap OPEN, the figure, or the highlighted row again | SELECT |
| Change radio | Tap a tab | LEFT and RIGHT |
| Go home | Tap `<` | LEFT from the WIFI tab |

### The menu map

```
Radios      WIFI   Packet Monitor, Beacon Spammer, WiFi Deauther,
                   Probe Request Flood, Deauth Detector, WiFi Scanner,
                   Captive Portal, Hidden SSID Revealer, WPS Scanner,
                   ARP Scanner, Karma Attack
            BT     BLE Jammer, BLE Spoofer, Sour Apple, AirTag Spoofer,
                   AirTag Sniffer, Sniffer, BLE Scanner, BLE Rubber Ducky,
                   Skimmer Detect
            2.4G   Scanner, Proto Kill, ESB Sniffer, ESB Replay,
                   MouseJack Scan, MouseJack Inject
            SUBG   Replay Attack, SubGHz Jammer, De Bruijn / Brute,
                   Jamming Detector, Saved Profile

More        IR Remote    Record, Saved Profile, Universal Controller
            RFID/NFC     Card Reader, Card Clone, Erase, Dump, Decode Access,
                         Jam Reader, Tag Disrupt, Disrupt Emulate
            GPS          Wardriver, Satellite Scanner

Tools       Serial Monitor        Touch Calibrate       SD File Manager

Clock       Time and date, and a mode to set them

Settings    Brightness            Scanlines             Color
            Clock                 NeoPixel              Auto Scan

About       Name, credits, board and where to find the source
```

### The clock

Big digits, the date under them, the weekday under that. Tap **Set** (or press RIGHT) to set it: `-` and `+` change the lit part, **Next** moves on, **Done** saves. Tapping the hours, the minutes or a part of the date jumps straight to it.

The ESP32 keeps the time itself, with no battery behind it. It holds through a restart, but after the power has been off the clock reads `TIME NOT SET` until you set it again.

### Settings

Six rows, then Save. Leaving the screen saves too.

| Setting | What it does |
|---|---|
| Brightness | Backlight level, 1 to 100 |
| Scanlines | Faint CRT scanlines: every third pixel row is drawn 20 percent darker. On by default |
| Color | Green or amber phosphor |
| Clock | 24 hour or 12 hour time on the clock screen |
| NeoPixel | The status LEDs on boards that have them |
| Auto Scan | The background Wi-Fi and Bluetooth scan that feeds the status bar and the condition bars |

If taps land in the wrong place, run **Tools > Touch Calibrate** first. It takes four taps.

## The tools

These are CiferTech's tools from ESP32-DIV v1.7.2. VaultRF changes how they look, not what they do.

### Wi-Fi

| Tool | What it does |
|---|---|
| Packet Monitor | Live waterfall across all 14 channels, with optional PCAP logging to SD |
| WiFi Scanner | Lists nearby networks with details |
| Beacon Spammer | Broadcasts fake network names, custom or random |
| WiFi Deauther | Sends deauthentication frames to knock clients off an access point |
| Deauth Detector | Watches for deauth attacks aimed at you |
| Captive Portal | Access point, DNS and web server; can clone a network and serve a sign-in page |
| Probe Request Flood | Floods probe requests to stress an access point |
| Hidden SSID Revealer | Gets hidden networks to give up their names |
| WPS Scanner | Finds access points with WPS turned on |
| ARP Scanner | Joins a network and maps the devices on it, with IP and MAC |
| Karma Attack | Listens for probe requests and answers as the network a device is looking for |

### Bluetooth

| Tool | What it does |
|---|---|
| BLE Scanner | Finds BLE devices, hidden or not |
| Sniffer | Tracks MAC, signal strength, packet count and last-seen time |
| BLE Spoofer | Broadcasts fake BLE advertisements |
| Sour Apple | Spoofs Apple advertisements (the pop-up kind) |
| BLE Jammer | Disrupts BLE and classic Bluetooth channels |
| BLE Rubber Ducky | Acts as a Bluetooth keyboard and types scripts from `/ducky` on the SD card |
| AirTag Spoofer | Broadcasts fake AirTag signals |
| AirTag Sniffer | Watches for AirTags in range |
| Skimmer Detect | Scans for the Bluetooth modules that card skimmers tend to use |

### 2.4 GHz (nRF24)

| Tool | What it does |
|---|---|
| Scanner | Spectrum analyzer across 128 channels |
| Proto Kill | Disrupts Zigbee, Wi-Fi and other 2.4 GHz protocols |
| ESB Sniffer | Passively captures Enhanced ShockBurst packets |
| ESB Replay | Replays captured ESB packets |
| MouseJack Scan | Finds vulnerable wireless mice and keyboards |
| MouseJack Inject | Types keystrokes into a vulnerable wireless receiver |

### Sub-GHz (CC1101)

> "Open the pod bay doors, HAL."
> *2001: A Space Odyssey*

| Tool | What it does |
|---|---|
| Replay Attack | Captures a sub-GHz command (a garage remote, say) and plays it back |
| SubGHz Jammer | Disrupts sub-GHz links across several bands |
| De Bruijn / Brute | Runs through every fixed code for simple remotes |
| Jamming Detector | Receive-only watch for sub-GHz jamming, the kind used against car fobs |
| Saved Profile | Stores and manages the signals you captured |

### Infrared

| Tool | What it does |
|---|---|
| Record | Captures a real remote press, shows it, replays it and saves it to SD |
| Saved Profile | Browses your captures, with signal and carrier frequency intact |
| Universal Controller | Built-in profiles, SD imports, favourites and a remote-style layout |

### RFID / NFC

| Tool | What it does |
|---|---|
| Card Reader | Reads a tag's UID and type |
| Card Clone | Copies supported writable tags |
| Dump | Reads sectors and blocks when the keys are known |
| Decode Access | Explains the access bits in a dump |
| Erase | Wipes supported writable tags |
| Jam Reader | Gets in the way of another reader |
| Tag Disrupt | Disruption flows for authorized physical tests |
| Disrupt Emulate | Disruption combined with emulation |

### GPS

| Tool | What it does |
|---|---|
| Wardriver | Logs position with the Wi-Fi and Bluetooth devices heard there, and can upload to WiGLE |
| Satellite Scanner | Satellites in view, signal strength and fix details |

### Device

| Tool | What it does |
|---|---|
| Serial Monitor | Shows serial traffic on the screen for debugging in the field |
| SD File Manager | Browses and manages files on the card |
| Touch Calibrate | Four-corner touchscreen calibration |

## Hardware

### VaultRF v1

This is the board the firmware is built for by default. It is the ESP32-DIV V2 hardware, unchanged: CiferTech's design. His schematics and parts lists are in [`Schematic/v1`](Schematic/v1); the Gerbers are in [ESP32-DIV](https://github.com/cifertech/ESP32-DIV), where they belong. A VaultRF board of my own is on the [to-do list](TODO.md). I call it v1 because it is the first board VaultRF supports, and the only one of the original boards I kept.

It is two boards that plug together.

| Main board | Shield |
|---|---|
| ESP32-S3 | 3x nRF24 modules (2.4 GHz) |
| 2.8" ILI9341 touchscreen | 1x CC1101 module (sub-GHz) |
| SD card slot | IR receiver and transmitter |
| 5 navigation buttons on a PCF8574 expander | Multiple antennas |
| IP5306 lithium charging and protection | |
| External antenna connector | |
| CP2102 USB serial for flashing | |
| WS2812 NeoPixels | |
| Buzzer (shares a pin with the battery divider, so it is optional) | |

### Other builds

These are the boards on my own bench. They get the same firmware with a different pin map.

| Target | Board | Notes |
|---|---|---|
| `capy_s3` | ESP32-S3 DevKitC-1 (N16R8), hand wired | 3x nRF24 and 1x CC1101 fitted at the same time. Wiring: [Capy/WIRING-S3.md](Capy/WIRING-S3.md) |
| `capy_esp32u` | ESP32-WROOM-32U DevKit, hand wired | Same radios on a classic ESP32. Wiring: [Capy/WIRING-ESP32U.md](Capy/WIRING-ESP32U.md) |
| `cyd` | 2.8" "Cheap Yellow Display" (ESP32-2432S028R, the one with two USB ports) | Touch only, no buttons, no battery sensing. This is what I test the interface on |

## Build and flash

You need [PlatformIO](https://platformio.org/install/cli). There are no prebuilt binaries yet; it builds from source in a couple of minutes.

```bash
git clone https://github.com/hey-its-brian/CapyVaultRF.git
```

```bash
cd VaultRF
```

Then build and flash the target for your board:

```bash
pio run -t upload
```

That one is the VaultRF v1 board, the default. For the others, name the target:

```bash
pio run -e capy_s3 -t upload
```

```bash
pio run -e capy_esp32u -t upload
```

```bash
pio run -e cyd -t upload
```

To watch the boot log:

```bash
pio device monitor
```

If the upload can't connect, hold BOOT, tap RESET, let go of BOOT and run it again. The libraries are pinned in `platformio.ini`, and it needs Arduino core 2.x (the build file takes care of that).

## SD card

Most tools work without a card. These want one:

| Path on the card | Used by |
|---|---|
| `/ducky` | BLE Rubber Ducky scripts. Examples are in [`ducky scripts`](ducky%20scripts) |
| `/config/wigle.txt` | Your WiGLE API name and token for wardrive uploads. Template: [`wigle.example.txt`](wigle.example.txt) |
| Captures and logs | Sub-GHz and IR profiles, ESB captures, PCAP files and wardrive logs are written by the tools that make them |

## Make it yours

The figure on the home screen and the boot splash are two 1-bit art slots: `figure` (64x96) and `splash` (150x150). Put your own images in `art/user/`, run the converter (it needs Pillow), and rebuild:

```bash
python3 tools/art2bitmap.py figure art/user/figure.png --thicken 9 --threshold 100
```

```bash
python3 tools/art2bitmap.py splash art/user/splash.png
```

The converter flattens the image onto white, scales it to fit, and draws the dark pixels. Your art is written to `ESP32-DIV/VaultArtUser.h`. That file and `art/user/` are ignored by git, so personal art stays on your machine. To go back to the capybara:

```bash
python3 tools/art2bitmap.py --reset figure
```

| Option | Effect |
|---|---|
| `--threshold N` | Gray levels below N are drawn (default 128) |
| `--thicken N` | Widens dark lines before scaling down. N is odd and 3 or more; 0 is off |
| `--invert` | For light art on a dark background. Transparent areas stay blank |
| `--dither` | Floyd-Steinberg dither. `--threshold` is ignored |
| `--builtin` | Writes the tracked `ESP32-DIV/VaultArt.h` instead. Only for regenerating the shipped art |
| `--reset SLOT` | Removes a slot from `VaultArtUser.h` |

Other things you might want to change:

- **Name and credits.** The `VAULT_*` defines in `ESP32-DIV/shared.h` set what the splash, the About page and the serial banner say. The same name is what the device calls itself over Bluetooth and Wi-Fi.
- **Loading animation and menu icon.** The cog turning around the capybara, and the small cog icon, are built from `art/original/splash.png` by `tools/make_gear_art.py`. They do not follow a personal splash image.
- **The pictures in this README.** `tools/make_readme_art.py` redraws them from the firmware's art and layout.

The shipped art is original, with sources in `art/original/`.

## Limits, read these

- **Only the CYD build has been run so far.** The VaultRF v1 and hand-wired targets compile from the same code, and the v1 target uses the board's original display and flash settings, but I have not flashed them with VaultRF yet. Treat the first flash as a test.
- **The firmware version still reads v1.7.2.** That is the ESP32-DIV release this is based on. "VaultRF v1" is the board, not the firmware.
- **2.4G and SUBG on the home screen are labels, not measurements.** The other four bars are live.
- **The clock forgets when the power goes.** There is no battery-backed clock chip on any of these boards, and no time sync yet.
- **No firmware update from the device.** ESP32-DIV's SD card updater is still in the source but its menu entry is switched off until VaultRF has images and an update path of its own. Flash over USB for now. See the [to-do list](TODO.md).
- **Tool screens are portrait only.** So is everything else, for now.
- **No battery or card-detect on some boards.** Boards without a battery divider show a full PWR bar and `PWR EXT`. Boards without a card-detect switch show `SD OK` or `SD --` depending on whether the card is mounted.
- **Scanlines don't cover everything.** Large-digit fonts, smooth fonts and direct image pushes are drawn without them. The menus use none of those.
- **2.4 GHz Wi-Fi only.** The ESP32 can't hear 5 GHz.

## What's in the repo

```
ESP32-DIV/      the firmware (the folder keeps its original name)
Libraries/      bundled TFT_eSPI and CC1101 libraries, and one display setup per board
Schematic/v1/   VaultRF v1 schematics and parts lists
Capy/           wiring guides and a hardware self-test for the hand-wired builds
art/            original art sources, and the pictures in this README
tools/          art converters and their tests
ducky scripts/  example scripts for BLE Rubber Ducky
Graphics/       source images for the small menu icons
```

File and macro names inside the firmware still say `ESP32DIV`. That is on purpose. I'm not hiding where this came from.

## License

MIT, the same as ESP32-DIV. CiferTech's copyright notice stays in [LICENSE](LICENSE), where it belongs.

## Credits

> "If I have seen further, it is by standing on the shoulders of giants."
> *Isaac Newton*

VaultRF is based on **ESP32-DIV** by **CiferTech**. Every radio tool in here, and the hardware design of the v1 board, is his work. I changed the interface, the art, the name and the build.

- ESP32-DIV: [github.com/cifertech/ESP32-DIV](https://github.com/cifertech/ESP32-DIV)
- ESP32-DIV wiki, with the full story and tutorials for each tool: [github.com/cifertech/ESP32-DIV/wiki](https://github.com/cifertech/ESP32-DIV/wiki)
- CiferTech: [github.com/cifertech](https://github.com/cifertech) and [cifertech.net](https://cifertech.net/)
- Support the original author: [patreon.com/cifertech](https://www.patreon.com/cifertech)

VaultRF is not affiliated with or endorsed by CiferTech. If you want the original firmware, with its own look, prebuilt binaries and web flasher, go to his repository. If something in VaultRF is broken, open an issue [here](https://github.com/hey-its-brian/CapyVaultRF/issues), not there.

VaultRF itself: [github.com/hey-its-brian/CapyVaultRF](https://github.com/hey-its-brian/CapyVaultRF), by [hey-its-brian](https://github.com/hey-its-brian).
