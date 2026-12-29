#!/usr/bin/env python3
"""Select a release entry from the pinned Cara source tree."""
import argparse
import re
from pathlib import Path


def notes(text, tag=""):
    key = tag.removeprefix("v") if tag else "Latest changes"
    if tag and not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", key):
        raise ValueError(f"Expected a stable tag like v0.1.1, got {tag!r}")
    headings = list(re.finditer(r"^##[ \t]+(.+?)\s*$", text, re.MULTILINE))
    entries = {}
    for i, heading in enumerate(headings):
        name = heading[1].strip()
        if name in entries:
            raise ValueError(f"Duplicate changelog entry {name!r}")
        end = headings[i + 1].start() if i + 1 < len(headings) else len(text)
        entries[name] = text[heading.end():end].strip()
    body = entries.get(key, "")
    visible = re.sub(r"<!--.*?-->", "", body, flags=re.DOTALL)
    if not re.search(r"^- +\S", visible, re.MULTILINE):
        raise ValueError(f"Add a change under '## {key}' in CHANGELOG.md before publishing")
    title = f"What's new in Cara {key}" if tag else "Latest changes"
    return f"## {title}\n\n{body}\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", default="")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    changelog = Path(__file__).resolve().parents[1] / "CHANGELOG.md"
    args.output.write_text(notes(changelog.read_text(encoding="utf-8"), args.tag), encoding="utf-8")
