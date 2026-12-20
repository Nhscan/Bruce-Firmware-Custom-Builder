# Changelog — RF Tools fork

Changes made **in this fork** on top of stock Bruce. Upstream nightly changes
are not duplicated here; each sync appears as a merge commit (see
[`README.md`](README.md) for the current base).

Branches: `main` and `bruce-rf-custom` are kept identical.
Feature documentation: [`RF_TOOLS.md`](RF_TOOLS.md) · [`WEATHER_STATION.md`](WEATHER_STATION.md)
Target board: `lilygo-t-embed-cc1101` (LilyGO T-Embed CC1101).

## Releases

- **v1.1.0-rf-tools** (2026-12-19) - T-Embed CC1101 factory images: single-boot
  with all fork apps (RF Tools, IR Remotes, Smart Home) and dual-boot with the
  receive-only LTE cell scanner (full on-screen UI). Assets: single-boot
  factory, dual-boot factory, standalone scanner image.
- **v1.0.1-rf-tools** (2026-11-29) — display fixes (`tft_logger` numeric print,
  Weather Station serial TX timeout), screenshot tool + gallery, repo renamed to
  `bruce-firmware-RFtools`.
- **v1.0-rf-tools** (2026-11-28) — first tagged build: upstream `1603cf3c`
  plus all RF Tools work through `e73e38e5`. Assets: factory image (flash at
  `0x0`) and app-only image (flash at `0x10000`).

---

## 2026-12-06 — Custom builder foundation

### Added
- Build-time flags for the stock menus and fork apps in `include/app_flags.h`;
  the Main Menu, RF and IR menus honour them.
- `builder/apps.json` catalog with Core / Stock / Bruce fork groups, Base and
  Full presets, dependencies and locked Config.
- `builder/gen_boards.py` generates the board manifest for the UI (79 boards
  once `extends` chains are resolved).
- `builder/validate_build.py` validates board/app/dependency selections and
  emits PlatformIO `-D` flags.
- `.github/workflows/custom-builder.yml` builds the selected image on a Linux
  runner and uploads it as an artifact.
- Cloudflare Worker API (`builder/worker`) for allowlisted dispatch, quotas,
  Turnstile and artifact streaming, plus a static Pages UI (`builder/web`).
- `builder/check.py` plus the `Builder manifests` CI workflow catch catalog,
  preset, board and flag drift.
- The build workflow now publishes only the merged `Bruce-<env>.bin` factory
  image and refuses partial files; all user input reaches the shell via env
  vars.

### Notes
- Local base build (Config/WiFi/BLE/Files/JS/Clock only) is about 4.37 MB vs
  4.83 MB full on the T-Embed; more flags can be added per app.
- **Live:** https://bruce-firmware-builder.nhscan.workers.dev (API at
  `bruce-custom-builder.nhscan.workers.dev`). See `builder/DEPLOY.md`.
- No credentials are stored in the repo; the Worker keeps the GitHub token as
  a secret and the device config stays on the SD card.
- Verified on hardware: a Base image booted with only the six selected apps, and
  the Full image restored Smart Home and the other menus.
- `tools/screen_capture` now honours the documented `sleep` step (it previously
  only read `settle`, so captures came out empty).
- IR receive fixed on the T-Embed: the RX pin is configured before
  `enableIRIn()` (the old order detached the interrupt), the `ir rx` timer leak
  is gone, and `ir learn <seconds>` / `ir guide` were added for capturing codes.
- **RCA RPJ181** remote added with the real NECext codes (address `08 16`):
  power, source, menu, back, arrows, OK, volume, mute. The old RCA entry was a
  copy of the Insignia TV codes and never worked.
- Builder usage stats: D1 counters (`/api/event`), owner report
  (`/api/stats`, `/stats.html`), ASN logging and an optional `BLOCKED_ASNS`
  list. No raw IPs or cookies.
- Builder site: **LTE Scanner** banner and a pinned **Featured - LTE Scanner
  (dual boot)** board group make the T-Embed scanner target one click away;
  fixed the repo links (`Nhscan/Bruce-Firmware-Custom-Builder`). README now
  includes cropped real-device scanner photos (`docs/screenshots/lte-scanner-*.jpg`).
- Builder site: **Include LTE Scanner (dual boot)** checkbox on the Lilygo
  T-Embed CC1101 board switches to the dual-boot target; unsupported boards
  show it disabled with the reason (CYD/ESP32/C5 are not ESP32-S3 and lack the
  dual-slot flash layout; other S3 boards need a partition table and UI port).
