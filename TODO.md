# VaultRF to-do

Things I want in VaultRF that are not built yet. Roughly in the order I expect
to get to them, not a promise.

## Next up

- [ ] **Landscape layout.** A 320x240 layout modelled on the Pip-Boy 3000:
      title and stats along the top, list on the left, figure and description
      on the right, section tabs along the bottom.
- [ ] **Rotary encoder input.** Turn to scroll, press to select, in place of
      the five buttons. The on-screen button bar stays as an option for boards
      that only have touch, and touch keeps working either way.
- [ ] **Pip-Boy mode for the NM-RF-HAT.** One setting that switches to
      landscape, turns on the encoder, and puts an OK prompt in front of each
      radio menu telling you which hat switch to set first.

## Later

- [ ] **Firmware update path.** Implement OTA and SD card firmware updates for
      VaultRF builds. The SD update code from ESP32-DIV is still in the source,
      but the menu entry is hidden until there is a VaultRF image to feed it.
- [ ] **Web flasher.** Add a browser-based flasher so a board can be set up
      without installing PlatformIO.
- [ ] **Clock sync.** Set the clock from GPS or NTP so it does not need
      setting by hand after every power-up.
- [ ] **UART communication.** Talk to another device over a serial link, so
      VaultRF can be driven from, or report to, a host.
- [ ] **VaultRF PCB.** Build a VaultRF version of the PCB. The ESP32-DIV V2
      Gerbers this firmware targets today are CiferTech's and live in
      [ESP32-DIV](https://github.com/cifertech/ESP32-DIV).

## Known rough edges

- [ ] Open Wi-Fi networks look like the selected row in the scanner list.
- [ ] Wardriver WAIT and FIX pills are both green.
- [ ] Settings "Save" gives no visible press feedback.
- [ ] The boot log scrolls in two rows.
- [ ] The 2.4G and SUBG bars on the home screen are fixed labels.
