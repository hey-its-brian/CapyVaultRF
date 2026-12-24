# VaultRF Capy build: wiring (ESP32-WROOM-32U)

Hand-wired build on an ESP32-WROOM-32U DevKit (30-pin or 38-pin).

- Fitted now: 2.8" or 3.2" ILI9341 SPI TFT with XPT2046 touch and SD slot, 3x nRF24L01, 1x CC1101
- Reserved for later: IR receiver + IR LED, GPS, PN532 RFID/NFC
- Control: touch only (on-screen nav bar). No physical buttons, no backlight dimming.

The ESP32-S3 version of this build is in [WIRING-S3.md](WIRING-S3.md).

Firmware side of this table: [BoardCapy.h](../ESP32-DIV/BoardCapy.h) and [User_Setup_capy.h](../Libraries/User_Setup_capy.h).

![Wiring diagram](wiring-esp32u.svg)

## Why this map

A board with plug-in shields can let the nRF24 and CC1101 share pins, because only one is fitted at a time. With all four radios fitted at once, every chip select needs its own GPIO. Adding the three expansion modules on top uses every usable pin on the module:

| | Available | Used |
|---|---|---|
| Output-capable GPIOs (2, 4, 5, 12 to 19, 21 to 23, 25 to 27, 32, 33) | 19 | 19 |
| Input-only GPIOs (34, 35, 36, 39) | 4 | 4 |

That is why the backlight is hard-wired on and there are no buttons: each would cost a pin that IR, GPS or RFID needs.

The round 1.28" display is not usable here: the UI is drawn for 240x320 and it has no touch layer.

## Two SPI buses

| Bus | SCK | MOSI | MISO | Devices |
|---|---|---|---|---|
| HSPI (display) | 14 | 13 | 39 | TFT, touch |
| VSPI (radios) | 18 | 23 | 19 | SD, nRF24 x3, CC1101, PN532 (later) |

Every device on a bus joins the same SCK, MOSI and MISO wire. Only the CS, CSN and CE lines are individual.

## Display module (14-pin header + 4-pin SD header)

| TFT module pin | Goes to | Note |
|---|---|---|
| VCC | 5V (VIN) | With jumper J1 open (factory default) the module regulates down to 3.3 V itself. If J1 is bridged, use 3V3 instead. |
| GND | GND | |
| CS | GPIO 15 | |
| RESET | EN | Resets with the ESP32, costs no GPIO |
| DC | GPIO 2 | The DevKit's blue LED flickers with it, which is harmless |
| SDI (MOSI) | GPIO 13 | |
| SCK | GPIO 14 | |
| LED | 3V3 | Backlight always on |
| SDO (MISO) | not connected | Must stay off the bus so only the touch chip drives MISO |
| T_CLK | GPIO 14 | Same wire as SCK |
| T_CS | GPIO 33 | |
| T_DIN | GPIO 13 | Same wire as SDI |
| T_DO | GPIO 39 (VN) | |
| T_IRQ | not connected | |
| SD_CS | GPIO 5 | |
| SD_MOSI | GPIO 23 | Radio bus |
| SD_MISO | GPIO 19 | Radio bus |
| SD_SCK | GPIO 18 | Radio bus |

## Radios (VSPI)

Shared lines for all four modules: SCK to GPIO 18, MOSI to GPIO 23, MISO to GPIO 19, VCC to 3.3 V, GND to GND.

| Module | Pin | ESP32 |
|---|---|---|
| nRF24 #1 | CE | GPIO 16 |
| nRF24 #1 | CSN | GPIO 17 |
| nRF24 #2 | CE | GPIO 4 |
| nRF24 #2 | CSN | GPIO 25 |
| nRF24 #3 | CE | GPIO 21 |
| nRF24 #3 | CSN | GPIO 22 |
| CC1101 | CSN | GPIO 27 |
| CC1101 | GDO0 | GPIO 26 |
| CC1101 | GDO2 | GPIO 34 |
| CC1101 | MISO (GDO1 / SO) | GPIO 19, the shared MISO |

The nRF24 IRQ pins stay unconnected. nRF24 #3 is the one the scanner, ESB and MouseJack tools use on their own, so give it your best antenna.

## Reserved for expansion

Nothing to wire today. The firmware already points at these pins, so each module works as soon as it is connected.

| Module | Signal | ESP32 | Note |
|---|---|---|---|
| IR receiver (VS1838B, TSOP38238) | OUT | GPIO 35 | Input-only pin with no internal pull-up. These receivers have their own, so nothing extra is needed. |
| IR LED | drive | GPIO 12 | Through an NPN or N-MOSFET stage: GPIO 12, 1 k resistor, transistor base. See the warning below. |
| GPS (NEO-6M and similar) | module TX | GPIO 36 (VP) | Receive only. The firmware never writes to the GPS, so the module's RX pin stays unconnected. |
| PN532 (SPI mode) | SS | GPIO 32 | SCK, MOSI, MISO join the radio bus (18, 23, 19). Set the PN532 board's mode switches to SPI. |

