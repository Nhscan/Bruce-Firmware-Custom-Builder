# RF Tools for Bruce (native port)

This fork carries a native Bruce implementation of the Flipper Zero **RF Tools**
app, built for the LilyGO T-Embed CC1101 (and other Bruce boards with a CC1101).
It lives under the existing **RF → RF Tools** menu and does not require the
BruceJS interpreter, an SD script, or a separate app package.

The goal is feature parity with the Flipper app where the hardware allows it:

| Flipper RF Tools | Bruce RF Tools | Notes |
| --- | --- | --- |
| Capture (Read / Read RAW) | **Capture (Read)** / **Capture RAW** | Reuses Bruce's `RFScan` engine. |
| Repeater | **Repeater** | Reuses `rf_repeater`. |
| Bruteforce | **Bruteforce** | Reuses `rf_bruteforce`. |
| Frequency Analyzer | **Frequency Analyzer** | Reuses the SubGHZ analyzer. |
| Rolling Codes | **Rolling Codes** | Capture a set, replay it in order. |
| Key Info | **Key Info** | Capture and explain a signal. |
| Car Keys | **Car Keys** | Honda V1, Chrysler V0, Kia V1, Fiat V2. |
| Signal Meter | **Signal Meter** | Reuses `rf_CC1101_rssi`. |
| Saved Signals | **Saved Signals** | Reuses `sendCustomRF`. |
| Radio Settings | **Radio Settings** | Frequency, RX BW, AGC, repeat, counter increment, auto-save. |
| Add Manually | **Add Manually** | Reuses the SubGHZ generator (fixed + KeeLoq). |

## Menu map

Everything custom lives under **RF → RF Tools**; the stock **SubGHZ** app stays
at the top level and is not duplicated.

```
RF → RF Tools
  Car Keys            automotive decode/re-encode + rolling-code queue
  Weather Station     live weather decode + .sub file decode
  TPMS                monitor / relearn / bridge
  Custom Remotes      virtual keyfob builder + runner
  Capture (Read)      RFScan decode-only
  Capture RAW         RFScan raw capture
  Repeater            capture + auto/manual replay, live RSSI
  Bruteforce
  Frequency Analyzer
  Key Info
  Rolling Codes
  Add Manually
  Signal Meter
  Saved Signals
  Radio Settings
```

Change history for this fork is in [`CHANGELOG.md`](CHANGELOG.md).

## Car Keys

Car Keys is the part that does not exist in stock Bruce. It ports the four
ProtoPirate automotive protocols used by RF Tools:

| Protocol | Frame | Fields | Encoder |
| --- | --- | --- | --- |
| Honda V1 | 68-bit PWM, 1 ms / 2 ms | serial (28-bit), button, 16-bit counter, checksum | yes |
| Chrysler V0 | 80-bit packet + 2-byte tail | encoded block A/B, 6-bit counter, button, seed | yes |
| Kia V1 | 90-pulse header + 57-bit Manchester | serial (32-bit), button, 12-bit counter, 4-bit CRC | yes (rewritten, see below) |
| Fiat V2 | 112-bit Manchester, 14 raw bytes | UID, button, counter, Hop, raw bytes | no — RAW replay |

Behaviour, matching the Flipper app:

- **Listen / Capture** runs continuously with a rolling 4096-edge RAM buffer.
  Noise overwrites the oldest edges, so the app never restarts and a fob press
  is caught on the first try. The screen says `Listening... press anytime`.
- A decode is shown with protocol, serial, button, counter (and Hop for Fiat),
  then auto-saved (if enabled) as:
  - `/BruceRF/CarKeys/ck_NNN_<Protocol>_Btn<xx>_Cnt<xxxx>.sub` — RAW capture
  - `…​.key` — Flipper-compatible decoded snapshot for Honda/Chrysler/Kia
- Every decode is appended to `/BruceRF/CarKeys/car_log.txt` with a counter
  delta against the previous press of the same protocol.
- **Send decoded** re-encodes the frame and advances the counter by the
  `Counter incr` setting. **Send RAW** replays the captured edges. Fiat only
  offers the RAW path because its Hop field is keyed and cannot be generated
  from captures.
