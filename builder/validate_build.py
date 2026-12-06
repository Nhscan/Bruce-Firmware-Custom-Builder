#!/usr/bin/env python3
"""Validate a custom builder request and emit PlatformIO build flags.

Environment:
  BOARD  - PlatformIO env from builder/boards.json
  APPS   - comma separated app ids, or "all"
Outputs:
  flags  - -D<APP_FLAG>=1/0 ... written to $GITHUB_OUTPUT
"""
import json
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG = json.loads((ROOT / "builder" / "apps.json").read_text(encoding="utf-8"))["apps"]
BOARDS = json.loads((ROOT / "builder" / "boards.json").read_text(encoding="utf-8"))

board = os.environ.get("BOARD", "").strip()
apps_raw = os.environ.get("APPS", "all").strip()

if not board:
    sys.exit("missing BOARD")
if not any(b["env"] == board for b in BOARDS):
    sys.exit(f"unknown board: {board}")

by_id = {a["id"]: a for a in CATALOG}

# Guard against drift between the catalog and include/app_flags.h: every
# catalog flag must be declared, and every declared BRUCE_APP_* flag must be
# selectable in the catalog (otherwise it can never be turned off).
import re

flags_header = (ROOT / "include" / "app_flags.h").read_text(encoding="utf-8")
declared = set(re.findall(r"^#ifndef\s+(BRUCE_APP_[A-Z0-9_]+)", flags_header, re.M))
catalog_flags = {a["flag"] for a in CATALOG if a.get("flag")}
if catalog_flags - declared:
    sys.exit("flags missing from include/app_flags.h: " + ", ".join(sorted(catalog_flags - declared)))
if declared - catalog_flags:
    sys.exit("flags not in builder/apps.json: " + ", ".join(sorted(declared - catalog_flags)))

if apps_raw == "all" or apps_raw == "":
    selected = set(by_id)
else:
    selected = {a.strip() for a in apps_raw.split(",") if a.strip()}
    unknown = selected - set(by_id)
    if unknown:
        sys.exit("unknown apps: " + ", ".join(sorted(unknown)))

# Locked apps are always part of the image.
for a in CATALOG:
    if a.get("locked"):
        selected.add(a["id"])

# Dependencies.
missing = {}
for aid in selected:
    for req in by_id[aid].get("requires", []):
        if req not in selected:
            missing.setdefault(aid, []).append(req)
if missing:
    parts = [f"{k} requires {', '.join(v)}" for k, v in missing.items()]
    sys.exit("missing dependencies: " + "; ".join(parts))

flags = []
for a in CATALOG:
    flag = a.get("flag")
    if not flag:
        continue
    flags.append(f"-D{flag}={'1' if a['id'] in selected else '0'}")

value = " ".join(flags)
out = os.environ.get("GITHUB_OUTPUT")
if out:
    with open(out, "a", encoding="utf-8") as f:
        f.write(f"flags={value}\n")
        f.write(f"apps={','.join(sorted(selected))}\n")
print(f"board={board}")
print(f"apps={','.join(sorted(selected))}")
print(f"flags={value}")
