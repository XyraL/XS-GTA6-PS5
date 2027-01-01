#!/usr/bin/env python3
"""Put Lua scripts into a copy of the installer, which writes them into the menu's folder on the console.

    pack_scripts.py --installer build/installer.elf --out heist.elf heist.lua
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

MAGIC = b"OL SCRIPT PACK 1"
MOST_TEXT = 0x48000  # as in base/installer/pack.hpp
MOST_SCRIPT = 0x40000
HEADER = struct.Struct("<16sII")


def pack(scripts: list[tuple[str, bytes]]) -> bytes:
    """What goes into the installer: the header and the scripts, without the zeros behind them."""
    text = b""
    for name, content in scripts:
        if not re.fullmatch(r"[^./\\\x00-\x1f][^/\\\x00-\x1f]*\.lua", name) or len(name.encode()) > 51:
            raise ValueError(f"{name!r} cannot be the name of a script")
        if len(content) > MOST_SCRIPT:
            raise ValueError(f"{name} is larger than 256 KB")
        if b"\x1bLua" == content[:4]:
            raise ValueError(f"{name} is compiled, and only texts work")
        text += name.encode() + b"\0" + struct.pack("<I", len(content)) + content
    if not scripts:
        raise ValueError("there are no scripts")
    if len(text) > MOST_TEXT:
        raise ValueError("the scripts are larger than 288 KB together")
    return HEADER.pack(MAGIC, len(scripts), len(text)) + text


def fill(installer: bytes, content: bytes) -> bytes:
    place = installer.find(MAGIC)
    if place < 0 or installer.find(MAGIC, place + 1) >= 0:
        raise ValueError("this is not the installer")
    room = HEADER.size + MOST_TEXT
    if place + room > len(installer):
        raise ValueError("the installer is cut off")
    return installer[:place] + content + bytes(room - len(content)) + installer[place + room :]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--installer", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("scripts", type=Path, nargs="+")
    args = parser.parse_args()
    try:
        content = pack([(path.name, path.read_bytes()) for path in args.scripts])
        args.out.write_bytes(fill(args.installer.read_bytes(), content))
    except (OSError, ValueError) as error:
        sys.exit(f"error: {error}")


if __name__ == "__main__":
    main()
