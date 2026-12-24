"""Build and check a first-install image from an ESP-IDF 5.4.1 build."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
build = root / "firmware/build-4848"
app = build / "pocket_tank.bin"
model = root / "model/out/model_q4.bin"
trailer = build / "model_trailer.bin"
out = build / "pocket-tank-4848.bin"
marker = b"PTBOARD\0s3rgb4848\0"
if not app.read_bytes()[0x120:].startswith(marker):
    sys.exit("Unexpected application board marker")
subprocess.run([sys.executable, str(root / "tools/model_trailer.py"),
                "--model", str(model), "--out", str(trailer), "--check"], check=True)
parts = [(0, build / "bootloader/bootloader.bin"),
         (0x8000, build / "partition_table/partition-table.bin"),
         (0x10000, app), (0x290000, model), (0xA8F000, trailer),
         (0xA90000, build / "ota_data_initial.bin")]
limits = [0x8000, 0x9000, 0x290000, 0xA8F000, 0xA90000, 0xA92000]
args = []
for (offset, path), limit in zip(parts, limits):
    if not 0 < path.stat().st_size <= limit - offset:
        sys.exit(f"Invalid size for {path}")
    args.extend([hex(offset), str(path)])
subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32s3",
                "merge_bin", "-o", str(out), *args], check=True)
image = out.read_bytes()
for offset, path in parts:
    if image[offset:offset + path.stat().st_size] != path.read_bytes():
        sys.exit(f"Image verification failed for {path}")
print(f"Verified {len(parts)} parts in {out}")
