# Screen capture (real device screenshots)

Bruce's display logger (`tft_logger`) records every drawing primitive and can
stream them over the USB serial console with `display start`. This tool rebuilds
those primitives into a PNG, so the screenshots are the **actual device UI**, not
mock-ups.

## Requirements

- Python 3.9+ with `pyserial` and `Pillow`
- A Bruce build with the serial CLI enabled (the normal USB build)
- The TFT_eSPI font table at `lib/TFT_eSPI/Fonts/glcdfont.c` (already in the repo)

## Usage

```powershell
python tools\screen_capture\screen_capture.py --port COM17 --steps steps.json --out shots
```

`steps.json` is a list executed in order:

```json
[
  {"sleep": 0.4, "cmd": "nav next"},
  {"sleep": 0.3, "cmd": "nav prev"},
  {"sleep": 0.9, "save": "00-main.png"},
  {"sleep": 0.2, "cmd": "option 2"},
  {"sleep": 1.2, "save": "01-rf.png"}
]
```

- `sleep` — seconds to keep reading the serial stream
- `cmd` — serial CLI command to send (`option N`, `nav next|prev|sel|esc`)
- `save` — PNG file name; a `@2x` nearest-neighbour copy is written too

The script sends `display start` first and `display stop` at the end. Keep the
device on the screen you want to start from; the first `nav next` / `nav prev`
forces a redraw so the canvas is populated.

## Notes

- Text is drawn with the stock 5×7 GLCD font and the packet's size/colours.
- `drawImage` (theme icons/photos) is not rendered; everything else is.
- The stream is delta-based: keep one process alive for the whole session, and
  enter each screen so it draws itself after `display start`.
- Binary packets and CLI text share the port; the parser skips text and
  resynchronises on the `0xAA` packet header.
