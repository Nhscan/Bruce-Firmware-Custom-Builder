# Bruce Custom Firmware Builder

A web-based custom firmware builder for this fork. Users pick a board, a preset
(Base / Full) or individual apps, and the site builds that exact firmware in
GitHub Actions and flashes it from the browser over Web Serial.

```
builder/web (Cloudflare Pages)
      │  POST /api/build
      ▼
builder/worker (Cloudflare Worker)  ← holds the GitHub token
      │  workflow_dispatch
      ▼
.github/workflows/custom-builder.yml
      │  pio run -e <board> -D<app flags>
      ▼
firmware-<request>.zip  →  Worker streams it  →  browser unzips  →  Web Serial
```

## Why a build service?

Bruce's native apps are compiled into one image. There is no app partition or
loader, so “pick apps” means “compile a firmware with those features”. The
browser cannot compile ESP32 firmware; GitHub Actions does it, and Cloudflare
only authenticates, validates, rate-limits and proxies.

## Contents

| Path | Purpose |
|---|---|
| `apps.json` | Catalog: app IDs, display labels, groups, compile flags, dependencies, Base/Full presets |
| `boards.json` | Generated PlatformIO env manifest used by the UI and Worker |
| `gen_boards.py` | Regenerates `boards.json` and copies the catalog into `web/` |
| `check.py` | Consistency checks for the catalog, presets, boards and `app_flags.h` |
| `validate_build.py` | Server-side validation and `-D` flag generation |
| `.github/workflows/custom-builder.yml` | Builds and uploads the firmware artifact |
| `worker/` | Cloudflare Worker API (dispatch, poll, quota, artifact stream) |
| `web/` | Static UI (Cloudflare Pages) |

## Presets

- **Base (recommended)** — Config, WiFi, BLE, Files, JS interpreter, Clock.
  No RF/IR/NRF24/LoRa/FM/GPS/RFID/Others/Wire Tools and no fork apps.
- **Full** — everything, like the fork release.
- **Custom** — any mix; dependencies are enforced (`rf_tools` → `rf`,
  `ir_remotes` → `ir`, `smart_home` → `wifi`). Config is always included.

![Base main menu](../docs/screenshots/base-menu.png)

Base on a T-Embed CC1101: Config, WiFi, BLE, Files, JS interpreter and Clock
only — no RF/IR/NRF24/LoRa/FM/GPS/RFID/Others/Wire Tools and no fork apps.

## Dual-boot T-Embed target

`Lilygo T-Embed CC1101 + LTE Scanner (dual boot)` (`lilygo-t-embed-cc1101-dual`;
pinned at the top of the site's Board list under **Featured - LTE Scanner
(dual boot)**, and the **LTE Scanner** banner selects it in one click) builds
Bruce with `custom_16Mb_dual.csv`: `ota_0` Bruce at `0x10000`, `otadata`
at `0x4B0000`, `ota_1` at `0x4C0000` (2 MB) for the receive-only NoModem cell
scanner, SPIFFS 9.2 MB. The workflow merges `builder/scanner/cell_scan.bin`
into the factory image at `0x4C0000`, so ESP Web Tools flashes everything in one
go. In Bruce, **LTE Scanner** switches the boot slot and reboots; the scanner
clears the OTA selection on startup so the next reset returns to Bruce.

On the site, selecting **Lilygo T-Embed CC1101** shows an **Include LTE Scanner
(dual boot)** checkbox; ticking it switches to the dual-boot target (and
unticking returns to the single-boot T-Embed). Other boards show the checkbox
disabled with the reason:

- **CYD / ESP32 classic / ESP32-C5 etc.:** not supported. NoModem's radio code
  is ESP32-S3 only (it repurposes the S3 Wi-Fi PHY as an SDR), and the 4 MB
  CYD boards cannot hold two app slots anyway.
- **Other ESP32-S3 boards:** the scanner core can run on other S3 chips, but a
  dual-boot build needs a board-specific dual-slot partition table plus a
  scanner UI adapted to that board's display/buttons (and enough flash; 16 MB
  S3 boards are the realistic candidates). Until that is ported, only the
  T-Embed CC1101 target is offered.

See [`scanner/README.md`](scanner/README.md) for the scanner's source, commit,
license and hash.

## Local development

```powershell
# regenerate the board/catalog manifests
python builder\gen_boards.py

# check catalog/board/flag consistency (also runs in CI on builder changes)
python builder\check.py

# validate a selection (prints the -D flags)
$env:BOARD="lilygo-t-embed-cc1101"
$env:APPS="config,wifi,ble,files,scripts,clock"
python builder\validate_build.py

# build locally with the same flags PlatformIO will receive
$env:PLATFORMIO_BUILD_FLAGS = "<flags from above>"
pio run -e $env:BOARD
```

Worker local preview:

```powershell
cd builder\worker
npx wrangler dev
```

Web preview (needs `apps.json` + `boards.json` next to `index.html`; `gen_boards.py`
copies both):

```powershell
cd builder\web
python -m http.server 8080
```

## Output image

The workflow publishes the **merged factory image** produced by `build.py`
(`Bruce-<env>.bin`: bootloader + partition table + application), renamed to
`firmware.bin` inside the artifact. ESP Web Tools flashes it at offset `0`.

- The workflow refuses to publish anything smaller than 1 MB or anything other
  than the merged image, so an app-only `.bin` can never be flashed at `0x0`.
- Flashing a merged image writes the partition table too. If the selection uses
  a different partition layout (for example the enlarged T-Embed app partition),
  internal LittleFS is recreated once on first boot.

## Deployment

Live:

- site: `https://bruce-firmware-builder.nhscan.workers.dev`
- API: `https://bruce-custom-builder.nhscan.workers.dev`

Both run on Cloudflare Workers: `builder/worker` is the API,
`builder/site.wrangler.jsonc` deploys `builder/web` as an assets-only Worker.
Step-by-step instructions and troubleshooting: [`DEPLOY.md`](DEPLOY.md).

Open the site in desktop Chrome/Edge; Web Serial requires HTTPS.

## Abuse controls

- Per-IP 3 builds/day, global 100 builds/day (KV, UTC day keys).
- Allowlisted boards, apps, branches (`main`, `bruce-rf-custom`); no arbitrary flags/refs.
- Config is locked; dependencies are validated in both the Worker and workflow.
- Turnstile optional but recommended.
- Artifact ZIPs are proxied with the GitHub token; the token never reaches the
  browser.
- GitHub Actions is free for public repos, but keep the quotas in place so the
  repo stays within fair use.

## Adding an app

1. Add a `BRUCE_APP_*` flag in `include/app_flags.h` (default `1`).
2. Guard its menu entry/registration with `#if`.
3. Add it to `builder/apps.json` with a flag, group, defaults and requires.
4. Run `python builder\gen_boards.py` and commit `boards.json`/`web/apps.json`.

## Known limits

- Builds take minutes; Actions queue time varies.
- A selection that needs more flash than the board's partition must be trimmed
  or the board's partition table changed (flashing a new table resets internal
  LittleFS once).
- The T-Embed RF Tools build needs the 4.85 MB app partition in this fork.
- No local/offline build yet; the same UI can later target a local daemon.
