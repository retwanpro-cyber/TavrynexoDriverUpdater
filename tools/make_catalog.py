"""Builds a driver catalog entry (with SHA-256) from a local driver package.

Usage:
  python tools/make_catalog.py PACKAGE.zip --id nvidia-31.0.15.4633 --title "NVIDIA Display 31.0.15.4633" \
      --vendor NVIDIA --class Display --version 31.0.15.4633 --date 2026-11-01 \
      --hwid "PCI\\VEN_10DE&DEV_2504" --url https://your.host/PACKAGE.zip >> entry.json

Paste the printed object into the "drivers" array of your catalog JSON, host the catalog over HTTPS and put its URL
in %ProgramData%\\Tavrynexo\\DriverUpdater\\settings.ini:
  [Sources]
  CatalogUrl=https://your.host/catalog.json
"""
import argparse, hashlib, json, os

ap = argparse.ArgumentParser()
ap.add_argument("package")
ap.add_argument("--id", required=True); ap.add_argument("--title", required=True)
ap.add_argument("--vendor", default=""); ap.add_argument("--class", dest="cls", default="")
ap.add_argument("--version", required=True); ap.add_argument("--date", default="")
ap.add_argument("--hwid", action="append", required=True, help="hardware id, trailing * = prefix match")
ap.add_argument("--url", required=True)
a = ap.parse_args()

h = hashlib.sha256()
with open(a.package, "rb") as f:
    for chunk in iter(lambda: f.read(1 << 20), b""):
        h.update(chunk)
ext = os.path.splitext(a.package)[1].lower().lstrip(".")
print(json.dumps({
    "id": a.id, "title": a.title, "vendor": a.vendor, "class": a.cls, "version": a.version, "date": a.date,
    "hardware_ids": a.hwid, "url": a.url, "sha256": h.hexdigest(),
    "type": "cab" if ext == "cab" else "zip",
    "size_mb": round(os.path.getsize(a.package) / 1048576, 1),
}, indent=2))
