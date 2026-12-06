#!/usr/bin/env python3
"""Consistency checks for the custom builder manifests.

Run locally or in CI:

    python builder/check.py

Verifies that apps.json, boards.json and include/app_flags.h agree, that
dependencies and presets are valid, and that app IDs/flags are unique.
Exits non-zero with a list of problems.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
problems = []


def fail(msg):
    problems.append(msg)


def load(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception as exc:  # noqa: BLE001
        fail(f"{path.relative_to(ROOT)}: cannot read JSON ({exc})")
        return None


catalog = load(ROOT / "builder" / "apps.json")
boards = load(ROOT / "builder" / "boards.json")

apps = []
if isinstance(catalog, dict):
    apps = catalog.get("apps") or []
    if not isinstance(apps, list) or not apps:
        fail("apps.json: 'apps' must be a non-empty list")
else:
    fail("apps.json: top level must be an object")

ids = {}
flags = {}
for index, app in enumerate(apps):
    if not isinstance(app, dict):
        fail(f"apps.json: app #{index} is not an object")
        continue
    aid = app.get("id")
    if not aid or not isinstance(aid, str):
        fail(f"apps.json: app #{index} has no string id")
        continue
    if aid in ids:
        fail(f"apps.json: duplicate app id '{aid}'")
    ids[aid] = app
    for field in ("label", "group"):
        if not isinstance(app.get(field), str) or not app[field]:
            fail(f"apps.json: '{aid}' is missing '{field}'")
    flag = app.get("flag")
    if flag is not None:
        if not isinstance(flag, str) or not re.fullmatch(r"BRUCE_APP_[A-Z0-9_]+", flag):
            fail(f"apps.json: '{aid}' has an invalid flag '{flag}'")
        elif flag in flags:
            fail(f"apps.json: flag '{flag}' is used by both '{flags[flag]}' and '{aid}'")
        else:
            flags[flag] = aid
    if "default" in app and not isinstance(app["default"], bool):
        fail(f"apps.json: '{aid}' default must be a boolean")

# Locked apps must be defaults too, otherwise the UI would render them unchecked
# before it applies the lock.
for aid, app in ids.items():
    if app.get("locked") and not app.get("default"):
        fail(f"apps.json: locked app '{aid}' should also be default: true")

# requires: known ids, no self-reference, no cycles.
req_map = {}
for aid, app in ids.items():
    reqs = app.get("requires") or []
    if not isinstance(reqs, list):
        fail(f"apps.json: '{aid}' requires must be a list")
        continue
    req_map[aid] = []
    for req in reqs:
        if req == aid:
            fail(f"apps.json: '{aid}' requires itself")
        elif req not in ids:
            fail(f"apps.json: '{aid}' requires unknown app '{req}'")
        else:
            req_map[aid].append(req)


def deps_of(aid, seen=None):
    seen = seen or set()
    for req in req_map.get(aid, []):
        if req in seen:
            continue
        seen.add(req)
        deps_of(req, seen)
    return seen


for aid in ids:
    if aid in deps_of(aid):
        fail(f"apps.json: dependency cycle involving '{aid}'")

# Presets.
profiles = (catalog or {}).get("profiles") or []
profile_ids = set()
for profile in profiles:
    if not isinstance(profile, dict):
        fail("apps.json: profile is not an object")
        continue
    pid = profile.get("id")
    if not pid:
        fail("apps.json: profile without id")
        continue
    if pid in profile_ids:
        fail(f"apps.json: duplicate profile id '{pid}'")
    profile_ids.add(pid)
    if not profile.get("label"):
        fail(f"apps.json: profile '{pid}' has no label")
    sel = profile.get("apps")
    if not isinstance(sel, list):
        fail(f"apps.json: profile '{pid}' apps must be a list")
        continue
    if "all" in sel:
        continue
    for aid in sel:
        if aid not in ids:
            fail(f"apps.json: profile '{pid}' references unknown app '{aid}'")
    missing = sorted({r for aid in sel if aid in ids for r in req_map.get(aid, []) if r not in sel})
    if missing:
        fail(f"apps.json: profile '{pid}' is missing dependencies: {', '.join(missing)}")

if "base" not in profile_ids:
    fail("apps.json: missing the 'base' profile used as the default selection")

# Boards.
if not isinstance(boards, list) or not boards:
    fail("boards.json: must be a non-empty list")
else:
    envs = set()
    for board in boards:
        if not isinstance(board, dict):
            fail("boards.json: board entry is not an object")
            continue
        env = board.get("env")
        if not env:
            fail("boards.json: board without env")
            continue
        if env in envs:
            fail(f"boards.json: duplicate env '{env}'")
        envs.add(env)
        if not board.get("label"):
            fail(f"boards.json: '{env}' has no label")
        if not re.fullmatch(r"ESP32(-[A-Z0-9]+)?", str(board.get("chipFamily", ""))):
            fail(f"boards.json: '{env}' has an invalid chipFamily '{board.get('chipFamily')}'")

# app_flags.h must declare exactly the catalog flags.
header = ROOT / "include" / "app_flags.h"
if not header.is_file():
    fail("include/app_flags.h is missing")
else:
    text = header.read_text(encoding="utf-8")
    declared = set(re.findall(r"^#ifndef\s+(BRUCE_APP_[A-Z0-9_]+)", text, re.M))
    missing = sorted(set(flags) - declared)
    extra = sorted(declared - set(flags))
    if missing:
        fail("include/app_flags.h is missing: " + ", ".join(missing))
    if extra:
        fail("include/app_flags.h declares flags not in apps.json: " + ", ".join(extra))

# The static site copies of the manifests must match the sources.
for name in ("apps.json", "boards.json"):
    source = ROOT / "builder" / name
    copy = ROOT / "builder" / "web" / name
    if not copy.is_file():
        fail(f"builder/web/{name} is missing (run python builder/gen_boards.py)")
    elif source.is_file() and copy.read_bytes() != source.read_bytes():
        fail(f"builder/web/{name} is out of date (run python builder/gen_boards.py)")

if problems:
    print(f"{len(problems)} problem(s):")
    for p in problems:
        print(" - " + p)
    sys.exit(1)

print(f"OK: {len(apps)} apps, {len(profiles)} presets, {len(boards or [])} boards")
