#!/usr/bin/env python3
"""Generate the builder board manifest from PlatformIO envs."""
import json
import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "builder" / "boards.json"
OUT_WEB = ROOT / "builder" / "web" / "boards.json"


def envs_from(path: Path):
    text = path.read_text(encoding="utf-8", errors="ignore")
    out = []
    for m in re.finditer(r"^\[env:([^\]]+)\]", text, re.M):
        name = m.group(1).strip()
        chunk = text[m.end():]
        nxt = re.search(r"^\[", chunk, re.M)
        body = chunk[: nxt.start()] if nxt else chunk
        board = re.search(r"^board\s*=\s*(\S+)", body, re.M)
        if not board:
            continue
        out.append((name, board.group(1).strip(), path))
    return out


def board_mcu(board):
    """Read the MCU from a board description, project-local first.

    This fork keeps its board definitions in `boards/_jsonfiles`, so the
    PlatformIO platform directory alone is not enough.
    """
    candidates = [ROOT / "boards" / "_jsonfiles" / (board + ".json")]
    home = Path.home() / ".platformio" / "platforms"
    if home.is_dir():
        for boards_dir in home.glob("*/boards"):
            candidates.append(boards_dir / (board + ".json"))
    for candidate in candidates:
        if not candidate.is_file():
            continue
        try:
            mcu = json.loads(candidate.read_text(encoding="utf-8")).get("mcu", "")
        except Exception:
            continue
        if mcu:
            return mcu
    return ""


def chip_family(board, env):
    mcu = board_mcu(board).lower()
    if mcu:
        return {
            "esp32": "ESP32",
            "esp32s2": "ESP32-S2",
            "esp32s3": "ESP32-S3",
            "esp32c3": "ESP32-C3",
            "esp32c5": "ESP32-C5",
            "esp32c6": "ESP32-C6",
            "esp32p4": "ESP32-P4",
        }.get(mcu, "ESP32")
    b = (board + " " + env).lower()
    if "esp32s3" in b or "s3" in b or "t-embed-cc1101" in b or "t-deck" in b:
        return "ESP32-S3"
    if "esp32s2" in b or "s2" in b:
        return "ESP32-S2"
    if "esp32c3" in b or "c3" in b:
        return "ESP32-C3"
    if "esp32c5" in b or "c5" in b:
        return "ESP32-C5"
    if "esp32c6" in b or "c6" in b:
        return "ESP32-C6"
    if "esp32p4" in b or "p4" in b:
        return "ESP32-P4"
    return "ESP32"


def pretty(env):
    name = env.replace("_", " ").replace("-", " ")
    return " ".join(w.upper() if len(w) <= 3 else w.capitalize() for w in name.split())


def main():
    found = {}
    for path in list((ROOT / "boards").rglob("*.ini")) + [ROOT / "platformio.ini"]:
        for env, board, src in envs_from(path):
            if env in found or env == "NewDeviceModel":
                continue
            found[env] = {
                "env": env,
                "label": pretty(env),
                "board": board,
                "chipFamily": chip_family(board, env),
            }

    boards = sorted(found.values(), key=lambda x: x["label"].lower())
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(boards, indent=2) + "\n", encoding="utf-8")
    OUT_WEB.parent.mkdir(parents=True, exist_ok=True)
    OUT_WEB.write_text(json.dumps(boards, indent=2) + "\n", encoding="utf-8")
    # Keep the static app catalog next to the page.
    (OUT_WEB.parent / "apps.json").write_text(
        (OUT.parent / "apps.json").read_text(encoding="utf-8"), encoding="utf-8"
    )
    print(f"wrote {len(boards)} boards to {OUT} and {OUT_WEB}")


if __name__ == "__main__":
    main()
