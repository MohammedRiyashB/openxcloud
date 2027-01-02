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
package_id = application.get("package", "") if application is not None else ""
app_id = application.get("id", "") if application is not None else ""
if len(package_id) != 10 or not package_id.isalnum():
    raise SystemExit("Samsung TV package ID must be exactly 10 alphanumeric characters")
if not app_id.startswith(package_id + "."):
    raise SystemExit("Tizen application ID must begin with <package ID>.")
if widget.find("t:profile[@name='tv-samsung']", ns) is None:
    raise SystemExit("Samsung TV profile is missing")
privileges = {node.get("name") for node in widget.findall("t:privilege", ns)}
if "http://tizen.org/privilege/internet" not in privileges:
    raise SystemExit("Internet privilege is missing")
if "http://tizen.org/privilege/application.launch" not in privileges:
    raise SystemExit("Application launch privilege is required for TV browser handoff")

html = (APP / "index.html").read_text(encoding="utf-8")
for asset in ("browser.css", "browser.js"):
    if asset not in html:
        raise SystemExit("index.html does not reference " + asset)
if 'id="openExternal"' not in html:
    raise SystemExit("External TV browser button is missing")
js = (APP / "browser.js").read_text(encoding="utf-8")
for required_api in ("RTCPeerConnection", "WebAssembly", "getGamepads", "localStorage",
                     "launchAppControl", "operation/view"):
    if required_api not in js:
        raise SystemExit("Browser diagnostics/navigation omit " + required_api)
print("Tizen browser WGT static checks passed")
