#!/usr/bin/env python3
"""Integration tests for the release archive contract."""

from __future__ import annotations

import hashlib
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
RELEASE_TOOL = ROOT / "tools" / "release.py"


class ReleaseToolTests(unittest.TestCase):
    def run_tool(self, *arguments: object) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(RELEASE_TOOL), *(str(value) for value in arguments)],
            cwd=ROOT,
            text=True,
            capture_output=True,
            check=False,
        )

    def test_matching_semantic_version_tag_is_accepted(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            meta = Path(directory) / "meta.xml"
            meta.write_text(
                '<app version="1"><version>1.2.3</version></app>',
                encoding="utf-8",
            )

            result = self.run_tool("validate-tag", "v1.2.3", meta)

            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.strip(), "Release version: 1.2.3")

    def test_mismatched_version_tag_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            meta = Path(directory) / "meta.xml"
            meta.write_text(
                '<app version="1"><version>1.2.3</version></app>',
                encoding="utf-8",
            )

            result = self.run_tool("validate-tag", "v1.2.4", meta)

            self.assertNotEqual(result.returncode, 0)
            self.assertIn("does not match meta.xml version 1.2.3", result.stderr)

    def test_archive_has_the_open_shop_channel_layout(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            temporary = Path(directory)
            app = temporary / "app"
            app.mkdir()
            expected_contents = {
                "boot.dol": b"DOL fixture",
                "icon.png": b"PNG fixture",
                "meta.xml": b"<app/>",
            }
            for name, contents in expected_contents.items():
                (app / name).write_bytes(contents)
            archive = temporary / "WC24-Clock-Fix.zip"

            result = self.run_tool("package", app, archive)

            self.assertEqual(result.returncode, 0, result.stderr)
            with zipfile.ZipFile(archive) as release_zip:
                self.assertEqual(
                    release_zip.namelist(),
                    [
                        "WC24-Clock-Fix/",
                        "WC24-Clock-Fix/boot.dol",
                        "WC24-Clock-Fix/icon.png",
                        "WC24-Clock-Fix/meta.xml",
                    ],
                )
                for name, contents in expected_contents.items():
                    self.assertEqual(
                        release_zip.read(f"WC24-Clock-Fix/{name}"), contents
                    )
            checksum = archive.with_suffix(".zip.sha256")
            self.assertEqual(
                checksum.read_text(encoding="ascii"),
                f"{hashlib.sha256(archive.read_bytes()).hexdigest()}  "
                "WC24-Clock-Fix.zip\n",
            )


if __name__ == "__main__":
    unittest.main()
