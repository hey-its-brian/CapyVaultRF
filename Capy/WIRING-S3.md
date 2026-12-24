# VaultRF Capy build: wiring (ESP32-S3 N16R8)

Hand-wired build on an ESP32-S3-DevKitC-1 style board with an N16R8 module and two USB-C ports.

- Fitted now: 2.8" or 3.2" ILI9341 SPI TFT with XPT2046 touch and SD slot, 3x nRF24L01, 1x CC1101
- Optional: 5 navigation buttons, wired straight to GPIOs
- Reserved for later: IR receiver + IR LED, GPS, PN532 RFID/NFC
- Control: touch (on-screen nav bar), with the buttons as a second way in

Firmware side of this table: [BoardCapyS3.h](../ESP32-DIV/BoardCapyS3.h) and [User_Setup_capy_s3.h](../Libraries/User_Setup_capy_s3.h).

The ESP32-WROOM-32U version of this build is in [WIRING-ESP32U.md](WIRING-ESP32U.md).

![Wiring diagram](wiring-s3.svg)

> [!WARNING]
> Clone boards do not all use the same pin order. Wire by the GPIO number printed next to each pin, not by its position in the diagram.

## Why not the VaultRF v1 board map

- The VaultRF v1 board puts the display on GPIO 35, 36 and 37. An N16R8 module uses those three internally for its PSRAM, so they are not available.
- Several of its pins double up: IR shares pins with nRF24 #3, and GPS and RFID both land on the CC1101 chip select. That is fine on that PCB with its plug-in shield, but not when everything is fitted at once.

