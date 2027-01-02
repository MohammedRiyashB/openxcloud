#!/usr/bin/env python3
"""Finalize Tizen Studio CLI profile password entries for container packaging."""
from pathlib import Path

path = Path("/home/builder/tizen-studio-data/profile/profiles.xml")
if not path.is_file():
    raise SystemExit("Tizen security profile file was not created: " + str(path))

text = path.read_text(encoding="utf-8")
replacements = (
    (
        'password="/home/builder/tizen-studio-data/keystore/author/OpenXCloudDev.pwd"',
        'password="sMzDBD3xEgns5mAWd1rY3w=="',
    ),
    (
        'password="/home/builder/tizen-studio/tools/certificate-generator/certificates/distributor/tizen-distributor-signer.pwd"',
        'password="Vy63flx5JBMc5GA4iEf8oFy+8aKE7FX/+arrDcO4I5k="',
    ),
)
for old, new in replacements:
    if old not in text and new not in text:
        raise SystemExit("Expected Tizen profile password entry was not found")
    text = text.replace(old, new)
path.write_text(text, encoding="utf-8")
print("Tizen security profile prepared")
