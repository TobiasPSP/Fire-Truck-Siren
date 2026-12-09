"""Package an ESP32-S2 PlatformIO build for ESP Web Tools and localhost."""
import argparse
import ast
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
from zipfile import ZIP_DEFLATED, ZipFile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("config", type=Path)
parser.add_argument("envdump", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
config = json.loads(args.config.read_text(encoding="utf-8"))
assets = args.config.parent
output = args.output
output.mkdir(parents=True, exist_ok=False)
dump = args.envdump.read_text(encoding="utf-8-sig")
extra_images = re.search(r"'FLASH_EXTRA_IMAGES':\s*(\[.*?\])", dump, re.S)
if not extra_images or not re.search(r"'BOARD_MCU':\s*'esp32s2'", dump):
    raise SystemExit("Expected ESP32-S2 PlatformIO upload metadata")
extras = {int(offset, 0): Path(path) for offset, path in ast.literal_eval(extra_images.group(1))}
if set(extras) != {0x1000, 0x8000, 0xE000}:
    raise SystemExit("Unexpected S2 bootloader/partition/OTA flash layout")
app_offset = 0x10000
partition_table = extras[0x8000].read_bytes()
partition_entries = [
    struct.unpack_from("<HBBII", partition_table, i)
    for i in range(0, len(partition_table) - 31, 32)
]
app_slot = next((size for magic, kind, subtype, offset, size in partition_entries
                 if magic == 0x50AA and kind == 0 and subtype in (0x00, 0x10) and offset == app_offset), 0)
application = extras[0x1000].with_name("firmware.bin")
if not app_slot or not 0 < application.stat().st_size <= app_slot:
    raise SystemExit("Expected an application partition at 0x10000 large enough for the firmware")
files = sorted({**extras, app_offset: application}.items())
digest = hashlib.sha256()
for i, (offset, source) in enumerate(files):
    payload = source.read_bytes()
    if not payload or (i + 1 < len(files) and offset + len(payload) > files[i+1][0]):
        raise SystemExit(f"Empty or overlapping flash image: {source.name}")
    digest.update(struct.pack("<I", offset))
    digest.update(struct.pack("<I", len(payload)))
    digest.update(payload)
    if offset in (0x1000, app_offset):
        if len(payload) < 24 or payload[0] != 0xE9 or struct.unpack_from("<H", payload, 12)[0] != 2:
            raise SystemExit(f"Invalid ESP32-S2 image: {source.name}")

version = digest.hexdigest()[:16]
release = output / "firmware" / version
release.mkdir(parents=True)
parts = []
for offset, source in files:
    dest = release / source.name
    shutil.copyfile(source, dest)
    parts.append({"path": dest.relative_to(output).as_posix(), "offset": offset})

manifest = {"name": config["name"], "version": version, "new_install_prompt_erase": False,
            "builds": [{"chipFamily": "ESP32-S2", "improv": False, "parts": parts}]}
(output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
for name in ("index.html", "s2-mini.png"):
    shutil.copyfile(assets / "web" / name, output / name)

zip_name = config["zip"]
with ZipFile(output / zip_name, "w", ZIP_DEFLATED) as z:
    for name in ("index.html", "s2-mini.png", "manifest.json", *(part["path"] for part in parts)):
        z.write(output / name, name)
    for name in ("start.py", "Start installer.cmd"):
        z.write(assets / "launcher" / name, name)
with ZipFile(output / zip_name) as z:
    assert z.testzip() is None
print(f"Packaged {config['name']} {version}, including {zip_name}")

# Publish audio from the same checked-out source as the firmware. Keep the
# large demonstration WAVs out of the offline firmware-installer ZIP.
from render_demo import render_demo
render_demo(output)
shutil.copyfile(assets / "web" / "demo.html", output / "demo.html")
