#!/usr/bin/env python3
"""Capture real Bruce screens over the TFT async-serial log.

Bruce logs every drawing primitive and can stream them over USB serial with
"display start". This script replays those primitives into a PNG, and drives the
serial CLI by menu label, so screenshots are the actual device UI.

Usage:
  python screen_capture.py --port COM17 --steps steps.json --out shots

steps.json (executed in order), each step may combine keys:
  {"home": true}                          go back to the main menu
  {"go": ["RF", "RF Tools", "TPMS"]}      navigate from the main menu by label
  {"select": "TPMS Monitor (read)"}       pick an item on the current menu
  {"cmd": "option 3"}                     raw serial CLI command
  {"back": 2}                             send ESC n times
  {"settle": 2.5}                         seconds to keep reading/rendering
  {"save": "tpms.png"}                    write the canvas (plus @2x copy)

Text is rendered with the stock 5x7 GLCD font; drawImage (theme icons) is
skipped. Keep one process alive for the whole session: the stream is a delta.
"""

import argparse
import json
import os
import re
import sys
import time

import serial
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_C = os.path.join(HERE, "..", "..", "lib", "TFT_eSPI", "Fonts", "glcdfont.c")

# tftFuncs enum from include/tftLogger.h
FILLSCREEN, DRAWRECT, FILLRECT, DRAWROUNDRECT, FILLROUNDRECT = 0, 1, 2, 3, 4
DRAWCIRCLE, FILLCIRCLE, DRAWTRIAGLE, FILLTRIANGLE = 5, 6, 7, 8
DRAWELIPSE, FILLELIPSE, DRAWLINE, DRAWARC, DRAWWIDELINE = 9, 10, 11, 12, 13
DRAWCENTRESTRING, DRAWRIGHTSTRING, DRAWSTRING, PRINT = 14, 15, 16, 17
DRAWIMAGE, DRAWPIXEL, DRAWFASTVLINE, DRAWFASTHLINE = 18, 19, 20, 21
SCREEN_INFO = 99
KNOWN_FNS = set(range(0, 22)) | {SCREEN_INFO}


def load_font():
    text = open(FONT_C, "r", encoding="utf-8", errors="ignore").read()
    body = text.split("font[] PROGMEM = {", 1)[1].split("};", 1)[0]
    data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", body))
    if len(data) < 256 * 5:
        raise SystemExit("font table too short: %d bytes" % len(data))
    return data


FONT = load_font()


