import json
import pathlib
import shutil
import struct
import sys
import zipfile

root = pathlib.Path(__file__).resolve().parents[1]
so = pathlib.Path(sys.argv[1])
imgui_license = pathlib.Path(sys.argv[2])
data = so.read_bytes()
manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))

# The loader package must be a 64-bit little-endian AArch64 shared object.
assert data[:6] == b"\x7fELF\x02\x01"
assert struct.unpack_from("<H", data, 16)[0] == 3
assert struct.unpack_from("<H", data, 18)[0] == 183
assert manifest["entry"] == so.name
assert manifest["version"] == "1.1.0"
assert manifest["icon"] == "pack_icon.png"
assert (root / manifest["icon"]).is_file()
assert imgui_license.is_file()

dist = root / "dist"
dist.mkdir(exist_ok=True)
stem = f"Osmium-{manifest['version']}-26.71-arm64"
package = dist / f"{stem}.mcmod"

with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
    for path in (so, root / "manifest.json", root / "README.md",
                 root / "LICENSE", root / manifest["icon"]):
        archive.write(path, f"Osmium/{path.name}")
    archive.write(imgui_license, "Osmium/DearImGui-LICENSE.txt")
    archive.write(root / "third_party/Monocraft-OFL.txt", "Osmium/Monocraft-OFL.txt")

with zipfile.ZipFile(package) as archive:
    assert archive.testzip() is None
    assert archive.read(f"Osmium/{so.name}") == data
    packaged_manifest = json.loads(archive.read("Osmium/manifest.json"))
    assert packaged_manifest["version"] == manifest["version"]
    assert packaged_manifest["icon"] == manifest["icon"]
    assert f"Osmium/{manifest['icon']}" in archive.namelist()

# Levi Launcher accepts the same package payload under either extension.
shutil.copyfile(package, dist / f"{stem}.levipack")
