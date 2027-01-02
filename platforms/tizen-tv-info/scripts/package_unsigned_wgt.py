#!/usr/bin/env python3
"""Package TV Info Lab as a clean unsigned Samsung Tizen WGT."""
from __future__ import annotations
import re
import stat
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1] / "app"
WIDGET_NS = "{http://www.w3.org/ns/widgets}"
TIZEN_NS = "{http://tizen.org/ns/widgets}"
SIGNATURE_NAMES = {"author-signature.xml", "signature.xml"}
SIGNATURE_RE = re.compile(r"signature\d+\.xml$", re.IGNORECASE)
CERT_SUFFIXES = {".p12", ".pfx", ".pem", ".key", ".crt", ".cer", ".der", ".jks", ".keystore"}

def fail(message: str) -> "NoReturn":
    print("ERROR: " + message, file=sys.stderr)
    raise SystemExit(1)

def validate() -> tuple[str, str]:
    config = APP_DIR / "config.xml"
    if not config.is_file():
        fail("app/config.xml is missing")
    try:
        root = ET.parse(config).getroot()
    except ET.ParseError as exc:
        fail("Invalid config.xml: " + str(exc))
    if root.tag != WIDGET_NS + "widget":
        fail("config.xml root must be a W3C widget")
    app = root.find(TIZEN_NS + "application")
    if app is None:
        fail("Missing tizen:application")
    package_id = app.get("package", "")
    app_id = app.get("id", "")
    if not re.fullmatch(r"[A-Za-z0-9]{10}", package_id):
        fail("Tizen package ID must contain exactly 10 alphanumeric characters")
    if not app_id.startswith(package_id + "."):
        fail("Application ID must begin with package ID plus a dot")
    if app.get("required_version") != "5.5":
        fail("Target must remain Tizen 5.5")
    content = root.find(WIDGET_NS + "content")
    if content is None or not content.get("src"):
        fail("Missing widget content src")
    entry = (APP_DIR / content.get("src")).resolve()
    if APP_DIR.resolve() not in entry.parents or not entry.is_file():
        fail("Widget content src does not point to a file inside app/")
    return package_id, app_id

def main() -> None:
    if len(sys.argv) != 2:
        fail("usage: package_unsigned_wgt.py <output.wgt>")
    output = Path(sys.argv[1]).resolve()
    if output.suffix.lower() != ".wgt":
        fail("Output filename must end in .wgt")
    package_id, app_id = validate()
    required = {"config.xml", "index.html", "diagnostics.css", "diagnostics.js"}
    files = []
    for path in sorted(APP_DIR.rglob("*")):
        if path.is_symlink():
            fail("Symlinks are not allowed: " + str(path))
        if not path.is_file():
            continue
        relative = path.relative_to(APP_DIR)
        name = path.name.lower()
        if any(part.startswith(".") for part in relative.parts):
            continue
        if name in SIGNATURE_NAMES or SIGNATURE_RE.fullmatch(name):
            continue
        if path.suffix.lower() in CERT_SUFFIXES:
            continue
        if any(part.lower() == "meta-inf" for part in relative.parts):
            continue
        files.append((path, relative))
    names = {rel.as_posix() for _, rel in files}
    missing = sorted(required - names)
    if missing:
        fail("Required files missing: " + ", ".join(missing))
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for source, relative in files:
            info = zipfile.ZipInfo(relative.as_posix(), date_time=(2020, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            mode = stat.S_IMODE(source.stat().st_mode) or 0o644
            info.external_attr = (stat.S_IFREG | mode) << 16
            archive.writestr(info, source.read_bytes())
    with zipfile.ZipFile(output) as archive:
        bad = archive.testzip()
        if bad:
            fail("ZIP integrity failed: " + bad)
        package_names = set(archive.namelist())
        if "config.xml" not in package_names:
            fail("config.xml must be at the WGT root")
        for item in package_names:
            name = Path(item).name.lower()
            if name in SIGNATURE_NAMES or SIGNATURE_RE.fullmatch(name):
                fail("Signature file found: " + item)
            if Path(item).suffix.lower() in CERT_SUFFIXES:
                fail("Certificate/key material found: " + item)
            if any(part.lower() == "meta-inf" for part in Path(item).parts):
                fail("META-INF is not allowed in the unsigned package")
    print("Unsigned WGT created: " + str(output))
    print("Package ID: " + package_id + " (" + str(len(package_id)) + " chars)")
    print("Application ID: " + app_id)
    print("Files packaged: " + str(len(files)))
    print("ZIP integrity: PASS")
    print("Embedded signatures and certificates: NONE")

if __name__ == "__main__":
    main()
