#!/usr/bin/env python3
"""Generates data/catalog/options.json from the zshoptions(1) manual page.

Usage: tools/generate-options.py /usr/share/man/man1/zshoptions.1.gz

The catalog is versioned, so this script only runs when a new version of zsh
adds options. The text comes from the zsh manual; see THIRD_PARTY_NOTICES.md.
"""
import gzip
import json
import re
import sys
from pathlib import Path

OUTPUT = Path(__file__).resolve().parent.parent / "data" / "catalog" / "options.json"


def clean(line: str) -> str:
    """Removes the troff markup of one line."""
    line = re.sub(r"\\f[BIRP]", "", line)
    line = line.replace(r"\&", "").replace(r"\-", "-").replace(r"\e", "\\")
    return re.sub(r"`([^']*)'", r"'\1'", line)


def parse(text: str) -> list[dict]:
    """Returns the options in the order of the manual."""
    options: list[dict] = []
    category = ""
    current: dict | None = None
    expect_name = False
    active = False
    for raw in text.splitlines():
        if raw.startswith(".SH"):
            active = "DESCRIPTION OF OPTIONS" in raw
            current = None
            continue
        if not active:
            continue
        if raw.startswith(".SS"):
            category = clean(raw[3:]).strip().strip('"')
            current = None
        elif raw.startswith(".TP"):
            expect_name = True
        elif raw.startswith(".PP"):
            if current:
                current["description"] += "\n\n"
        elif raw.startswith("."):
            continue
        else:
            line = clean(raw)
            header = re.match(r"^([A-Z][A-Z_]+)((?:\s*\([^)]*\))*)((?:\s*<[A-Z]>)*)\s*$", line)
            if expect_name and header:
                current = {
                    "name": header[1],
                    "category": category,
                    "default": "<D>" in header[3] or "<Z>" in header[3],
                    "description": "",
                }
                options.append(current)
            elif current:
                separator = "" if current["description"].endswith(("\n", "")) and (
                    not current["description"] or current["description"].endswith("\n")) else " "
                current["description"] += separator + line.strip()
            expect_name = False
    for option in options:
        option["description"] = re.sub(r"\n{3,}", "\n\n", option["description"]).strip()
    return options


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    with gzip.open(sys.argv[1], "rt", encoding="utf-8", errors="replace") as page:
        options = parse(page.read())
    OUTPUT.write_text(json.dumps(options, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(options)} options written to {OUTPUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