This map keeps the VaultRF v1 pins that have no conflict (SD, the radio bus, nRF24 #1, most of the CC1101, the display's CS and DC) and moves the rest.

| | Available | Used |
|---|---|---|
| Ordinary GPIOs | 24 | 24 |
| Boot strap and LED pins (3, 45, 46, 48) | 4 | 4, all for buttons |

Left alone on purpose: GPIO 0 (BOOT button), 19 and 20 (native USB port), 43 and 44 (UART USB port), 35 to 37 (PSRAM).

The backlight is wired straight to 3V3, so the brightness setting has no effect.

## Two SPI buses

| Bus | SCK | MOSI | MISO | Devices |
|---|---|---|---|---|
| HSPI (display) | 40 | 41 | 42 | TFT, touch |
| FSPI (radios) | 12 | 11 | 13 | SD, nRF24 x3, CC1101, PN532 (later) |

Every device on a bus joins the same SCK, MOSI and MISO wire. Only the CS, CSN and CE lines are individual.

## Display module (14-pin header + 4-pin SD header)

| TFT module pin | Goes to | Note |
|---|---|---|
| VCC | 5V | With jumper J1 open (factory default) the module regulates down to 3.3 V itself. If J1 is bridged, use 3V3 instead. |
| GND | GND | |
| CS | GPIO 17 | |
| RESET | RST | Resets with the ESP32, costs no GPIO |
| DC | GPIO 16 | |
| SDI (MOSI) | GPIO 41 | |
| SCK | GPIO 40 | |
| LED | 3V3 | Backlight always on |
| SDO (MISO) | not connected | Must stay off the bus so only the touch chip drives MISO |
| T_CLK | GPIO 40 | Same wire as SCK |
| T_CS | GPIO 18 | |
| T_DIN | GPIO 41 | Same wire as SDI |
| T_DO | GPIO 42 | |
| T_IRQ | not connected | |
| SD_CS | GPIO 10 | |
| SD_MOSI | GPIO 11 | Radio bus |
| SD_MISO | GPIO 13 | Radio bus |
| SD_SCK | GPIO 12 | Radio bus |

## Radios (FSPI)

Shared lines for all four modules: SCK to GPIO 12, MOSI to GPIO 11, MISO to GPIO 13, VCC to 3.3 V, GND to GND.

| Module | Pin | ESP32-S3 |
|---|---|---|
| nRF24 #1 | CE | GPIO 15 |
| nRF24 #1 | CSN | GPIO 4 |
| nRF24 #2 | CE | GPIO 47 |
| nRF24 #2 | CSN | GPIO 21 |
| nRF24 #3 | CE | GPIO 14 |
| nRF24 #3 | CSN | GPIO 9 |
| CC1101 | CSN | GPIO 5 |
| CC1101 | GDO0 | GPIO 6 |
| CC1101 | GDO2 | GPIO 7 |
| CC1101 | MISO (GDO1 / SO) | GPIO 13, the shared MISO |

The nRF24 IRQ pins stay unconnected. nRF24 #3 is the one the scanner, ESB and MouseJack tools use on their own, so give it your best antenna.

## Buttons (optional)

Each button connects its GPIO to GND. No resistors: the firmware turns on the internal pull-ups, and a button that is not wired simply reads as not pressed.

| Button | GPIO |
|---|---|
| SELECT | 8 |
| UP | 3 |
| DOWN | 46 |
| LEFT | 45 |
| RIGHT | 48 |

GPIO 3, 45 and 46 are boot strap pins, and GPIO 48 carries the onboard RGB LED's data line on most of these boards (the DevKitC-1 v1.0 layout and most clones). They are safe for buttons because a button can only pull its pin low, which is the level the straps want at reset. Do not reuse these four pins for anything that could hold them high.

Boards that follow the DevKitC-1 v1.1 layout have the LED on GPIO 38 instead, the pin reserved below for the IR receiver. The firmware never drives the LED, so both layouts work; on a GPIO 38 board the LED may flicker once an IR receiver is fitted.

## Reserved for expansion

Nothing to wire today. The firmware already points at these pins, so each module works as soon as it is connected.

| Module | Signal | ESP32-S3 | Note |
|---|---|---|---|
| IR receiver (VS1838B, TSOP38238) | OUT | GPIO 38 | |
| IR LED | drive | GPIO 39 | Through an NPN or N-MOSFET stage: GPIO 39, 1 k resistor, transistor base |
| GPS (NEO-6M and similar) | module TX | GPIO 2 | Receive only. The firmware never writes to the GPS, so the module's RX pin stays unconnected. |
| PN532 (SPI mode) | SS | GPIO 1 | SCK, MOSI, MISO join the radio bus (12, 11, 13). Set the PN532 board's mode switches to SPI. |

## Power

Three nRF24s, a CC1101 and the backlight can draw more than the board's 3.3 V regulator likes, most of all with PA+LNA nRF24 modules (about 115 mA each when transmitting).

- Best: feed the radios from their own 3.3 V regulator (AMS1117-3.3 or similar) off the 5V pin, with all grounds joined.
- Either way: put a 10 uF to 100 uF capacitor across VCC and GND at each nRF24, as close to the module as you can. Most "nRF24 does nothing" faults are this.
- Some clone boards only pass USB power to the 5V pin after a solder jumper (often marked IN-OUT) is bridged. If the 5V pin reads 0 V with USB plugged in, that is why.

## Build and flash

Plug into the USB-C port marked UART or COM (the one behind the USB-serial chip), not the one marked USB. Connect only that cable while you flash and monitor: with both ports plugged in, PlatformIO picks the USB one, the upload still succeeds, and the monitor then shows none of the firmware's own log (the chip's boot lines and the odd library error can still appear there).

```bash
pio run -e capy_s3 -t upload
```

```bash
pio device monitor
```

If the upload cannot connect, hold BOOT, tap RST, release BOOT, and run it again.

To keep both cables in, find the UART port's name and pass it to both commands in place of `PORT`. In the list, the port to avoid is the one with ID `303A:1001`.

```bash
pio device list
```

```bash
pio run -e capy_s3 -t upload --upload-port PORT
```

