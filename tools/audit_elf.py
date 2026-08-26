#!/usr/bin/env python3
"""Reject unexpected mutation, controller, TCP, and HTTP calls in the Wii ELF."""

from __future__ import annotations

import argparse
import re
import subprocess


FORBIDDEN = (
    "ISFS_Write",
    "ISFS_Delete",
    "ISFS_Rename",
    "ISFS_CreateFile",
    "ISFS_CreateDir",
    "ISFS_SetAttr",
    "ISFS_Format",
    "CONF_SaveChanges",
    "ES_AddTitleStart",
    "ES_AddContentStart",
    "ES_DeleteTitle",
    "ES_DeleteTitleContent",
    "IOS_ReloadIOS",
    "WPAD_Init",
    "net_connect",
    "net_send",
    "net_recv",
)


def forbidden_calls(disassembly: str) -> list[str]:
    calls = []
    for symbol in FORBIDDEN:
        pattern = rf"\bbl\b[^\n]*<{re.escape(symbol)}(?:\+0x[0-9a-f]+)?>"
        if re.search(pattern, disassembly):
            calls.append(symbol)
    return calls


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf")
    parser.add_argument("--objdump", default="powerpc-eabi-objdump")
    args = parser.parse_args()
    output = subprocess.check_output([args.objdump, "-dr", args.elf], text=True)
    calls = forbidden_calls(output)
    if calls:
        print("Forbidden linked calls: " + ", ".join(calls))
        return 1
    print("ELF safety audit passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
