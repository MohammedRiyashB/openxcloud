#!/usr/bin/env python3
"""Validate the GFN-specific Samsung Tizen WGT identity and signing envelope."""
import argparse
import hashlib
import re
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

WIDGET_NS = "http://www.w3.org/ns/widgets"
TIZEN_NS = "http://tizen.org/ns/widgets"
EXPECTED_PACKAGE = "OpenXCGFN1"
EXPECTED_APP_ID = "OpenXCGFN1.OpenXCGFN1"
REQUIRED_MEMBERS = {
    "config.xml",
    "index.html",
    "platform.js",
    "xcloud-tizen.js",
    "xcloud-tizen.wasm",
    "xcloud-tizen.worker.js",
    "xcloud-tizen.data",
    "author-signature.xml",
    "signature1.xml",
}
REQUIRED_PRIVILEGES = {
    "http://tizen.org/privilege/internet",
    "http://tizen.org/privilege/tv.inputdevice",
    "http://tizen.org/privilege/tv.audio",
    "http://tizen.org/privilege/fullscreen",
    "http://developer.samsung.com/privilege/productinfo",
}


def validate(path: Path) -> dict:
    if not path.is_file() or path.stat().st_size == 0:
        raise ValueError(f"WGT missing or empty: {path}")
    with zipfile.ZipFile(path, "r") as archive:
        bad = archive.testzip()
        if bad:
            raise ValueError(f"corrupt WGT member: {bad}")
        names = set(archive.namelist())
        missing = sorted(REQUIRED_MEMBERS - names)
        if missing:
            raise ValueError("WGT missing required members: " + ", ".join(missing))
        for name in ("author-signature.xml", "signature1.xml"):
            if not archive.read(name).strip():
                raise ValueError(f"empty Tizen signature file: {name}")
        root = ET.fromstring(archive.read("config.xml"))
        if root.tag != f"{{{WIDGET_NS}}}widget":
            raise ValueError("config.xml root is not a Tizen Web Widget")
        app = root.find(f"{{{TIZEN_NS}}}application")
        if app is None:
            raise ValueError("config.xml has no tizen:application")
        package = app.attrib.get("package", "")
        app_id = app.attrib.get("id", "")
        if not re.fullmatch(r"[A-Za-z0-9]{10}", package):
            raise ValueError(f"Tizen package ID must be 10 alphanumeric characters, got {package!r}")
        if package != EXPECTED_PACKAGE or app_id != EXPECTED_APP_ID:
            raise ValueError(f"unexpected GFN package identity: {package!r} / {app_id!r}")
        if app.attrib.get("required_version") != "5.5":
            raise ValueError("GFN WGT must declare Tizen 5.5 as its minimum version")
        profile = root.find(f"{{{TIZEN_NS}}}profile")
        if profile is None or profile.attrib.get("name") != "tv-samsung":
            raise ValueError("GFN WGT must target the Samsung TV profile")
        privileges = {
            item.attrib.get("name", "")
            for item in root.findall(f"{{{TIZEN_NS}}}privilege")
        }
        missing_privileges = sorted(REQUIRED_PRIVILEGES - privileges)
        if missing_privileges:
            raise ValueError("GFN WGT missing privileges: " + ", ".join(missing_privileges))
        metadata = {
            item.attrib.get("key", ""): item.attrib.get("value", "")
            for item in root.findall(f"{{{TIZEN_NS}}}metadata")
        }
        if metadata.get("http://samsung.com/tv/metadata/use.game.mode") != "true":
            raise ValueError("Samsung TV Game Mode metadata is missing")
        if not (root.find(f"{{{WIDGET_NS}}}content") is not None
                and root.find(f"{{{WIDGET_NS}}}content").attrib.get("src") == "index.html"):
            raise ValueError("WGT content entry point is not index.html")
        version = root.attrib.get("version", "")
        if not re.fullmatch(r"\d+(\.\d+)*", version):
            raise ValueError(f"invalid WGT version: {version!r}")
    return {
        "file": path.name,
        "bytes": path.stat().st_size,
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "package": EXPECTED_PACKAGE,
        "app_id": EXPECTED_APP_ID,
        "minimum_tizen": "5.5",
        "signature_files": ["author-signature.xml", "signature1.xml"],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wgt", required=True, type=Path)
    args = parser.parse_args()
    try:
        result = validate(args.wgt)
    except (OSError, ValueError, zipfile.BadZipFile, ET.ParseError) as exc:
        parser.error(str(exc))
    print("GFN Tizen WGT validation passed")
    for key, value in result.items():
        print(f"{key}: {value}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