> [!WARNING]
> GPIO 12 is a boot strap pin. If it is HIGH while the ESP32 resets, the chip selects the wrong flash voltage and will not boot. A transistor base or a bare LED to GND keeps it low, which is fine. Never connect it to anything with a pull-up.

## Power

Three nRF24s, a CC1101 and the backlight can draw more than the DevKit's small 3.3 V regulator likes, most of all with PA+LNA nRF24 modules (about 115 mA each when transmitting).

- Best: feed the radios from their own 3.3 V regulator (AMS1117-3.3 or similar) off the 5V pin, with all grounds joined.
- Either way: put a 10 uF to 100 uF capacitor across VCC and GND at each nRF24, as close to the module as you can. Most "nRF24 does nothing" faults are this.
- The firmware disables the brown-out detector on this chip, so a sagging supply shows up as random resets or dead radios, not as a clean error.

## Boot strap pins used

| GPIO | Used for | Why it is safe |
|---|---|---|
| 2 | TFT DC | An input on the TFT, so it floats low at reset |
| 5 | SD_CS | Wants HIGH at reset, and SD chip selects are pulled up |
| 12 | IR LED driver (reserved) | See the warning above |
| 15 | TFT CS | Internal pull-up at reset, only affects boot log output |

GPIO 0 (BOOT button), GPIO 1 and 3 (USB serial) are left alone so flashing always works.

## Build and flash

```bash
pio run -e capy_esp32u -t upload
```

```bash
pio device monitor
```

## Self-test firmware

When something does not work, flash the self-test first. It checks every wire the ESP32 drives (shorts, joined wires, modules with no supply voltage), the touch chip, each nRF24 (SPI, then a radio-to-radio link that proves the CE wires and antennas), the CC1101 (SPI, oscillator, both GDO wires) and the SD card. The report is shown on the screen and printed over serial, and repeats every 6 seconds so you can move a wire and watch the line change.

```bash
cd Capy/selftest
```

```bash
pio run -e esp32u -t upload
```

```bash
pio device monitor
```

The wiring scan runs once at power-up, so press EN after changing power wiring. Flashing the self-test replaces the main firmware: flash that again from the repo root when everything passes.

A module you have not fitted yet shows FAIL ("no answer" for an nRF24, normally "no sign of life" for the CC1101), and with none of the four radios fitted the serial report adds a hint about their power supply. That is what an empty position looks like, so judge only the rows for what is wired at this stage.

The live TOUCH line is for checking that the panel answers, not for calibration: its X runs the opposite way from the firmware's (firmware X is 4095 minus the X shown here). Tools > Touch Calibrate stores its own result, so there are no numbers to carry over.

## Bring-up order

Do it in stages so a fault points at one thing.

1. ESP32 + display only. Expect the boot animation, then the home screen with its six tabs.
   - Garbled, mirrored or wrong colours: the panel is an ST7789, not an ILI9341. Switch the driver lines at the top of `User_Setup_capy.h`.
   - White screen: check DC (GPIO 2), CS (GPIO 15) and that RESET really reaches EN.
2. Touch. Tap a tab. If taps land in the wrong place, open Tools > Touch Calibrate and press each of the four targets in turn, lifting the finger after each one. A tap too quick to be read leaves the target where it is. If the tool ends with "Calibration failed", nothing was saved: run it again. The result is stored in the ESP32's flash and survives reboots.
   - Pointer mirrored so badly that you cannot reach Tools: swap `TOUCH_X_MIN` with `TOUCH_X_MAX` (or the Y pair) in `BoardCapy.h` and reflash.
   - A calibration that is off (taps landed away from the targets): the tool refuses a result no working panel could give, but one that is only off is saved, overrides `BoardCapy.h` on every boot and survives a reflash. If touch can still reach Tools, run Touch Calibrate again. If not, run `pio run -e capy_esp32u -t erase`, then upload again. Unplug any other ESP32 board first: PlatformIO picks the port by itself, and the erase goes to whichever board it finds.
   - No touch response at all: check T_DO on GPIO 39 and T_CS on GPIO 33, and that TFT SDO is not connected.
3. SD card. Insert a FAT32 card and open Tools > SD File Manager.
4. CC1101. Open Radios, the SUBG tab, Replay Attack, and press a 433 MHz remote next to it.
   - "CC1101 not found" on a SUBG tool: the CC1101 is not answering. Check MISO (GPIO 19), CSN (GPIO 27) and 3.3 V at the module. A screen that freezes while a SUBG tool is running means the chip stopped answering mid-use: press the reset button (EN) and check the same wires.
5. nRF24s. Open Radios, the 2.4G tab, Scanner (uses nRF24 #3), then a tool that uses all three.

If an nRF24 or the CC1101 stops the SD card from working, one module is not releasing MISO: check that every CSN line reaches its own GPIO.
