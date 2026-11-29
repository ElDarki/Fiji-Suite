#!/usr/bin/env python3
"""Fails when the built plugin uses one of its own functions that nothing defines.

Windows refuses to link such a plugin, but on Linux a shared library may leave symbols for OBS to resolve at load
time (OBS's own frontend functions are left that way on purpose), so a missing plugin function only shows up when
OBS calls it. This runs nm on the built module and flags undefined symbols that are the plugin's: free functions
named fiji_* and anything in the fiji:: namespace.

Usage: check-undefined.py path/to/fiji-suite.so
"""
import re
import subprocess
import sys

OURS = re.compile(r"^(fiji_\w+\(|fiji::)")


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = subprocess.run(["nm", "-uC", sys.argv[1]], capture_output=True, text=True, check=True).stdout
    missing = []
    for line in out.splitlines():
        name = line.split(maxsplit=1)[-1].strip()
        if OURS.match(name):
            missing.append(name)
    for name in missing:
        print(f"UNDEFINED: {name} is used but defined nowhere in the plugin")
    print("undefined symbols: none of the plugin's" if not missing else f"undefined symbols: {len(missing)} of the plugin's")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
