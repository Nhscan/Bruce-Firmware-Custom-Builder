# LTE cell scanner companion (`cell_scan.bin`)

Receive-only LTE cell scanner used by the **Lilygo T-Embed CC1101 + LTE Scanner
(dual boot)** target. It is flashed into the `ota_1` slot at `0x4C0000`
(`custom_16Mb_dual.csv`); Bruce's **LTE Scanner** menu switches to it and the
scanner clears the OTA selection on startup so the next reset returns to Bruce.

- **Source:** https://github.com/Nhscan/NoModem (fork of
  [jonathanmuller/NoModem](https://github.com/jonathanmuller/NoModem)),
  commit `70d08c5` (includes the on-screen T-Embed UI)
- **License:** AGPL-3.0-or-later (same as Bruce)
- **Local changes in the fork:**
  - `apps/cell_scan/main/app_main.c`: clears the `otadata` partition on startup
    (returns to Bruce on reset; no-op on a plain standalone build); scan task
    serves a request queue instead of the serial shell
  - `apps/cell_scan/main/ui.c`, `ui_gfx.c`, `ui_font.h`, `ui.h`: on-screen UI for
    the T-Embed CC1101 (ST7789 via esp_lcd, 320x170, encoder GPIO 4/5, press
    GPIO 0, side key GPIO 6): cell list, scan progress, per-cell details
    (width, ports, PLMN/TAC/cell ID, barred, sync, crystal), custom 0.1 MHz
    range editor, lock-frequency editor with live meter / diagnose point,
    crystal calibration view (clear stored value), radio self-test, radio info
    (heap, reset, firmware, crystal) and print last scan. Static screens; scan
    progress and meter values are painted in place (no full-frame animation,
    which caused the panel to flash)
  - `apps/cell_scan/main/app_main.c`: the serial table + JSON (`scan_print`) is
    still printed on USB after every scan/diag; radio/PSS buffers are allocated
    before the UI task starts (the LCD driver's allocations otherwise starved
    `scan_init()` on internal RAM)
  - `.github/workflows/release.yml`: quoted a step name so the YAML is valid
  - `apps/cell_scan/main/CMakeLists.txt`: requires `esp_partition`,
    `app_update`, `esp_lcd`, `esp_driver_spi`, `esp_driver_gpio`
- **How it was built:** GitHub Actions `release cell_scan` workflow
  (`espressif/idf:v6.1.1` container):
  `idf.py -B build set-target esp32s3 && idf.py -B build build`
- **SHA-256:** `fbdfc09c72ce07794fef9476452b7b40cdaa94984875e1f5cdff84ad0a11da57`

## Updating

1. Push the change to `Nhscan/NoModem` (or upstream).
2. Run the `release cell_scan` workflow on `main` and download the `cell_scan`
   artifact.
3. Replace `cell_scan.bin` and update the hash above.
4. Confirm it is still ≤ `0x200000` bytes (slot 2 size).

The scanner is receive-only: there is no transmit code in this build. It is
driven from the T-Embed screen and encoder:

- turn: scroll cells / move in the menu / change the selected digit
- press knob: open the menu, select, advance the digit cursor
- side key: stop a scan, repeat the last scan, or go back

Menu: Cell Details, Scan Band 1/3/7, Scan All FDD Bands, Scan Custom Range,
Signal Meter (selected cell), Lock Frequency, Crystal Calibration, Radio
Self-Test, Diagnose Point (verbose USB log), Radio Info, Print Last Scan,
Exit to Bruce. Transmit/connect code is not included in this build.

Reset/power-cycle returns to Bruce. Debug logs still go to USB serial (115200).