- GitHub Actions storage: removed the ~1.4 GB PlatformIO cache from the
  build workflow, cut artifact retention to 1 day, and disabled the inherited
  per-board build workflows that had accumulated 8.35 GB of caches.
- Builder: **Connect board** reads the chip and flash size over Web Serial,
  greys out incompatible boards and blocks chip/flash mismatches.
- Builder: calibrated size model blocks selections larger than the board's app
  partition; `build.py` now fails (and deletes the image) when the app overflows
  a `factory` partition, which it previously only checked for `ota_0`.
- Builder: owner `ADMIN_TOKEN` bypass (Advanced panel) skips the daily quota for
  testing; manifests are bundled into the Worker so deploys match the catalog.
- Builder: PlatformIO `extends` chains are resolved, adding 25 boards
  (CYD family, Elecrow, Awok, T-Deck, C5 TFT variants) for 79 total.

---

## 2026-12-19 — Dual-boot T-Embed + LTE scanner target

### Added
- New builder target **Lilygo T-Embed CC1101 + LTE Scanner (dual boot)**
  (`lilygo-t-embed-cc1101-dual`): partitions `ota_0` at `0x10000` for Bruce and
  `ota_1` at `0x4C0000` for the scanner; the build merges `builder/scanner/cell_scan.bin`
  into the factory image with pure Python so it works on the Linux runner.
- Bruce menu **LTE Scanner**: sets `otadata` to slot 2 and reboots into the
  scanner. The scanner is receive-only (no LTE transmit code), clears `otadata`
  on startup, and reset/power-cycle returns to Bruce.
- On-screen UI for the T-Embed scanner (ST7789 via `esp_lcd`, 320x170; encoder
  GPIO 4/5 + press GPIO 0, side key GPIO 6) covering the full receive-only
  scanner feature set: cell list with SNR bars, scan progress, cell details
  (width, ports, PLMN/TAC/cell ID, barred, sync, crystal), custom 0.1 MHz range
  scan, lock-frequency editor with live meter and diagnose point, crystal
  calibration view (clear stored value), radio self-test, radio info and print
  last scan. The serial table/JSON is still printed on USB after every scan.
  Static screens; values repaint in place (an animated radar sweep was removed
  because it made the panel flash).
- Scanner fork: https://github.com/Nhscan/NoModem (AGPL-3.0; same license as
  Bruce). Source commit for the shipped image is recorded in
  `builder/scanner/README.md`; SHA-256 is in `builder/scanner/SHA256SUMS`.

### Verified
- Hardware: menu switch boots the scanner, `selftest` passes (30 cells,
  0 wrong, 0/10 phantoms), reset returns to Bruce, and the on-screen UI boots
  with the radio ready (`fbdfc09c...`, 383,984 bytes, 39 KB heap free after
  radio/PSS init).

---

## 2026-12-05 — Smart Home (Home Assistant)

### Added
- New top-level **Smart Home** menu.
- **Lights & Switches**: Home Assistant REST dashboard using the template API
  (compact response even on a busy install) with live state, toggle, and
  scene/script run. A tap updates the row optimistically; **Refresh** reloads.
- **Sensors / Stats**: sensor and binary-sensor list, filtered to real
  measurements (units present) and binary states so add-on version/text sensors
  are hidden. Selecting one opens a full-screen name/value/unit/entity view.
- **Lights & Switches** toggles update the row immediately; **Refresh** reloads
  from HA.
- **WiFi auto-connect**: uses the SSID/password in the config when present,
  otherwise opens Bruce's normal WiFi scan/connect menu.
- **Setup**: HA URL and long-lived token, WiFi SSID/password, MQTT host/user/pass
  (stored for the upcoming MQTT/connector phase).

### Security
- Credentials live only in `/BruceHA/config.json` on the SD card. Nothing is
  compiled into the firmware or committed to the repository.

### Changed
- Repository renamed to **Bruce-Firmware-Custom-Builder**.
- README gallery uses compact animated GIFs for Smart Home and IR Remotes.


---

## 2026-12-05 — IR Remotes

### Added
- **IR → Remotes**: on-screen remote with D-pad, OK/Back/Home/Menu, Power,
  Input, Mute and Vol/Ch rockers. 27 premade remotes are embedded from the
  Flipper IRDB (TVs + projectors), and **Load .ir from SD** opens any
  Flipper-format `.ir` file and maps its buttons into the same layout.