- **Archive to Keys/** copies the capture and its `.key` companion into
  `/BruceRF/Keys/`.
- **Replay list** lists every `ck_*.sub`. It prefers the `.key` companion and
  falls back to the RAW capture. The frequency stored in the `.sub` is used for
  the transmission, not the current menu frequency.
- **Delete replay list** removes both the `ck_*.sub` and matching `ck_*.key`.

## Protocol notes / differences from the Flipper source

- **Kia V1**: the upstream ProtoPirate encoder and decoder do not agree with
  each other (the encoder emits a bare start half-pulse and the decoder's
  Manchester event polarity is inverted), and real Kia fobs were never verified
  upstream. This port uses a clean, self-consistent Manchester format:
  90 × (low 1600 µs, high 1600 µs), a low separator, then 57 Manchester bits
  (start bit 1 + the 56-bit payload, MSB first). The decoder collects cells
  directly, which avoids the one-bit phase lag of the generic Flipper
  Manchester state machine.
- **Fiat V2** is decode + RAW replay only. Generating the next valid rolling
  frame requires the manufacturer's keyed Hop algorithm; captures are not
  enough. The raw capture is the reliable path.
- **Chrysler V0** keeps both plain blocks (counter block and serial block) so
  the encoder can rebuild the pair exactly. If a file has only one block, the
  encoder falls back to the ProtoPirate behaviour (mirror the one block).
- The automotive decoders are deliberately **not** added to Bruce's generic OOK
  registry. They run only inside the Car Keys/Key Info/Rolling screens, so
  ordinary 433 MHz decoding stays fast and does not produce false automotive
  matches.

## Files

```
src/modules/rf/rft/
  rft.h              shared frame/type API + settings
  rft_decode.cpp     Honda / Chrysler / Kia / Fiat decoders + summary
  rft_encode.cpp     Honda / Chrysler / Kia encoders (Fiat has none)
  rft_keyfile.cpp    .key text parse/serialize
  rft_car.cpp        Car Keys UI, listening, save/log, replay list,
                     rolling-code queue, settings
  rft_tpms.cpp       TPMS monitor / relearn / bridge
  rft_remote.cpp     Custom Remotes builder + runner
  rft_tools.cpp      RF Tools menu, Key Info, Rolling Codes, Add Manually
tests/rft_codec/     host-side round-trip / synthetic-frame regression test
```

Integration points:

- `src/core/menu_items/RFMenu.cpp` — keeps standalone **SubGHZ** and adds the
  **RF Tools** umbrella. Weather Station and Repeater are no longer duplicated
  at the top level.
- `src/modules/rf/rf_subghz.{h,cpp}` — exported `rf_frequency_analyzer()`,
  `rf_add_manually()` and `rf_weather_station()` so RF Tools reuses the tested
  screens.
- `src/modules/rf/rf_repeater.{h,cpp}` and
  `src/modules/rf/rf_weather_station.{h,cpp}` — called from RF Tools. Their
  RSSI meters draw a background track, an outline and the real bar width, so a
  quiet channel no longer looks full.

## Build and flash

```powershell
cd C:\Users\admin\Bruce-RF-Custom-Build\firmware
pio run -e lilygo-t-embed-cc1101
```

Outputs:

- `Bruce-lilygo-t-embed-cc1101.bin` — full factory image (flash at `0x0`)
- `.pio\build\lilygo-t-embed-cc1101\firmware.bin` — app-only image (flash at `0x10000`)

Upload directly:

```powershell
pio run -e lilygo-t-embed-cc1101 -t upload --upload-port COMx
```

## Regression test

```powershell
powershell -ExecutionPolicy Bypass -File tests\rft_codec\run.ps1
```

The test builds the real `rft_decode.cpp` / `rft_encode.cpp` /
`rft_keyfile.cpp` with a tiny Arduino `String` shim and checks:

- Honda / Kia encode → decode round trips
- a synthetic 80-bit Chrysler packet
- synthetic Fiat frames with separate and merged (air-like) pulses
- Honda decode with ±100 µs timing jitter
- `.key` serialize → parse round trip

Current result: **ALL PASS**.

## On-device status

Menu paths and UI flows below were verified on a LilyGO T-Embed CC1101 with the
app flashed at `0x10000`:

1. `RF → RF Tools` opens and every entry runs/returns cleanly.
2. Custom Remotes lists, builds, runs and deletes a remote without a reset; a
   missing button `.sub` shows an error and returns to the button list.
3. Car Keys listens through ambient noise for several minutes; heap stays
   stable and the screen keeps updating.
4. Repeater / Weather Station / Frequency Analyzer show a real RSSI bar
   (e.g. -82 dBm draws a short bar, not a full one).
5. Car Keys replay list sends each entry at its own captured frequency.
6. Delete replay list removes both `.sub` and `.key`.
7. Rolling queue stores per-fob presses, plays the next entry, deletes it and
   advances; duplicate presses are ignored.
8. TPMS monitor decodes supported sensors; bridge repeats decoded frames.

Still open (needs a real signal / vehicle):

- Fiat: confirm `Fiat V2` decode (UID/Btn/Cnt/Hop) and RAW replay on a real fob.
- Honda/Chrysler/Kia: confirm `Send decoded` + `.key` and counter advance.
- Kia wire format: the port uses a clean, self-consistent Manchester format; a
  real Kia receiver has not been verified.
- Fiat rolling-code generation is not possible (keyed Hop) — replay only.
- TPMS FSK replay tolerance varies by sensor family.
- AcuRite Ook650 live replay is inconsistent; short Ook270 captures work.

## Car Keys rolling-code queue

The result screen now has **Add to rolling queue**. Each fob is saved under:

```
/BruceRF/CarKeys/Rolling/<Protocol>_<Serial>/
  q_001.key, q_002.key, ...
  q_001.sub, ...          (Fiat only, because Fiat has no encoder)
```

- Duplicate presses with the same counter/key are ignored.
- **Car Keys → Rolling queue** lists each fob with the number of queued presses.
- **Play next** transmits the lowest-numbered capture exactly as recorded (no
  counter increment), then deletes it and advances to the next.
- **Delete next** discards one without sending; **Delete all** clears the fob queue.
- Fiat entries replay their RAW `.sub`; Honda/Chrysler/Kia replay the encoded `.key`.

## Custom Remotes

**RF Tools → Custom Remotes** builds a virtual keyfob from captured signals:

- **Learn a button** — listen, press the fob button, and save the RAW `.sub`
  directly into the remote folder.
- **Add from .sub file** — browse `/BruceRF` (or any folder) and copy an
  existing `.sub`.
- Label buttons as Lock, Unlock, Trunk, Panic, AUX, etc.; buttons are listed in
  the saved remote.
- **Run remote** transmits the selected button's `.sub` at its recorded
  frequency and stays open for the next press.

Storage:

```
/BruceRF/Remotes/<RemoteName>/
  remote.txt
  Lock.sub
  Unlock.sub
  ...
```

`remote.txt` is:

```
Filetype: Bruce RF Remote
Version: 1
Name: MyCar
Button: Lock|Lock.sub
Button: Unlock|Unlock.sub
```

The remote uses the RF Tools Radio Settings frequency when learning; picked
`.sub` files keep their own recorded frequency.

## TPMS

**RF Tools → TPMS** has:

- **TPMS Monitor (read)** — 2-FSK or OOK, 315/433.920/915 MHz; decodes
  Schrader, Ford, Renault, Citroen and Toyota TPMS; shows ID, pressure,
  temperature, flags and hit count.
- **Relearn sensors to car** — wheel-by-wheel workflow:
  1. Put the car in TPMS relearn mode.
  2. Select a wheel (FL/FR/RL/RR).
  3. Trigger the sensor with your TPMS activation tool.
  4. **Capture sensor**, then **Replay to car**.
  5. Repeat and **Save log line** (`/BruceRF/TPMS/relearn_log.txt`).
- **Bridge** — re-transmits each decoded TPMS frame (enable in Monitor actions).

Hardware limits: the CC1101 can receive/replay 315/433/915 MHz TPMS frames,
but it **cannot generate the 125 kHz LF activation signal**, program/clone an
LF TPMS sensor, or write the car ECU over OBD. Relearn therefore relies on your
existing activation tool plus RF replay of the sensor ID while the car is
learning. FSK replay is experimental and depends on the sensor family's
deviation/data rate.