```bash
pio device monitor --port PORT
```

## Self-test firmware

When something does not work, flash the self-test first. It checks every wire the ESP32 drives (shorts, joined wires, modules with no supply voltage), the touch chip, each nRF24 (SPI, then a radio-to-radio link that proves the CE wires and antennas), the CC1101 (SPI, oscillator, both GDO wires) and the SD card. The report is shown on the screen and printed over serial, and repeats every 6 seconds so you can move a wire and watch the line change.

```bash
cd Capy/selftest
```

```bash
pio run -t upload
```

```bash
pio device monitor
```

The wiring scan runs once at power-up, so press RST after changing power wiring. Flashing the self-test replaces the main firmware: flash that again from the repo root when everything passes.

A module you have not fitted yet shows FAIL ("no answer" for an nRF24, "no sign of life" for the CC1101), and with none of the four radios fitted the serial report adds a hint about their power supply. That is what an empty position looks like, so judge only the rows for what is wired at this stage.

The live TOUCH line is for checking that the panel answers, not for calibration: its X runs the opposite way from the firmware's (firmware X is 4095 minus the X shown here). Tools > Touch Calibrate stores its own result, so there are no numbers to carry over.

## Bring-up order

Do it in stages so a fault points at one thing.

1. ESP32-S3 + display only. Expect the boot animation, then the home screen with its six tabs.
   - Garbled, mirrored or wrong colours: the panel is an ST7789, not an ILI9341. Switch the driver lines at the top of `User_Setup_capy_s3.h`.
   - White screen: check DC (GPIO 16), CS (GPIO 17) and that RESET really reaches RST.
2. Touch. Tap a tab. If taps land in the wrong place, open Tools > Touch Calibrate and press each of the four targets in turn, lifting the finger after each one. A tap too quick to be read leaves the target where it is. If the tool ends with "Calibration failed", nothing was saved: run it again. The result is stored in the ESP32's flash and survives reboots, with or without an SD card.
   - Pointer mirrored so badly that you cannot reach Tools: use the buttons to get there, or swap `TOUCH_X_MIN` with `TOUCH_X_MAX` (or the Y pair) in `BoardCapyS3.h` and reflash. Leave the SD card out for that: a card that has been used in the device can hold a copy of the old values, and the copy wins at boot.
   - A calibration that is off (taps landed away from the targets): the tool refuses a result no working panel could give, but one that is only off is saved, overrides `BoardCapyS3.h` on every boot and survives a reflash. Run Tools > Touch Calibrate again, with the buttons if touch cannot reach it (light the TOOLS tab, SELECT, DOWN once, SELECT). Have the SD card in if you use one, so the copy on the card in `/config/settings.json` is replaced too. With no buttons fitted, delete `/config/settings.json` from the SD card on a computer, then run `pio run -e capy_s3 -t erase` and upload again. Unplug any other ESP32 board first: PlatformIO picks the port by itself, and the erase goes to whichever board it finds.
   - No touch response at all: check T_DO on GPIO 42 and T_CS on GPIO 18, and that TFT SDO is not connected.
3. Buttons, if fitted. UP, DOWN, LEFT and RIGHT move the lit tab on the home screen, and SELECT opens it.
4. SD card. Insert a FAT32 card and open Tools > SD File Manager.
5. CC1101. Open Radios, the SUBG tab, Replay Attack, and press a 433 MHz remote next to it.
   - "CC1101 not found" on a SUBG tool: the CC1101 is not answering. Check MISO (GPIO 13), CSN (GPIO 5) and 3.3 V at the module. A screen that freezes while a SUBG tool is running means the chip stopped answering mid-use: press RST and check the same wires.
6. nRF24s. Open Radios, the 2.4G tab, Scanner (uses nRF24 #3), then a tool that uses all three.

If an nRF24 or the CC1101 stops the SD card from working, one module is not releasing MISO: check that every CSN line reaches its own GPIO.