- Hold-to-repeat on every key: a tap sends a short burst, holding streams
  frames at ~110 ms. Volume/channel/arrows stream full frames; Power streams
  repeat-only bursts so it cannot toggle twice.
- RCA Projector and Generic Projector entries.

### Fixed
- Samsung Ch- uses `11` (the IRDB Samsung file had `Ch_next` and `Ch_prev` on
  the same code).
- IR presses no longer leave `SelPress` latched while the button is held, so a
  single press cannot fire several separate frames.

### Notes
- Premade data is generated from the Flipper IRDB (GPL-3.0; see
  `THIRD_PARTY.md`). The generated header is
  `src/modules/ir/ir_remote_data.h`.

---

## 2026-12-04 — TV-B-Gone USA + upstream sync `872679ce`

### Added
- **IR → TV-B-Gone → USA** sends the full universal TV power list (137 parsed +
  179 raw codes) instead of the old North America table: Samsung, LG, Sony,
  NEC/NECext, RC5/RC6, Kaseikyo, SIRC and raw captures. Each code is sent twice
  with a short gap; Back stops the run.
- Codes are derived from the Flipper IR TV library; attribution added to
  `THIRD_PARTY.md`.

### Changed
- TV-B-Gone menu is now **USA** / **Europe**. The redundant "Region NA" entry and
  the interim "Flipper list" label are gone; USA is the full list and Europe
  keeps the legacy EU table.
- Synced with upstream `dev` at `872679ce` (16 commits: e-paper boards, CYD
  colour fix, NRF24 pin fix, Ninebot Esc, KeeLoq serial load, touch/settings
  fixes, headless WebUI). Conflict-free; submodules updated.

### Verified
- USA mode turns off a Samsung TV (the Samsung power code is early in the list).

---

## 2026-11-29 — display fixes + real screenshots

### Fixed
- **Numbers on screen were broken.** `tft_logger` declares its own `print`
  overloads, which hide the Arduino `Print` ones. Without default `base` /
  `digits` arguments, `tft.print(rssi)` bound to `print(char)` and drew a single
  character (or nothing for 0). RSSI, edge counts and other single integers were
  affected. Added the Arduino defaults so the numeric overloads are selected.
- **Weather Station left the serial port non-blocking.**
  `Serial.setTxTimeoutMs(0)` was set on entry and never restored, so after
  visiting the app every later write could drop bytes when the TX ring filled
  (truncated `optionsJSON`, flaky CLI). It now applies only to the live loop and
  is restored to 100 ms on exit.

### Added
- `tools/screen_capture` — rebuilds the real UI from the TFT async-serial draw
  log and navigates menus by label; used for the screenshots.
- `docs/screenshots` — 13 captures: RF menu, RF Tools, Car Keys, listen,
  Weather Station, live weather, TPMS, relearn, Custom Remotes, Repeater,
  Frequency Analyzer, Radio Settings, SubGHZ.

### Changed
- Repository renamed `bruce-firmware-customRF` → `bruce-firmware-RFtools`
  (GitHub redirects the old URL). README download link updated.

---

## 2026-11-28 — `e73e38e5` — RSSI meter fix + Custom Remotes stability

### Fixed
- **RSSI meter looked maxed out in Repeater, Weather Station and the Frequency
  Analyzer.** The whole 122 px track was painted in `getColorVariation(priColor)`,
  so on bright themes the empty part looked filled. It now draws a
  background-colored track with a thin outline and fills only the real bar
  width. The numeric dBm value was already correct.
- **Custom Remotes could hang for a few seconds and drop back to the main
  menu** on a slow or crowded SD card. The list no longer opens and parses
  `remote.txt` for every folder; it lists folder names only, caps the scan at
  40 folders / 3 s, and yields to the watchdog on each entry.
- `remote.txt` reads are capped at 16 KB and 32 buttons, so a corrupt or
  oversized file can no longer exhaust the heap.
- Pending ESC/SEL presses are flushed after the scan, so a key event from
  opening the menu can no longer close it immediately.

### Verified
- One test remote listed in **52 ms** (heap 133 KB), run menu opened, a missing
  `.sub` showed an error and returned to the button list without a reset.
- Repeater live RSSI read **-82 dBm** with a partial bar.

---

## 2026-11-28 — `cb2669a8` — sync with upstream nightly `1603cf3c`

### Changed
- Merged upstream `dev` (`1603cf3c`, BLE/Wi-Fi low-RAM and DMA fixes).
  Conflict-free. `main` and `bruce-rf-custom` both point at the merge.
