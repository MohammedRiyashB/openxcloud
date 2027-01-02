#!/usr/bin/env python3
"""Create a clean unsigned Samsung Tizen TV WGT without Tizen SDK signing.

A WGT is a ZIP archive with config.xml at its root. Apps2Samsung can apply
the user's own Samsung author/distributor certificate profile afterwards.
"""
from __future__ import annotations

import re
import stat
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1] / "app"
SIGNATURE_NAMES = {"author-signature.xml", "signature.xml"}
SIGNATURE_RE = re.compile(r"signature\\d+\\.xml$", re.IGNORECASE)
CERT_SUFFIXES = {
    ".p12", ".pfx", ".pem", ".key", ".crt", ".cer", ".der",
    ".jks", ".keystore", ".mobileprovision",
}
WIDGET_NS = "{http://www.w3.org/ns/widgets}"
TIZEN_NS = "{http://tizen.org/ns/widgets}"


def fail(message: str) -> "NoReturn":
    print(f"ERROR: {message}", file=sys.stderr)
    raise SystemExit(1)


def validate_manifest() -> tuple[str, str]:
    config = APP_DIR / "config.xml"
    if not config.is_file():
        fail("app/config.xml is missing")

    try:
        root = ET.parse(config).getroot()
    except ET.ParseError as exc:
        fail(f"config.xml is invalid XML: {exc}")

    if root.tag != WIDGET_NS + "widget":
        fail("config.xml root must be a W3C widget")

    application = root.find(TIZEN_NS + "application")
    if application is None:
        fail("config.xml is missing tizen:application")

    package_id = application.get("package", "")
    application_id = application.get("id", "")
    required_version = application.get("required_version", "")

    if not re.fullmatch(r"[A-Za-z0-9]{10}", package_id):
        fail("Tizen TV package ID must be exactly 10 alphanumeric characters")
    if not application_id.startswith(package_id + "."):
        fail("application ID must start with '<package ID>.'")
    if required_version != "5.5":
        fail("This build is intended for Tizen 5.5; required_version must be 5.5")

    content = root.find(WIDGET_NS + "content")
    if content is None or not content.get("src"):
        fail("config.xml is missing content src")
    content_path = (APP_DIR / content.get("src")).resolve()
    if APP_DIR.resolve() not in content_path.parents or not content_path.is_file():
        fail("config.xml content src does not resolve to a file inside app/")

    return package_id, application_id


def is_excluded(path: Path, relative: Path) -> bool:
    if any(part.startswith(".") for part in relative.parts):
        return True
    name = path.name.lower()
    if name in SIGNATURE_NAMES or SIGNATURE_RE.fullmatch(name):
        return True
    if path.suffix.lower() in CERT_SUFFIXES:
        return True
    if any(part.lower() == "meta-inf" for part in relative.parts):
        return True
    return False


def main() -> None:
    if len(sys.argv) != 2:
        fail("usage: package_unsigned_wgt.py <output.wgt>")

    output = Path(sys.argv[1]).resolve()
    if output.suffix.lower() != ".wgt":
        fail("output filename must end with .wgt")

    package_id, application_id = validate_manifest()
    files: list[tuple[Path, Path]] = []
    for path in sorted(APP_DIR.rglob("*")):
        if path.is_symlink():
            fail(f"symbolic links are not allowed in WGT: {path}")
        if not path.is_file():
            continue
        relative = path.relative_to(APP_DIR)
        if not is_excluded(path, relative):
            files.append((path, relative))

    names = {relative.as_posix() for _, relative in files}
    required = {"config.xml", "index.html", "browser.css", "browser.js"}
    missing = sorted(required - names)
    if missing:
        fail("required app files missing from package: " + ", ".join(missing))

    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for source, relative in files:
            info = zipfile.ZipInfo(relative.as_posix(), date_time=(2020, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            mode = stat.S_IMODE(source.stat().st_mode) or 0o644
            info.external_attr = (stat.S_IFREG | mode) << 16
            archive.writestr(info, source.read_bytes())

    with zipfile.ZipFile(output, "r") as archive:
        bad_member = archive.testzip()
        if bad_member:
            fail(f"WGT ZIP integrity check failed at: {bad_member}")
        packaged_names = set(archive.namelist())
        if "config.xml" not in packaged_names:
            fail("config.xml is not at the WGT archive root")
        forbidden = [
            name for name in packaged_names
            if Path(name).name.lower() in SIGNATURE_NAMES
            or SIGNATURE_RE.fullmatch(Path(name).name)
            or Path(name).suffix.lower() in CERT_SUFFIXES
            or any(part.lower() == "meta-inf" for part in Path(name).parts)
        ]
        if forbidden:
            fail("signing material found in unsigned WGT: " + ", ".join(sorted(forbidden)))

    print(f"Unsigned WGT created: {output}")
    print(f"Package ID: {package_id} ({len(package_id)} characters)")
    print(f"Application ID: {application_id}")
    print(f"Files packaged: {len(files)}")
    print("ZIP integrity: PASS")
    print("Signature files: NONE")
    print("Author/distributor certificates: NONE")
    print("Ready for Apps2Samsung signing with the user's certificate profile.")


if __name__ == "__main__":
    main()
