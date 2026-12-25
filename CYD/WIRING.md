# VaultRF on the CYD: adding the radios

The 2.8" "Cheap Yellow Display" (ESP32-2432S028R) runs VaultRF with its display, touch and SD slot as built. This guide adds one CC1101 and two nRF24L01 modules, with GPS as an option.

Firmware side of this table: [BoardCYD.h](../ESP32-DIV/BoardCYD.h).

> [!WARNING]
> Not run on hardware yet. The firmware builds with this map and the pin numbers below are the ones it uses, but no module has been wired to a CYD and tested with it. Treat the first power-up as a test, and add one module at a time.

## Where the pins come from

The CYD's connectors bring out three spare pins: GPIO 22 and 27 on CN1, GPIO 35 (and 22 again) on P3. Everything else here is a pin the board gives to a part VaultRF does not use. Those have no connector, so the wire goes on the ESP32 module's pad, or on the part itself if that is easier to reach.

| GPIO | The CYD uses it for | What changes |
|---|---|---|
| 4, 16, 17 | RGB LED: red, green, blue | The LED becomes an activity light (see below) |
| 26 | Speaker amplifier input | A fitted speaker would click. Leave the speaker socket empty. |
| 34 | Light sensor | Only used if you fit GPS |
| 18, 19, 23 | SD slot | Shared: the SD card keeps working |

**Do not use GPIO 25.** It is the touch chip's clock, and touch stops working if anything else is put on it.

### Module pads

Pad numbers are from the ESP32-WROOM-32 datasheet: with the antenna at the top and the metal can facing you, pads 1 to 14 run down the left side, 15 to 24 along the bottom, and 25 to 38 up the right side. Check the pad against the datasheet drawing before you solder: the pads are 1.27 mm apart and the neighbours matter.

| GPIO | Pad | Neighbours |
|---|---|---|
| 34 | 6 | 39 (touch) and 35 |
| 35 | 7 | 34 and 32 (touch) |
| 26 | 11 | 25 (touch clock) and 27 |
| 27 | 12 | 26 and 14 (display) |
| 4 | 26 | 0 (BOOT) and 16 |
| 16 | 27 | 4 and 17 |
| 17 | 28 | 16 and 5 (SD chip select) |
| 18 | 30 | 5 and 19 |
| 19 | 31 | 18 and an unused pad |
| 22 | 36 | TXD0 and 23 |
| 23 | 37 | 22 and GND |

GPIO 22, 27 and 35 are easier to take from CN1 and P3.

## Shared SPI bus

The SD card, the CC1101 and both nRF24s share one bus. Every module joins the same three wires. Keep them short.

| Signal | GPIO |
|---|---|
| SCK | 18 |
| MISO | 19 |
| MOSI | 23 |

## CC1101

| CC1101 pin | GPIO | Note |
|---|---|---|
| VCC | 3V3 | 3.3 V only |
| GND | GND | |
| SCK | 18 | Shared |
| MOSI (SI) | 23 | Shared |
| MISO (SO, GDO1) | 19 | Shared |
| CSN | 4 | LED red |
| GDO0 | 22 | Data into the radio. On CN1 and P3. |
| GDO2 | 35 | Data out of the radio. On P3. |

## nRF24 #1

| nRF24 pin | GPIO | Note |
|---|---|---|
| VCC | 3V3 | 3.3 V only |
| GND | GND | |
| SCK | 18 | Shared |
| MOSI | 23 | Shared |
| MISO | 19 | Shared |
| CE | 27 | On CN1 |
| CSN | 17 | LED blue |
| IRQ | not connected | |

## nRF24 #2

| nRF24 pin | GPIO | Note |
|---|---|---|
| VCC | 3V3 | 3.3 V only |
| GND | GND | |
| SCK | 18 | Shared |
| MOSI | 23 | Shared |
| MISO | 19 | Shared |
| CE | 26 | Speaker pin |
| CSN | 16 | LED green |
| IRQ | not connected | |

nRF24 #2 is the one Scanner, ESB and MouseJack use on this board, so give it your best antenna.

## GPS (optional)

| GPS pin | GPIO | Note |
|---|---|---|
| VCC | 3V3 or 5V | As the module needs |
| GND | GND | |
| TX | 34 | Receive only |
| RX | not connected | The firmware never writes to the GPS |

The light sensor stays on GPIO 34. A GPS module's output should override it. If the GPS data is unreliable in bright light, the sensor is the first thing to suspect.

## What the LED does now

The three chip-select lines sit on the LED pins. A chip select rests high, which is LED off, and goes low while the firmware talks to that chip. So the LED is dark at rest and flickers:

- red: CC1101
- blue: nRF24 #1
- green: nRF24 #2

## What this loadout leaves out

- **A third nRF24.** There are no pins for it. The firmware points "radio 3" at nRF24 #2, so every 2.4 GHz tool still runs, on two radios instead of three.
- **PN532 RFID/NFC.** There is no pin left for its chip select. The RFID tools open, find no PN532 and stop there.
- **IR.** No pins are left with the radios fitted. Opening an IR tool does no harm, but it will not receive or send anything.

## Power

Two nRF24s and a CC1101 are a lot for the CYD's 3.3 V regulator, most of all with PA+LNA nRF24 modules.

- Put a 10 uF to 100 uF capacitor across VCC and GND at each nRF24, as close to the module as you can.
- Better: feed the radios from their own 3.3 V regulator off the 5 V rail, with all grounds joined.
- Nothing here is 5 V tolerant except a GPS module's own supply pin.

## Build and flash

```bash
pio run -e cyd -t upload
```

## Bring-up order

Do it in stages so a fault points at one thing. After each stage, run **Tools > Radio Test** and tap TEST on the module you just added: it checks the module and each of its wires, and a failure names the pin to look at.

1. Flash first, with nothing added. Check that the display, touch and SD card (Tools > SD File Manager) still work.
2. Solder the three bus wires and the CC1101. Open Radios, the SUBG tab, Replay Attack, and press a 433 MHz remote next to it. The LED should flicker red when the tool starts.
   - "CC1101 not found": check MISO (GPIO 19), CSN (GPIO 4) and 3.3 V at the module.
   - Radio Test says "bad at 1 MHz" or "bad at 4 MHz": the chip is there but the bus only works slowly. Shorten the wires, redo the joints on SCK, MISO and MOSI, and give the module its own GND wire.
3. Go back to Tools > SD File Manager and check that the card still reads, and that touch still answers.
4. Add nRF24 #2 (CE 26, CSN 16) and open Radios, the 2.4G tab, Scanner.
5. Add nRF24 #1 (CE 27, CSN 17) and try a tool that uses more than one radio.

If the SD card stops working once a module is added, that module is not releasing MISO: check that its CSN wire reaches the right GPIO.