def rgb565(c):
    return (((c >> 11) & 0x1F) * 255 // 31,
            ((c >> 5) & 0x3F) * 255 // 63,
            (c & 0x1F) * 255 // 31)


def s16(v):
    return v - 0x10000 if v > 0x7FFF else v


class Screen:
    def __init__(self, w=320, h=170):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w, h), (0, 0, 0))
        self.draw = ImageDraw.Draw(self.img)
        self.ops = 0

    def fill(self, color):
        self.img = Image.new("RGB", (self.w, self.h), color)
        self.draw = ImageDraw.Draw(self.img)

    def text(self, x, y, size, fg, bg, s):
        size = max(1, min(8, size))
        cw, ch = 6 * size, 8 * size
        for i, c in enumerate(s):
            if c in "\r\n":
                break
            code = ord(c) & 0xFF
            cx = x + i * cw
            if bg != fg:
                self.draw.rectangle([cx, y, cx + cw - 1, y + ch - 1], fill=bg)
            for col in range(5):
                bits = FONT[code * 5 + col]
                for row in range(8):
                    if bits & (1 << row):
                        px, py = cx + col * size, y + row * size
                        self.draw.rectangle([px, py, px + size - 1, py + size - 1], fill=fg)

    def apply(self, fn, a, text=None):
        d = self.draw
        try:
            if fn == FILLSCREEN:
                self.fill(rgb565(a[0]))
            elif fn == DRAWRECT:
                x, y, w, h = s16(a[0]), s16(a[1]), a[2], a[3]
                d.rectangle([x, y, x + w - 1, y + h - 1], outline=rgb565(a[4]))
            elif fn == FILLRECT:
                x, y, w, h = s16(a[0]), s16(a[1]), a[2], a[3]
                if w > 0 and h > 0:
                    d.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb565(a[4]))
            elif fn == DRAWROUNDRECT:
                x, y, w, h, r = s16(a[0]), s16(a[1]), a[2], a[3], a[4]
                d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r,
                                    outline=rgb565(a[5]))
            elif fn == FILLROUNDRECT:
                x, y, w, h, r = s16(a[0]), s16(a[1]), a[2], a[3], a[4]
                if w > 0 and h > 0:
                    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r,
                                        fill=rgb565(a[5]))
            elif fn == DRAWCIRCLE:
                x, y, r = s16(a[0]), s16(a[1]), a[2]
                d.ellipse([x - r, y - r, x + r, y + r], outline=rgb565(a[3]))
            elif fn == FILLCIRCLE:
                x, y, r = s16(a[0]), s16(a[1]), a[2]
                d.ellipse([x - r, y - r, x + r, y + r], fill=rgb565(a[3]))
            elif fn in (DRAWTRIAGLE, FILLTRIANGLE):
                pts = [(s16(a[0]), s16(a[1])), (s16(a[2]), s16(a[3])),
                       (s16(a[4]), s16(a[5]))]
                if fn == DRAWTRIAGLE:
                    d.line(pts + [pts[0]], fill=rgb565(a[6]))
                else:
                    d.polygon(pts, fill=rgb565(a[6]))
            elif fn in (DRAWELIPSE, FILLELIPSE):
                x, y, rx, ry = s16(a[0]), s16(a[1]), a[2], a[3]
                box = [x - rx, y - ry, x + rx, y + ry]
                if fn == DRAWELIPSE:
                    d.ellipse(box, outline=rgb565(a[4]))
                else:
                    d.ellipse(box, fill=rgb565(a[4]))
            elif fn == DRAWLINE:
                d.line([s16(a[0]), s16(a[1]), s16(a[2]), s16(a[3])], fill=rgb565(a[4]))
            elif fn == DRAWARC:
                # TFT_eSPI: 0 deg = 6 o'clock, clockwise. PIL: 0 deg = 3 o'clock.
                x, y, r, ir = s16(a[0]), s16(a[1]), a[2], a[3]
                start, end = a[4] % 360, a[5] % 360
                col = rgb565(a[6])
                if end <= start:
                    end += 360
                d.arc([x - r, y - r, x + r, y + r], start + 90, end + 90, fill=col)
                if ir > 1:
                    d.arc([x - ir, y - ir, x + ir, y + ir], start + 90, end + 90, fill=col)
            elif fn == DRAWWIDELINE:
                d.line([s16(a[0]), s16(a[1]), s16(a[2]), s16(a[3])],
                       fill=rgb565(a[5]), width=max(1, a[4] & 0xFF))
            elif fn in (DRAWSTRING, DRAWCENTRESTRING, DRAWRIGHTSTRING, PRINT):
                x, y, size = s16(a[0]), s16(a[1]), a[2]
                fg, bg = rgb565(a[3]), rgb565(a[4])
                raw = text or ""
                if fn == DRAWCENTRESTRING:
                    x -= (len(raw) * 6 * size) // 2
                elif fn == DRAWRIGHTSTRING:
                    x -= len(raw) * 6 * size
                self.text(x, y, size, fg, bg, raw)
            elif fn == DRAWPIXEL:
                d.point([s16(a[0]), s16(a[1])], fill=rgb565(a[2]))
            elif fn == DRAWFASTVLINE:
                x, y, h = s16(a[0]), s16(a[1]), a[2]
                d.line([x, y, x, y + h - 1], fill=rgb565(a[3]))
            elif fn == DRAWFASTHLINE:
                x, y, w = s16(a[0]), s16(a[1]), a[2]
                d.line([x, y, x + w - 1, y], fill=rgb565(a[3]))
            self.ops += 1
        except Exception as e:
            print("op %d skipped: %s" % (fn, e), file=sys.stderr)


class Parser:
    def __init__(self, screen, dump_text=False):
        self.buf = bytearray()
        self.textbuf = ""
        self.screen = screen
        self.dump_text = dump_text

    def note_text(self, data):
        s = "".join(chr(b) if 32 <= b < 127 or b in (10, 13) else "" for b in data)
        if s:
            self.textbuf = (self.textbuf + s)[-16384:]
            if self.dump_text:
                print("TXT", repr(s), file=sys.stderr)

    def feed(self, data):
        self.buf.extend(data)
        while True:
            i = self.buf.find(0xAA)
            if i < 0:
                if self.buf:
                    self.note_text(self.buf)
                    self.buf.clear()
                return
            if i:
                self.note_text(self.buf[:i])
                del self.buf[:i]
            if len(self.buf) < 3:
                return
            size, fn = self.buf[1], self.buf[2]
            if size < 3 or size > 128 or fn not in KNOWN_FNS:
                # A stale/truncated packet (e.g. the stream stopped mid-frame)
                # must not be allowed to swallow the next CLI text response.
                del self.buf[0]
                continue
            if len(self.buf) < size:
                return
            payload = bytes(self.buf[3:size])
            del self.buf[:size]
            self.handle(fn, payload)

    def handle(self, fn, payload):
        if fn == SCREEN_INFO:
            if len(payload) >= 5:
                w = (payload[0] << 8) | payload[1]
                h = (payload[2] << 8) | payload[3]
                if 0 < w <= 1024 and 0 < h <= 1024:
                    self.screen.w, self.screen.h = w, h
                    self.screen.fill((0, 0, 0))
                    print("screen %dx%d rot=%d" % (w, h, payload[4]))
            return
        if fn == DRAWIMAGE:
            return
        if fn in (DRAWSTRING, DRAWCENTRESTRING, DRAWRIGHTSTRING, PRINT):
            if len(payload) < 10:
                return
            args = [(payload[i] << 8) | payload[i + 1] for i in range(0, 10, 2)]
            text = payload[10:].decode("utf-8", errors="replace")
            if self.dump_text:
                print("OP fn=%d x=%d y=%d size=%d %r" %
                      (fn, s16(args[0]), s16(args[1]), args[2], text), file=sys.stderr)
            self.screen.apply(fn, args, text)
            return
        args = [(payload[i] << 8) | payload[i + 1] for i in range(0, len(payload) - 1, 2)]
        if len(payload) % 2:
            args.append(payload[-1])
        self.screen.apply(fn, args)


