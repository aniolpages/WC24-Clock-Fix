#!/usr/bin/env python3
"""Validate release metadata and create the Open Shop Channel archive."""

from __future__ import annotations

import argparse
import hashlib
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path


ARCHIVE_DIRECTORY = "WC24-Clock-Fix"
RELEASE_FILES = ("boot.dol", "icon.png", "meta.xml")
SEMANTIC_TAG = re.compile(r"^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
ZIP_TIMESTAMP = (1980, 1, 1, 0, 0, 0)


def validate_tag(tag: str, meta_path: Path) -> str:
    match = SEMANTIC_TAG.fullmatch(tag)
    if not match:
        raise ValueError(f"invalid release tag {tag!r}; expected vMAJOR.MINOR.PATCH")
    version_element = ET.parse(meta_path).getroot().find("version")
    if version_element is None or not version_element.text:
        raise ValueError("meta.xml does not contain a version")
    version = version_element.text.strip()
    tag_version = tag[1:]
    if tag_version != version:
        raise ValueError(
            f"release tag {tag} does not match meta.xml version {version}"
        )
    return version


def zip_info(name: str, mode: int) -> zipfile.ZipInfo:
    info = zipfile.ZipInfo(name, ZIP_TIMESTAMP)
    info.create_system = 3
    info.external_attr = mode << 16
    info.compress_type = zipfile.ZIP_DEFLATED
    return info


def package(source: Path, archive: Path) -> Path:
    missing = [name for name in RELEASE_FILES if not (source / name).is_file()]
    if missing:
        raise ValueError("missing release files: " + ", ".join(missing))
    archive.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "w", compresslevel=9) as output:
        output.writestr(zip_info(f"{ARCHIVE_DIRECTORY}/", 0o40755), b"")
        for name in RELEASE_FILES:
            mode = 0o100755 if name == "boot.dol" else 0o100644
            output.writestr(
                zip_info(f"{ARCHIVE_DIRECTORY}/{name}", mode),
                (source / name).read_bytes(),
            )
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    checksum = archive.with_suffix(archive.suffix + ".sha256")
    checksum.write_text(f"{digest}  {archive.name}\n", encoding="ascii")
    return checksum


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    validate = commands.add_parser("validate-tag")
    validate.add_argument("tag")
    validate.add_argument("meta", type=Path)
    create = commands.add_parser("package")
    create.add_argument("source", type=Path)
    create.add_argument("archive", type=Path)
    return parser.parse_args()


def main() -> int:
    arguments = parse_arguments()
    try:
        if arguments.command == "validate-tag":
            version = validate_tag(arguments.tag, arguments.meta)
            print(f"Release version: {version}")
        else:
            checksum = package(arguments.source, arguments.archive)
            print(f"Created {arguments.archive} and {checksum}")
    except (OSError, ValueError, ET.ParseError, zipfile.BadZipFile) as error:
        print(f"release error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
