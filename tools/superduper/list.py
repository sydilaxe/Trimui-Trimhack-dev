#!/usr/bin/env python3
"""The things to export for a NetHack's tile list, as JSON (see README.md):
usage: list.py NETHACK_DIR DATA_TXT > list.json"""
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tileset"))
import tilenames  # noqa: E402

if __name__ == "__main__":
    nh, data = sys.argv[1:3]
    print(json.dumps(tilenames.wanted(nh, data), indent=0))
