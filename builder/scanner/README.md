# LTE cell scanner companion (`cell_scan.bin`)

Receive-only LTE cell scanner used by the **Lilygo T-Embed CC1101 + LTE Scanner
(dual boot)** target. It is flashed into the `ota_1` slot at `0x4C0000`
(`custom_16Mb_dual.csv`); Bruce's **LTE Scanner** menu switches to it and the
scanner clears the OTA selection on startup so the next reset returns to Bruce.

- **Source:** https://github.com/Nhscan/NoModem (fork of
  [jonathanmuller/NoModem](https://github.com/jonathanmuller/NoModem)),
  commit `f99d008`
- **License:** AGPL-3.0-or-later (same as Bruce)
- **Local changes in the fork:**
  - `apps/cell_scan/main/app_main.c`: clears the `otadata` partition on startup
    (returns to Bruce on reset; no-op on a plain standalone build)
  - `.github/workflows/release.yml`: quoted a step name so the YAML is valid
  - `apps/cell_scan/main/CMakeLists.txt`: requires `esp_partition` and
    `app_update`
- **How it was built:** GitHub Actions `release cell_scan` workflow
  (`espressif/idf:v6.1.1` container):
  `idf.py -B build set-target esp32s3 && idf.py -B build build`
- **SHA-256:** `03718961050f60649aa59c240571ab4b54f738dc37b45d830667a7c6359f7032`

## Updating

1. Push the change to `Nhscan/NoModem` (or upstream).
2. Run the `release cell_scan` workflow on `main` and download the `cell_scan`
   artifact.
3. Replace `cell_scan.bin` and update the hash above.
4. Confirm it is still ≤ `0x200000` bytes (slot 2 size).

The scanner is receive-only: there is no transmit code in this build. Its
console runs over the T-Embed's USB serial port (115200):
`scan [band | from to]`, `lock <MHz> [PCI]`, `xtal [clear]`, `selftest`,
`diag <MHz>`. While it runs the T-Embed screen is dark; reset/power-cycle to
return to Bruce.
