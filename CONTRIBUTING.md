# Contributing to VaultRF

Thanks for taking a look. VaultRF is a personal fork of [ESP32-DIV](https://github.com/cifertech/ESP32-DIV), so the first question is where your change belongs.

- **The interface, the art, the names, the build setup, or the VaultRF v1, Capy and CYD targets:** that is this repository.
- **How a radio tool behaves, or a new radio tool:** that is CiferTech's work. Please take it [upstream](https://github.com/cifertech/ESP32-DIV) so everyone gets it.

## Reporting a bug

Open an [issue](https://github.com/hey-its-brian/CapyVaultRF/issues) with:

| | |
|---|---|
| Board | VaultRF v1, Capy S3, Capy ESP32U or CYD |
| Build | The commit you built from |
| What you did | The menu path, step by step |
| What happened | And what you expected instead |
| Serial log | `pio device monitor` output, if the device restarted or froze |

A photo of the screen helps a lot for anything visual.

## Sending a change

1. Fork the repository and make a branch.
2. Build every target, not only yours:

   ```bash
   pio run -e vaultrf_v1 -e capy_s3 -e capy_esp32u -e cyd
   ```

3. If you touched the art tools, run their tests:

   ```bash
   cd tools && python3 -m pytest -q
   ```

4. Flash it and try it on real hardware. Say which board you tested on in the pull request. A compile is not a test.
5. Keep the change small and say what it does and why.

## House rules

- Match the code around your change. Pin and board differences go in `shared.h` or the board headers, not in the tools.
- Colours come from the Vault palette (`V_*` in `VaultUI.h`) or the `ui*()` helpers. No new hard-coded colours.
- New art must be your own or clearly licensed for reuse. No game or film artwork.
- Do not commit personal art, API keys, captures or logs.
- Be decent to each other.
