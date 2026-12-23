import json
import pathlib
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
assert manifest["version"] == "1.1.0-rc2"
assert imgui_license.is_file()

dist = root / "dist"
dist.mkdir(exist_ok=True)
package = dist / f"Osmium-{manifest['version']}-26.71-arm64.levipack"

with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
    for path in (so, root / "manifest.json", root / "README.md", root / "LICENSE"):
        archive.write(path, f"Osmium/{path.name}")
    archive.write(imgui_license, "Osmium/DearImGui-LICENSE.txt")
    archive.write(root / "third_party/Monocraft-OFL.txt", "Osmium/Monocraft-OFL.txt")
    archive.write(root / "third_party/3DParticlesVoxel-MIT.txt", "Osmium/3DParticlesVoxel-MIT.txt")

with zipfile.ZipFile(package) as archive:
    assert archive.testzip() is None
    assert archive.read(f"Osmium/{so.name}") == data
    packaged_manifest = json.loads(archive.read("Osmium/manifest.json"))
    assert packaged_manifest["version"] == manifest["version"]