- Rebuilt and flashed: app **4,764,608 B**, factory **4,830,144 B**, app
  partition `0x4A0000`.

---

## 2026-11-28 — `f3063d51` — TPMS, Custom Remotes, rolling-code queue

### Added
- **RF Tools → TPMS**
  - Monitor: Schrader / Ford / Renault / Citroën / Toyota, 2-FSK or OOK,
    315 / 433.920 / 915 MHz; shows ID, pressure, temperature, flags, hits.
  - Relearn: wheel-by-wheel (FL/FR/RL/RR) capture → replay workflow with
    `/BruceRF/TPMS/relearn_log.txt`.
  - Bridge: re-transmit decoded TPMS frames.
- **RF Tools → Custom Remotes**
  - Learn a button live, or add an existing `.sub`; label buttons
    Lock/Unlock/Trunk/Panic/…
  - Run the remote from a button menu, transmitting each button's `.sub`.
  - Stored in `/BruceRF/Remotes/<name>/` (`remote.txt` + one `.sub` per button).
- **Car Keys → rolling queue**
  - Every capture offers **Add to rolling queue**; presses are stored per fob
    under `/BruceRF/CarKeys/Rolling/<Protocol>_<Serial>/q_NNN.key`
    (`.sub` too for Fiat, which has no encoder).
  - **Play next** sends the exact captured frame (no counter bump), deletes it
    and advances. Duplicate presses are ignored. **Delete next** / **Delete all**
    are available.
- `RF_TOOLS.md` sections for the three features above.

### Hardware limits (documented, not bugs)
- CC1101 cannot generate the 125 kHz LF activation signal, program an LF TPMS
  sensor, or write a car ECU over OBD.
- TPMS FSK replay is experimental and depends on the sensor family.
- Fiat rolling frames are replay-only (Hop is keyed).

---

## 2026-11-28 — `b22e31ea` — RF menu consolidation

### Changed
- All custom apps now live in one place: **RF → RF Tools**.
- Standalone **SubGHZ** app kept at the top level.
- **Weather Station** and **Repeater** removed from the top level (no duplicate
  entries); they are reachable only through **RF Tools**.
- Removed the old **RF Tools (Custom)** BruceJS menu entry.

---

## 2026-11-25 — `e9f3a491` / `cfa40827` — partition + capture buffer

### Changed
- `custom_16Mb.csv`: app `0x4A0000` (4.85 MB), SPIFFS `0xB40000`. Needed for the
  combined nightly + RF Tools/Weather image; stock app slot is 4.65 MB.
- Restored the **2048-symbol** RMT capture buffer (up from 256) for Weather
  Station, Car Keys and Repeater so long FSK/keyless frames are not truncated.

---

## 2026-11-25 — Weather Station hardening

### Added / Fixed
- AcuRite TXR family and LaCrosse TX141TH-Bv2 decoders, plus on-device
  **Decode .sub file**.
- Selectable **OOK270 / OOK650 / Manual** RX presets, applied in IDLE before RX.
- Fixed the serial-debug freeze in the live loop.
- Larger orange readings and live pulse diagnostics.
- Host-side simulators: single-file, live-chunk and per-RAW-line decode tests.

### Known issue
- Long AcuRite **Ook650** `.sub` files decode offline reliably but live replay
  is still inconsistent; short Ook270 captures work. Preset selector added to
  work around it.

---

## 2026-11-16 — `05c0806f` — RF Tools suite + Car Keys

### Added
- Native **RF Tools** menu: Car Keys, Capture (Read/RAW), Repeater, Bruteforce,
  Frequency Analyzer, Key Info, Rolling Codes, Add Manually, Signal Meter,
  Saved Signals, Radio Settings.
- Automotive decoders/encoders (Honda V1, Chrysler V0, Kia V1, Fiat V2),
  `.key` snapshots, `car_log.txt`, replay list, archive to `Keys/`.
- Host-side codec regression test (`tests/rft_codec`, all pass).

---

## 2026-11-12 — `1242bfd7` — native SubGHZ, Repeater, Weather Station

### Added
- Flipper-style **SubGHZ** app: Read / Read RAW, Saved, Add Manually,
  Frequency Analyzer, Radio Settings.
- **Repeater** with capture + auto/manual replay and live RSSI.
- **Weather Station** live decode (first set: AcuRite-606TX, Nexus, Prologue).
