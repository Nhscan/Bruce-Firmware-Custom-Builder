![Bruce Main Menu](./media/pictures/bruce_banner.jpg)

# Bruce Firmware - Custom Builder fork

Fork of **[BruceDevices/firmware](https://github.com/BruceDevices/firmware)**
with extra native apps and a browser-based custom firmware builder:
https://bruce-firmware-builder.nhscan.workers.dev

## Custom firmware builder

**[Open the builder](https://bruce-firmware-builder.nhscan.workers.dev)** - pick
a board, choose only the apps you want, and flash the result over USB from
Chrome or Edge. Native apps are compiled into the image, so the site builds it
in GitHub Actions and serves the merged factory image.

- **Presets** - Base (Config, WiFi, BLE, Files, JS interpreter, Clock), Full, or
  any custom mix. Stock apps are optional too (FM, LoRa, GPS, Wire Tools...).
- **80 boards**, generated from the PlatformIO envs in
  [`builder/boards.json`](builder/boards.json).
- **Connect board** - reads the chip and flash size over Web Serial, greys out
  incompatible boards, and blocks a chip or flash-size mismatch.
- **Fit check** - a calibrated size model shows the estimated image against the
  board's app partition; oversize selections are blocked before dispatch.
- **Output** - the merged factory image: download `Bruce-<board>.bin` (flash at
  `0x0`) or press **Install via USB**.
- Catalog [`builder/apps.json`](builder/apps.json), workflow
  [`.github/workflows/custom-builder.yml`](.github/workflows/custom-builder.yml),
  deployment [`builder/README.md`](builder/README.md) and
  [`builder/DEPLOY.md`](builder/DEPLOY.md).

## Apps in this fork

Stock Bruce nightly plus native apps: **RF Tools**, **IR Remotes**,
**Smart Home** and the **TV-B-Gone** update. Everything is native C++ — no
BruceJS app, no script, no separate package. Built and tested on the LilyGO
T-Embed CC1101 and usable on other CC1101 boards.

- **LTE Scanner** (dual-boot T-Embed target) - receive-only
  [NoModem](https://github.com/Nhscan/NoModem) LTE cell scanner in the second
  OTA slot with a full on-screen UI: cell list and details, band/all/custom
  range scans, lock-frequency live signal meter, crystal calibration,
  self-test and radio info. In the [builder](https://bruce-firmware-builder.nhscan.workers.dev/)
  pick **Board -> Featured - LTE Scanner (dual boot)** or, on the Lilygo
  T-Embed CC1101 board, tick **Include LTE Scanner (dual boot)**. See
  [`builder/scanner/README.md`](builder/scanner/README.md).

> **Base:** upstream `dev` nightly (currently `872679ce`).
> See [`CHANGELOG.md`](CHANGELOG.md) for every fork change and
> [`RF_TOOLS.md`](RF_TOOLS.md) for the feature map, protocol notes and the
> host-side codec regression test.

> **Prebuilt images:** [latest release](https://github.com/Nhscan/Bruce-Firmware-Custom-Builder/releases/latest)
> (`v1.1.0-rf-tools`) for the LilyGO T-Embed CC1101: single-boot factory image
> with all fork apps (**RF Tools**, **IR Remotes**, **Smart Home**) and a
> dual-boot factory image with **LTE Scanner** (receive-only NoModem scanner in
> `ota_1`). For other boards or custom app mixes, use the
> [browser builder](https://bruce-firmware-builder.nhscan.workers.dev) and pick
> your board and apps.

The RF menu is consolidated: stock apps — including the standalone **SubGHZ**
app — stay at the top level, and all custom apps live under **RF Tools**.

```text
RF
├── SubGHZ                    Flipper-style Sub-GHz app
│                             Read / Read RAW, Saved, Add Manually,
│                             Frequency Analyzer, Radio Settings
├── RF Tools
│   ├── Car Keys              Honda V1 / Chrysler V0 / Kia V1 / Fiat V2
│   │                         + per-fob rolling-code queue
│   ├── Weather Station       AcuRite, Nexus, Prologue, LaCrosse
│   ├── TPMS                  Monitor / Relearn / Bridge, 315·433.92·915 MHz
│   ├── Custom Remotes        learn + assign + run a virtual keyfob
│   ├── Capture (Read)
│   ├── Capture RAW
│   ├── Repeater              capture + auto/manual replay, live RSSI
│   ├── Bruteforce
│   ├── Frequency Analyzer
│   ├── Key Info
│   ├── Rolling Codes         capture a sequence, replay it in order
│   ├── Add Manually
│   ├── Signal Meter
│   ├── Saved Signals
│   └── Radio Settings        one shared freq/BW/AGC/repeat/counter/auto-save
└── Scan/copy · ProtoPirate · Record RAW · Custom SubGhz · Spectrum ·
    RSSI Spectrum · SquareWave Spec · Spectogram · Listen · Bruteforce ·
    Jammer · Config
```

### Highlights

- **Car Keys** — continuous decode of the four ProtoPirate automotive
  protocols with counter-aware re-encode, RAW fallback and `car_log.txt`.
  Every result can be pushed to a **per-fob rolling-code queue** that stores
  each press in capture order and plays it back one at a time, deleting each
  entry after it is sent.
- **Custom Remotes** — build a virtual keyfob from captured signals: learn a
  button live or pull in an existing `.sub`, label it Lock/Unlock/Trunk/…,
  then run the remote and press buttons on screen.
- **TPMS** — decode Schrader / Ford / Renault / Citroën / Toyota sensors, a
  wheel-by-wheel relearn workflow (activation tool + replay while the car is
  in learn mode), and a bridge mode that repeats decoded frames.
- **Weather Station** — live decode for AcuRite-606TX, the AcuRite TXR family
  (Tower/3n1/5n1/6045M/Atlas), Nexus/Nexus-TH, Prologue and LaCrosse
  TX141TH-Bv2, plus an on-device **Decode .sub file** browser.
  See [`WEATHER_STATION.md`](WEATHER_STATION.md).
- **SubGHZ / Repeater / Analyzer** — 2048-symbol capture buffer (up from 256),
  selectable OOK / 2-FSK RX presets, and an RSSI meter that draws a real
  background track instead of a full-width colored bar.
- **Nightly sync** — `main` and `bruce-rf-custom` are merged with upstream
  `dev`; each sync is a merge commit, so upstream history stays intact.
- **TV-B-Gone** — **IR → TV-B-Gone** now has **USA** and **Europe**. USA cycles
  the full universal power list (Samsung, LG, Sony, NEC/NECext, RC5/RC6,
  Kaseikyo, SIRC and raw captures), so modern US sets are covered; each code is
  sent twice and Back stops the run. Europe keeps the legacy EU table.
- **IR Remotes** — **IR → Remotes** ships 27 premade TV/projector remotes
  (Samsung, LG, Sony, Vizio, TCL, Hisense, Panasonic, Philips, Toshiba,
  Insignia, Sharp, Westinghouse, Onn/Roku, Fire TV; Epson, BenQ, Optoma,
  ViewSonic, Acer, Dell, Sony, LG, Samsung, Nebula, Vivitek, RCA, generic).
  D-pad layout, hold-to-repeat on every key, and **Load .ir from SD** for any
  Flipper-format file.
- **Smart Home** — a top-level **Smart Home** menu with a Home Assistant
  dashboard: **Lights & Switches** (state + toggle, scenes/scripts) and
  **Sensors / Stats**. It auto-connects WiFi, keeps its URL/token/WiFi/MQTT
  settings in `/BruceHA/config.json` on the SD card, and never compiles those
  credentials into the firmware.
- **Display fixes** — a print-overload bug that collapsed single integers to one
  character (RSSI, edge counts, timers) is fixed, and Weather Station restores
  the USB serial TX timeout when you leave it.
- **T-Embed partition note** — the combined nightly + RF Tools image is larger
  than the stock 4.65 MB app slot, so `custom_16Mb.csv` uses a **4.85 MB** app
  partition (SPIFFS shrinks by 192 KB). Flashing a factory image with this
  layout moves the SPIFFS offset, so internal LittleFS settings reset once;
  files on the SD card are unaffected.

### Screenshots

Captured from the real device (not mock-ups) with
[`tools/screen_capture`](tools/screen_capture/README.md), which replays the
firmware's TFT draw log into PNGs. The rest are in
[`docs/screenshots`](docs/screenshots).

| | |
|---|---|
| ![RF Tools](docs/screenshots/02-rf-tools.png) | ![Car Keys](docs/screenshots/03-car-keys.png) |
| **RF Tools** | **Car Keys** |
| ![Weather Station](docs/screenshots/06-weather-live.png) | ![TPMS relearn](docs/screenshots/08-tpms-relearn.png) |
| **Weather Station** | **TPMS relearn** |
| ![Repeater](docs/screenshots/10-repeater.png) | ![Frequency Analyzer](docs/screenshots/11-frequency-analyzer.png) |
| **Repeater** | **Frequency Analyzer** |
| ![Smart Home](docs/screenshots/smart-home.gif) | ![IR Remotes](docs/screenshots/ir-remotes.gif) |
| **Smart Home** | **IR Remotes** |

### LTE Scanner (dual-boot T-Embed)

Photos of the real LilyGO T-Embed CC1101 running the receive-only NoModem cell
scanner UI:

| | | |
|---|---|---|
| ![LTE scanner scanning](docs/screenshots/lte-scanner-scan.jpg) | ![LTE scanner signal meter](docs/screenshots/lte-scanner-meter.jpg) | ![LTE scanner cell details](docs/screenshots/lte-scanner-details.jpg) |
| **Scanning** | **Signal meter** | **Cell details** |

### Build and flash this fork

```powershell
pio run -e lilygo-t-embed-cc1101
```

| Image | Path | Flash at |
| --- | --- | --- |
| Factory (full) | `Bruce-lilygo-t-embed-cc1101.bin` | `0x0` |
| App only | `.pio/build/lilygo-t-embed-cc1101/firmware.bin` | `0x10000` |

```powershell
# app-only update (keeps NVS/SPIFFS)
python -m esptool --chip esp32s3 --port COMx --baud 921600 write-flash 0x10000 `
  .pio/build/lilygo-t-embed-cc1101/firmware.bin
```

Codec regression test:

```powershell
powershell -ExecutionPolicy Bypass -File tests\rft_codec\run.ps1
```

See [`CHANGELOG.md`](CHANGELOG.md) for what changed in each build.

---

# :shark: Bruce (upstream)

Bruce is a versatile ESP32 firmware packed with offensive-security tools, built to make Red Team operations fast and portable.

It also supports [M5Stack](https://shop.m5stack.com), [LILYGO](https://lilygo.cc) , [RockBase IoT](https://www.rockbaseiot.com) and [Elecrow](https://www.elecrow.com) products, and works great with the Cardputer, Sticks, M5Cores, T-Decks and T-Embeds.

## :zap: Get Our Official DevKit!

# RF REAPER

**RF REAPER** is our custom PCB devkit, purpose-built for Bruce!

Every major feature works natively, right out of the box. Sub-GHz, NFC/RFID, IR, 2.4GHz(NRF), GPS-ready, and a microSD, all driven by a beefy ESP32-S3 (16MB Flash / 8MB PSRAM). Tons of GPIOs via the AW9523 expander plus Flipper Zero & iButton header compatibility mean you can hack, mod, and build on it endlessly. Want a specific function? Ask us with an issue, we'll check it.

👉 **[Buy the RF REAPER and official boards](https://shop.bruce.computer)**

**Check our fully open-source hardware too:** https://bruce.computer/boards

More custom devkit boards coming soon! Stay across our communities!

## :building_construction: How to install

### The easiest way to install Bruce is using our official Web Flasher!

### Check out: https://bruce.computer/flasher

Alternatively, you can download the latest binary from releases or actions and flash locally using esptool.py

```sh
esptool.py --port /dev/ttyACM0 write_flash 0x00000 Bruce-<device>.bin
```

**For m5stack devices**

If you already use M5Launcher to manage your m5stack device, you can install it with OTA

Or you can burn it directly from the [m5burner tool](https://docs.m5stack.com/en/download), just search for 'Bruce' (My official builds will be uploaded by "owner" and have photos.) on the device category you want to and click on burn

## :keyboard: Discord Server

Contact us in our [Discord Server](https://discord.gg/WJ9XF9czVT)!

## :bookmark_tabs: Wiki

For more information on each function supported by Bruce, [read our wiki here](https://wiki.bruce.computer/).
Also, [read our FAQ](https://wiki.bruce.computer/faq/)

## :computer: List of Features

<details>
  <summary><h2>WiFi</h2></summary>

- [x] Connect to WiFi
- [x] WiFi AP
- [x] Disconnect WiFi
- [x] [WiFi Atks](https://wiki.bruce.computer/features/wifi/#wifi-atks)
  - [x] [Beacon Spam](https://wiki.bruce.computer/features/wifi/#beacon-spam)
  - [x] [Target Atk](https://wiki.bruce.computer/features/wifi/#target-atks)
    - [x] Information
    - [x] Target Deauth
    - [x] EvilPortal + Deauth
  - [x] Deauth Flood (More than one target)
- [x] [Wardriving](https://wiki.bruce.computer/features/gps/#wardriving)
- [x] [TelNet](https://wiki.bruce.computer/features/wifi/#telnet)
- [x] [SSH](https://wiki.bruce.computer/features/wifi/#ssh)
- [x] [RAW Sniffer](https://wiki.bruce.computer/features/wifi/#raw-sniffer)
- [x] [TCP Client](https://wiki.bruce.computer/features/wifi/#client-tcp)
- [x] [TCP Listener](https://wiki.bruce.computer/features/wifi/#listen-tcp)
- [x] [Evil Portal](https://wiki.bruce.computer/features/wifi/#evil-portal)
- [x] [Scan Hosts](https://wiki.bruce.computer/features/wifi/#scan-hosts) (with TCP Port scanning)
- [x] [Responder](https://wiki.bruce.computer/features/wifi/#responder)
- [x] [Arp Spoofing](https://wiki.bruce.computer/features/wifi/#arp-spoofing)
- [x] [Arp Poisoning](https://wiki.bruce.computer/features/wifi/#arp-poisoning)
- [x] [Wireguard Tunneling](https://wiki.bruce.computer/features/wifi/#wireguard-tunneling)
- [x] Brucegotchi
  - [x] Pwnagotchi friend
  - [x] Pwngrid spam faces & names
    - [x] [Optional] DoScreen a very long name and face
    - [x] [Optional] Flood uniq peer identifiers

</details>

<details>
  <summary><h2>BLE</h2></summary>

- [x] [BLE Scan](https://wiki.bruce.computer/features/ble/#ble-scan)
- [x] Bad BLE - Run Ducky scripts, similar to [BadUsb](https://wiki.bruce.computer/features/ble/#badble)
- [x] BLE Keyboard - Cardputer and T-Deck Only
- [x] iOS Spam
- [x] Windows Spam
- [x] Samsung Spam
- [x] Android Spam
- [x] Spam All
</details>

<details>
  <summary><h2>RF</h2></summary>

- [x] Scan/Copy
- [x] [Custom SubGhz](https://wiki.bruce.computer/features/rf/#replay-payloads-like-flipper)
- [x] Spectrum
- [x] Jammer Full (sends a full squared wave into output)
- [x] Jammer Intermittent (sends PWM signal into output)
- [x] Config
  - [x] RF TX Pin
  - [x] RF RX Pin
  - [x] RF Module
    - [x] RF433 T/R M5Stack
    - [x] [CC1101 (Sub-Ghz)](https://wiki.bruce.computer/features/rf/#cc1101)
  - [x] RF Frequency
- [x] Replay
</details>

<details>
  <summary><h2>RFID</h2></summary>

- [x] Read tag
- [x] Read 125kHz
- [x] Clone tag
- [x] Write NDEF records
- [x] Amiibolink
- [x] Chameleon
- [x] Write data
- [x] Erase data
- [x] Save file
- [x] Load file
- [x] Config
  - [x] [RFID Module](https://wiki.bruce.computer/features/rfid/#supported-modules)
    - [x] PN532
    - [x] PN532Killer
- [ ] Emulate tag
</details>

<details>
  <summary><h2>IR</h2></summary>

- [x] TV-B-Gone
- [x] IR Receiver
- [x] [Custom IR (NEC, NECext, SIRC, SIRC15, SIRC20, Samsung32, RC5, RC5X, RC6)](https://wiki.bruce.computer/features/ir/#replay-payloads-like-flipper)
- [x] Config - [X] Ir TX Pin - [X] Ir RX Pin
</details>

<details>
  <summary><h2>FM</h2></summary>

- [x] [Broadcast standard](https://wiki.bruce.computer/features/fm/#broadcast-standard)
- [x] [Broadcast reserved](https://wiki.bruce.computer/features/fm/#broadcast-standard)
- [x] [Broadcast stop](https://wiki.bruce.computer/features/fm/#broadcast-stop)
- [ ] [FM Spectrum](https://wiki.bruce.computer/features/fm/#fm-spectrum)
- [ ] [Hijack Traffic Announcements](https://wiki.bruce.computer/features/fm/#hijack-ta)
- [ ] [Config](https://wiki.bruce.computer/features/fm/#bookmark_tabs-config)
</details>

<details>
  <summary><h2>NRF24</h2></summary>

- [x] [NRF24 Jammer](https://wiki.bruce.computer/features/nrf24/)
- [x] 2.4G Spectrum
- [ ] Mousejack
</details>

<details>
  <summary><h2>Scripts</h2></summary>

- [x] [JavaScript Interpreter](https://wiki.bruce.computer/features/js-interpreter/) [Credits to justinknight93](https://github.com/justinknight93/Doolittle)
</details>

<details>
  <summary><h2>Others</h2></summary>

- [x] Mic Spectrum
- [x] [QRCodes](https://wiki.bruce.computer/features/others/#qrcodes)
  - [x] Custom
  - [x] PIX (Brazil bank transfer system)
- [x] [SD Card Mngr](https://github.com/pr3y/Bruce/wiki/Others#sd-card-mngr)
  - [x] View image (jpg)
  - [x] File Info
  - [x] [Wigle Upload](https://wiki.bruce.computer/features/gps/#how-to-use-wigle)
  - [x] Play Audio
  - [x] View File
- [x] LittleFS Mngr
- [x] [WebUI](https://wiki.bruce.computer/controlling-device/webui/)
  - [x] Server Structure
  - [x] Html
  - [x] SDCard Mngr
  - [x] Spiffs Mngr
- [x] Megalodon
- [x] [BADUsb (New features, LittleFS and SDCard)](https://wiki.bruce.computer/features/others/#badusb)
- [x] USB Keyboard - Cardputer and T-Deck Only
- [x] [iButton](https://wiki.bruce.computer/features/others/#ibutton)
- [x] LED Control
</details>

<details>
  <summary><h2>Wire Tools</h2></summary>

- [x] UART Terminal
  - [x] Baudrate presets + custom (300..5000000)
  - [x] Custom RX/TX pins (Config > UART Pins)
  - [x] Live send/receive terminal
- [x] I2C Bus
  - [x] Device scan (0x08-0x77)
  - [x] Register read/write
  - [x] 256-byte register dump
- [x] SPI Bus
  - [x] JEDEC flash detect
  - [x] CS-framed HEX console (arbitrary transfers)
- [x] JTAG Scanner
  - [x] IDCODE read (TAP reset + DR shift, bit-banged TCK/TMS/TDI/TDO)
- [x] Multimeter
  - [x] Continuity: pin <-> pin (A driven LOW, B pulled up) with beeper
  - [x] Continuity: pin -> GND (internal pull-up) with beeper
  - [x] Held-pin detection (probe driven by another device, e.g. ADV Grove on CH9329)
- [x] Serial control: `wire uart|i2c|spi|jtag|cont ...` commands over the serial CLI
</details>

<details>
  <summary><h2>Clock</h2></summary>

- [x] RTC Support
- [x] NTP time adjust
- [x] Manual adjust
</details>

<details>
  <summary><h2>Connect (ESPNOW)</h2></summary>

- [x] Send File
- [x] Receive File
- [x] Send Commands
- [x] Receive Commands
</details>

<details>
  <summary><h2>Config</h2></summary>

- [x] Brightness
- [x] Dim Time
- [x] Orientation
- [x] UI Color
- [x] Boot Sound on/off
- [x] Clock
- [x] Sleep
- [x] Restart
</details>

## Specific functions per Device, the ones not mentioned here are available to all.

| Device                                                                                                                                                                                      | CC1101 | NRF24 | FM Radio |        PN532         | Mic  | BadUSB | RGB Led | Speaker | Fuel Gauge | LITE_VERSION |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | :----: | :---: | :------: | :------------------: | :--: | :----: | :-----: | :-----: | :--------: | :----------: |
| [M5Stack Cardputer](https://shop.m5stack.com/products/m5stack-cardputer-kit-w-m5stamps) (and ADV)                                                                                           |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: |  :ok:  |  :ok:   | NS4168  |    :x:     |     :x:      |
| [M5Stack M5StickC PLUS2](https://shop.m5stack.com/products/m5stickc-plus2-esp32-mini-iot-development-kit)                                                                                   |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: | :ok:¹  |   :x:   |  Tone   |    :x:     |     :x:      |
| [M5Stack M5StickC PLUS](https://shop.m5stack.com/products/m5stickc-plus-esp32-pico-mini-iot-development-kit)                                                                                |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: | :ok:¹  |   :x:   |  Tone   |    :x:     |     :x:²     |
| [M5Stack M5Core BASIC](https://shop.m5stack.com/products/basic-core-iot-development-kit)                                                                                                    |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: | :ok:¹  |   :x:   |  Tone   |    :x:     |     :x:      |
| [M5Stack M5Core2](https://shop.m5stack.com/products/m5stack-core2-esp32-iot-development-kit-v1-1)                                                                                           |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: | :ok:¹  |   :x:   |   :x:   |    :x:     |     :x:      |
| [M5Stack M5CoreS3](https://shop.m5stack.com/products/m5stack-cores3-esp32s3-lotdevelopment-kit)/[SE](https://shop.m5stack.com/products/m5stack-cores3-se-iot-controller-w-o-battery-bottom) |  :ok:  | :ok:  |   :ok:   |         :ok:         | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [M5Stack StackChan](https://shop.m5stack.com/products/stackchan-kawaii-co-created-open-source-ai-desktop-robot) (CoreS3 on the robot body)                                                  |  :ok:  | :ok:  |   :ok:   |    ST25R3916 (I2C)   | :x:  |  :ok:  |   :x:   | AW88298 |    :x:     |     :x:      |
| [JCZN CYD&#x2011;2432S028](https://www.aliexpress.us/item/3256804774970998.html)                                                                                                            |  :ok:  | :ok:  |   :ok:   |         :ok:         | :x:  | :ok:¹  |   :x:   |   :x:   |    :x:     |     :x:²     |
| [Lilygo T&#x2011;Embed CC1101](https://lilygo.cc/products/t-embed-cc1101)                                                                                                                   |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: |  :ok:  |  :ok:   |  :ok:   |    :ok:    |     :x:      |
| [Lilygo T&#x2011;Embed](https://lilygo.cc/products/t-embed)                                                                                                                                 |  :ok:  | :ok:  |   :ok:   |         :ok:         | :ok: |  :ok:  |  :ok:   |  :ok:   |    :x:     |     :x:      |
| [Lilygo T-Display-S3](https://lilygo.cc/products/t-display-s3)                                                                                                                              |  :ok:  | :ok:  |   :x:    |         :x:          | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [Lilygo T&#x2011;Deck](https://lilygo.cc/products/t-deck) ([and pro](https://lilygo.cc/products/t-deck-plus-1))                                                                             |  :ok:  |  :x:  |   :x:    |         :x:          | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [Lilygo T-Watch-S3](https://lilygo.cc/products/t-watch-s3)                                                                                                                                  |  :x:   |  :x:  |   :x:    |         :x:          | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [Lilygo T-LoRa Pager](https://lilygo.cc/products/t-lora-pager)                                                                                                                              |  :x:   |  :x:  |   :x:    |         :x:          | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [Smoochiee V2](https://www.pcbway.com/project/shareproject/Bruce_PCB_Smoochiee_d6a0284b.html)                                                                                               |  :ok:  | :ok:  |   :x:    |         :ok:         | :x:  |  :ok:  |   :x:   |   :x:   |    :x:     |     :x:      |
| [ESP32-C5](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32c5/esp32-c5-devkitc-1/user_guide.html)                                                                           |  :ok:  | :ok:  |   :x:    |         :ok:         | :x:  |  :x:   |   :x:   |   :x:   |    :x:     |     :x:      |
| [Bruce RF Reaper](https://www.elecrow.com/bruce-pcb-rf-reaper.html)                                                                                                                         |  :ok:  | :ok:  |   :x:    | :ok: but w/ ST25R3916 | :x:  |  :ok:  |  :ok:   |   :x:   |    :ok:    |     :x:      |
| [Elecrow 24B](https://www.elecrow.com/2-4inch-esp32-miner-lcd-display-2pcs-cryptocurrency-solo-miner-with-1000kh-s-hashrate.html)                                                            |  :ok:  | :ok:  |   :ok:   |         :ok:         | :x:  | :ok:¹  |   :x:   |   :x:   |    :x:     |     :x:²     |
| [Elecrow 3.5"](https://www.elecrow.com/esp-terminal-with-esp32-3-5-inch-parallel-480x320-tft-capacitive-touch-display-rgb-by-chip-ili9488.html)                                                                                                                                                        |  :ok:  | :ok:  |   :ok:   |         :ok:         | :x:  | :ok:¹  |   :x:   |   :x:   |    :x:     |     :x:²     |
| [NM-CYD-C5 + RF HAT](https://rockbase.shop/products/nm-cyd-c5-colorful)                                                                                                                         |  :ok:  | :ok:  |   :x:    | :ok: | :x:  |  :ok:  |  :ok:   |   :x:   |    :ok:    |     :x:      |
| [Waveshare ESP32-C5-Touch-LCD-3.5](https://github.com/waveshareteam/ESP32-C5-Touch-LCD-3.5) |  :x:  | :x:  |   :x:    | :ok: | :ok: |  :x:   |  :x:   |  :ok:   |    :ok:    |     :x:      |
² CYD have a LITE_VERSION version for Launcher Compatibility
¹ Core, CYD and StickCs Bad-USB: [here](https://wiki.bruce.computer/features/others/#badusb)

_LITE_VERSION_: TelNet, SSH, WireGuard, ScanHosts, RawSniffer, Brucegotchi, BLEBacon, BLEScan and Interpreter are NOT available for M5Launcher Compatibility

## :sparkles: Why and how does it look?

Bruce stems from a keen observation within the community focused on devices like Flipper Zero. While these devices offered a glimpse into the world of offensive security, there was a palpable sense that something more could be achieved without being that overpriced, particularly with the robust and modular hardware ecosystem provided by ESP32 Devices, Lilygo and M5Stack products.

![Bruce Main Menu](./media/pictures/pic1.png)
![Bruce on M5Core](./media/pictures/core.png)
![Bruce on Stick](./media/pictures/stick.png)
![Bruce on CYD](./media/pictures/cyd.png)
![Bruce on CYD with NM-RF-HAT](./media/pictures/bruce-cyd.png)

Other media can be [found here](./media/).

## :clap: Acknowledgements

- [@bmorcelli](https://github.com/bmorcelli) for new core and a bunch of new features, also porting to many devices!
- [@IncursioHack](https://github.com/IncursioHack) for adding RF and RFID modules features.
- [@Luidiblu](https://github.com/Luidiblu) for logo and UI design assistance.
- [@eadmaster](https://github.com/eadmaster) for adding a lot of features.
- [@rennancockles](https://github.com/rennancockles) for a lot of RFID code, refactoring and others features.
- [@7h30th3r0n3](https://github.com/7h30th3r0n3) refactoring and a lot of help with WiFi attacks.
- [@Tawank](https://github.com/Tawank) refactoring interpreter among many other things
- [@geo-tp](https://github.com/geo-tp) contributing with lots of PRs and Wire Tools code
- @pablonymous RF functions to read RAW Data
- [Smoochiee](https://github.com/smoochiee) for Bruce PCB design.
- TH3_KR4K3N for Stick cplus extender PCB design.
- Everyone who contributed in some way to the project, thanks :heart:

Bruce also stands on the shoulders of other great open-source firmware projects,
which inspired features and code across the project:

- [ESP32Marauder](https://github.com/justcallmekoko/ESP32Marauder) by [@justcallmekoko](https://github.com/justcallmekoko) — WiFi/Bluetooth offensive toolkit.
- [Launcher](https://github.com/bmorcelli/Launcher) by [@bmorcelli](https://github.com/bmorcelli) — the multi-app launcher/bootloader for the devices.
- [Evil-M5Project](https://github.com/7h30th3r0n3/Evil-M5Project) by [@7h30th3r0n3](https://github.com/7h30th3r0n3) — WiFi attack suite for M5Stack.
- [M5Stick-Nemo](https://github.com/n0xa/m5stick-nemo) by [@n0xa](https://github.com/n0xa) — multi-tool firmware for M5Stick devices.

Bruce builds on many free-software libraries, and parts of the RF and NFC/RFID
modules are derived from other projects. See [THIRD_PARTY.md](./THIRD_PARTY.md)
for third-party attribution and copyleft-compliance details.

## :construction: Disclaimer

Bruce is a tool for cyber offensive and red team operations, distributed under the terms of the Affero General Public License (AGPL). It is intended for legal and authorized security testing purposes only. Use of this software for any malicious or unauthorized activities is strictly prohibited. By downloading, installing, or using Bruce, you agree to comply with all applicable laws and regulations. This software is provided free of charge, and we do not accept payments for copies or modifications. The developers of Bruce assume no liability for any misuse of the software. Use at your own risk.