class Device:
    def __init__(self, port, screen, dump_text=False):
        self.ser = serial.Serial()
        self.ser.port = port
        self.ser.baudrate = 115200
        self.ser.timeout = 0.02
        self.ser.dtr = False
        self.ser.rts = False
        self.ser.open()
        time.sleep(0.2)
        self.ser.reset_input_buffer()
        self.parser = Parser(screen, dump_text)

    def pump(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            data = self.ser.read(4096)
            if data:
                self.parser.feed(data)

    def send(self, cmd):
        self.ser.write((cmd + "\n").encode())
        print(">>>", cmd)

    def query(self, timeout=2.5):
        """Ask the CLI for the current menu JSON."""
        self.parser.buf.clear()   # drop any half-received draw packet
        self.parser.textbuf = ""  # app debug logs can flood the buffer
        self.ser.write(b"optionsJSON\n")
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            data = self.ser.read(4096)
            if data:
                self.parser.feed(data)
                chunk = self.parser.textbuf
                at = chunk.find("{\"width\"")
                if at >= 0:
                    js = self._json_slice(chunk, at)
                    if js:
                        try:
                            return json.loads(js)
                        except Exception:
                            pass
            time.sleep(0.01)
        return None

    @staticmethod
    def _json_slice(s, at):
        depth = 0
        in_str = False
        esc = False
        for i in range(at, len(s)):
            c = s[i]
            if in_str:
                if esc:
                    esc = False
                elif c == "\\":
                    esc = True
                elif c == '"':
                    in_str = False
            elif c == '"':
                in_str = True
            elif c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    return s[at:i + 1]
        return None

    def home(self, tries=7):
        # ESC is ignored on the main menu, so walking up with a fixed number of
        # presses is safe and more reliable than checking after every press
        # while the display log keeps the serial port busy.
        q = self.query(2.0)
        if q and q.get("menu") == "main_menu":
            return True
        for _ in range(tries):
            self.send("nav esc")
            self.pump(0.9)
        q = self.query(3.0)
        return bool(q and q.get("menu") == "main_menu")

    def select(self, label):
        q = self.query()
        if not q:
            print("!! no menu state for", label, file=sys.stderr)
            return False
        opts = q.get("options", [])
        pick = None
        for o in opts:
            if o["label"] == label:
                pick = o
                break
        if pick is None:
            for o in opts:
                if label.lower() in o["label"].lower():
                    pick = o
                    break
        if pick is None:
            print("!! %r not in %s" % (label, [o["label"] for o in opts]), file=sys.stderr)
            return False
        self.send("option %d" % pick["n"])
        self.pump(1.0)
        return True

    def go(self, path):
        if not self.home():
            print("!! could not reach main menu", file=sys.stderr)
            return False
        for label in path:
            if not self.select(label):
                return False
        return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM17")
    ap.add_argument("--steps", required=True)
    ap.add_argument("--out", default="shots")
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--dump-text", action="store_true")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    steps = json.load(open(args.steps, "r", encoding="utf-8"))

    screen = Screen()
    dev = Device(args.port, screen, args.dump_text)
    dev.send("display start")
    dev.pump(0.4)

    for step in steps:
        ok = True
        if step.get("home"):
            ok = dev.home()
        if ok and "go" in step:
            ok = dev.go(step["go"])
        if ok and "select" in step:
            ok = dev.select(step["select"])
        if ok and "cmd" in step:
            dev.send(step["cmd"])
        if ok and "back" in step:
            for _ in range(int(step["back"])):
                dev.send("nav esc")
                dev.pump(0.7)
        if "settle" in step or "sleep" in step:
            dev.pump(float(step.get("settle", step.get("sleep", 0))))
        if ok and "save" in step:
            path = os.path.join(args.out, step["save"])
            screen.img.save(path)
            if args.scale > 1:
                screen.img.resize((screen.w * args.scale, screen.h * args.scale),
                                  Image.NEAREST).save(
                    path.replace(".png", "@%dx.png" % args.scale))
            print("saved", path, "(%d ops)" % screen.ops)

    dev.send("display stop")
    dev.ser.close()


if __name__ == "__main__":
    main()
