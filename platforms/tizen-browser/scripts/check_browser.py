#!/usr/bin/env python3
"""Static validation for the standalone Samsung Tizen browser WGT."""
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "app"
required = [
    APP / "config.xml",
    APP / "index.html",
    APP / "browser.css",
    APP / "browser.js",
]
missing = [str(path.relative_to(ROOT)) for path in required if not path.is_file()]
if missing:
    print("Missing browser app files: " + ", ".join(missing), file=sys.stderr)
    sys.exit(1)

try:
    widget = ET.parse(APP / "config.xml").getroot()
except ET.ParseError as exc:
    print("Invalid config.xml: " + str(exc), file=sys.stderr)
    sys.exit(1)

ns = {
    "w": "http://www.w3.org/ns/widgets",
    "t": "http://tizen.org/ns/widgets",
}
if widget.tag != "{http://www.w3.org/ns/widgets}widget":
    raise SystemExit("config.xml root must be a W3C widget")
if widget.find("w:content", ns) is None or widget.find("w:content", ns).get("src") != "index.html":
    raise SystemExit("config.xml must launch index.html")
application = widget.find("t:application", ns)
if application is None or application.get("required_version") != "5.5":
    raise SystemExit("Tizen application must target Tizen 5.5 or newer")
if widget.find("t:profile[@name='tv-samsung']", ns) is None:
    raise SystemExit("Samsung TV profile is missing")

html = (APP / "index.html").read_text(encoding="utf-8")
for asset in ("browser.css", "browser.js"):
    if asset not in html:
        raise SystemExit("index.html does not reference " + asset)
js = (APP / "browser.js").read_text(encoding="utf-8")
for required_api in ("RTCPeerConnection", "WebAssembly", "getGamepads", "localStorage"):
    if required_api not in js:
        raise SystemExit("Browser diagnostics omit " + required_api)
print("Tizen browser WGT static checks passed")
