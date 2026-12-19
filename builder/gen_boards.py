#!/usr/bin/env python3
"""Generate the builder board manifest from PlatformIO envs.

Some envs (the CYD family, for instance) do not declare `board =` directly;
they use `extends =`. Resolve those chains so every flashable board appears in
the builder.
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "builder" / "boards.json"
OUT_WEB = ROOT / "builder" / "web" / "boards.json"

# Launcher images are not full Bruce firmware and must not be offered.
SKIP_PREFIXES = ("LAUNCHER_",)
SKIP_ENVS = {"NewDeviceModel"}

# Friendlier labels for special builder targets.
LABEL_OVERRIDES = {
    "lilygo-t-embed-cc1101-dual": "Lilygo T-Embed CC1101 + LTE Scanner (dual boot)",
}


def parse_sections(path: Path):
    """Return {section_name: {key: value}} for one ini file."""
    sections = {}
    current = None
    for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        header = re.match(r"^\s*\[([^\]]+)\]", line)
        if header:
            current = header.group(1).strip()
            sections.setdefault(current, {})
            continue
        if current is None or line.lstrip().startswith(";"):
            continue
        item = re.match(r"^\s*([A-Za-z0-9_.\-]+)\s*=\s*(.*)$", line)
        if item:
            sections[current][item.group(1).strip()] = item.group(2).strip()
    return sections


def resolve_board(name, sections, seen=None):
    """Follow `extends` (which may be a comma list) until a board is found."""
    seen = seen or set()
    if name in seen:
        return ""
    seen.add(name)
    section = sections.get(name) or sections.get("env:" + name) or {}
    board = section.get("board", "").split(";")[0].strip()
    if board:
        return board
    extends = section.get("extends", "")
    for part in extends.split(","):
        part = part.strip()
        if not part:
            continue
        board = resolve_board(part, sections, seen)
        if board:
            return board
    return ""


def resolve_setting(name, key, sections, seen=None):
    """Follow `extends` and return the first non-empty value for `key`."""
    seen = seen or set()
    if name in seen:
        return ""
    seen.add(name)
    section = sections.get(name) or sections.get("env:" + name) or {}
    value = section.get(key, "").split(";")[0].strip()
    if value:
        return value
    for part in section.get("extends", "").split(","):
        part = part.strip()
        if not part:
            continue
        value = resolve_setting(part, key, sections, seen)
        if value:
            return value
    return ""


def partition_file(name):
    """Locate a partition CSV: repo root, board dirs, then PlatformIO packages."""
    if not name:
        return None
    candidates = [ROOT / name]
    candidates += list((ROOT / "boards").rglob(Path(name).name))
    home = Path.home() / ".platformio" / "packages"
    if home.is_dir():
        candidates += list(home.glob("*/tools/partitions/" + Path(name).name))
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    return None


def partition_info(csv_path):
    """Return (factory app size, end of the partition table) in bytes."""
    if not csv_path:
        return 0, 0
    app_size = 0
    end = 0
    try:
        for line in csv_path.read_text(encoding="utf-8", errors="ignore").splitlines():
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            cols = [c.strip() for c in line.split(",")]
            if len(cols) < 5:
                continue
            try:
                offset = int(cols[3], 16)
                size = int(cols[4], 16)
            except ValueError:
                continue
            end = max(end, offset + size)
            if cols[1] == "app" and not app_size:
                app_size = size
    except OSError:
        pass
    return app_size, end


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
    files = list((ROOT / "boards").rglob("*.ini")) + [ROOT / "platformio.ini"]

    sections = {}
    for path in files:
        for name, values in parse_sections(path).items():
            sections.setdefault(name, values)

    found = {}
    for name in sections:
        if not name.startswith("env:"):
            continue
        env = name[4:].strip()
        if not env or env in SKIP_ENVS or env.startswith(SKIP_PREFIXES):
            continue
        board = resolve_board(name, sections)
        if not board:
            continue
        partition_name = resolve_setting(name, "board_build.partitions", sections)
        app_size, flash_required = partition_info(partition_file(partition_name))
        flash_size = resolve_setting(name, "board_upload.flash_size", sections)
        entry = {
            "env": env,
            "label": LABEL_OVERRIDES.get(env) or pretty(env),
            "board": board,
            "chipFamily": chip_family(board, env),
        }
        if app_size:
            entry["appPartition"] = app_size
        if flash_required:
            entry["flashRequired"] = flash_required
        if flash_size:
            try:
                entry["flashSize"] = int(flash_size)
            except ValueError:
                pass
        found[env] = entry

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
