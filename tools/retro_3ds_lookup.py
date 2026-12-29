#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Match a Cara 3DS probe against a local RetroAchievements GameList export."""
import argparse
import json
from pathlib import Path
import re
import sys


def game_hash(value):
    if not isinstance(value, str) or not re.fullmatch(r"[0-9a-fA-F]{32}", value):
        raise ValueError("Expected a 32-digit hexadecimal RetroAchievements hash")
    return value.lower()


def lookup(catalog, probe):
    if not isinstance(probe, dict) or probe.get("console_id") != 62:
        raise ValueError("Expected a Nintendo 3DS probe")
    target = game_hash(probe.get("game_hash"))
    if not isinstance(catalog, list):
        raise ValueError("Expected the HTTP JSON array from API_GetGameList")

    matches = {}
    missing = 0
    for entry in catalog:
        if not isinstance(entry, dict) or entry.get("ConsoleID") != 62:
            raise ValueError("Expected only Nintendo 3DS games in the catalog")
        hashes = entry.get("Hashes")
        if hashes is None or hashes == []:
            missing += 1
            continue
        if not isinstance(hashes, list):
            raise ValueError("Expected an array of game hashes")
        if target not in {game_hash(item) for item in hashes}:
            continue
        game_id = entry.get("ID")
        title = entry.get("Title")
        count = entry.get("NumAchievements")
        if type(game_id) is not int or game_id <= 0 or not isinstance(title, str) or not title.strip():
            raise ValueError("Missing game ID or title")
        if count is not None and (type(count) is not int or count < 0):
            raise ValueError("Invalid achievement count")
        match = {"id": game_id, "title": title, "achievements": count,
                 "url": f"https://retroachievements.org/game/{game_id}"}
        if game_id in matches and matches[game_id] != match:
            raise ValueError("Conflicting entries for the same game ID")
        matches[game_id] = match

    if missing == len(catalog):
        status = "no_hashes"
    elif not matches:
        status = "not_in_export"
    elif len(matches) > 1:
        status = "ambiguous"
    else:
        status = "matched"
    return {"status": status, "rows_without_hashes": missing,
            "matches": [matches[key] for key in sorted(matches)]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path, help="3DS GameList JSON with hashes")
    parser.add_argument("probe", nargs="?", type=Path, help="retro_3ds JSON (default stdin)")
    args = parser.parse_args()
    try:
        rows = json.loads(args.catalog.read_bytes())
        probe = json.loads(args.probe.read_bytes()) if args.probe else json.load(sys.stdin)
        print(json.dumps(lookup(rows, probe)))
    except (OSError, ValueError, RecursionError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
