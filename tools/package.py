import json
import pathlib
import shutil
import struct
import sys
import zipfile

root = pathlib.Path(__file__).resolve().parents[1]
so = pathlib.Path(sys.argv[1])
data = so.read_bytes()
manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))

# The loader package must be a 64-bit little-endian AArch64 shared object.
assert data[:6] == b"\x7fELF\x02\x01"
assert struct.unpack_from("<H", data, 16)[0] == 3
assert struct.unpack_from("<H", data, 18)[0] == 183
assert manifest["entry"] == so.name
assert manifest["version"] == "1.2.0"
assert manifest["icon"] == "pack_icon.png"
assert (root / manifest["icon"]).is_file()

# These components are compiled/embedded into the distributed native binary.
# Their license texts must accompany binary redistribution.
third_party_licenses = [
    root / "third_party/DearImGui-MIT.txt",
    root / "third_party/Monocraft-OFL.txt",
]
for license_path in third_party_licenses:
    assert license_path.is_file(), f"Missing third-party license: {license_path}"

dist = root / "dist"
dist.mkdir(exist_ok=True)
stem = f"Osmium-{manifest['version']}-26.71-arm64"
package = dist / f"{stem}.mcmod"

with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
    for path in (so, root / "manifest.json", root / "README.md",
                 root / "LICENSE", root / manifest["icon"]):
        archive.write(path, f"Osmium/{path.name}")
    # Keep the archive flat: notices live beside LICENSE, not in third_party/.
    for license_path in third_party_licenses:
        archive.write(license_path, f"Osmium/{license_path.name}")

with zipfile.ZipFile(package) as archive:
    assert archive.testzip() is None
    assert archive.read(f"Osmium/{so.name}") == data
    packaged_manifest = json.loads(archive.read("Osmium/manifest.json"))
    assert packaged_manifest["version"] == manifest["version"]
    assert packaged_manifest["icon"] == manifest["icon"]
    assert f"Osmium/{manifest['icon']}" in archive.namelist()
    assert "Osmium/LICENSE" in archive.namelist()
    for license_path in third_party_licenses:
        assert f"Osmium/{license_path.name}" in archive.namelist()
    assert not any(name.startswith("Osmium/third_party/") for name in archive.namelist())

# The terrain-atlas registration must be installed as a resource pack,
# separately from the native .levipack module. It references the vanilla
# texture path and intentionally does not redistribute Mojang texture files.
resource_pack = root / "resource_packs" / "OsmiumChestTerrainAtlas"
resource_manifest = json.loads((resource_pack / "manifest.json").read_text(encoding="utf-8"))
terrain_textures = json.loads(
    (resource_pack / "textures" / "terrain_texture.json").read_text(encoding="utf-8")
)
assert resource_manifest["format_version"] == 2
assert len(resource_manifest["header"]["uuid"]) == 36
assert terrain_textures["texture_name"] == "atlas.terrain"
assert terrain_textures["texture_data"]["osmium_bbe_chest"]["textures"] == "textures/entity/chest/normal"

mcpack = dist / "Osmium-BBE-Chest-Atlas-26.71.mcpack"
with zipfile.ZipFile(mcpack, "w", zipfile.ZIP_DEFLATED) as archive:
    for path in sorted(resource_pack.rglob("*")):
        if path.is_file():
            archive.write(path, path.relative_to(resource_pack).as_posix())

with zipfile.ZipFile(mcpack) as archive:
    assert archive.testzip() is None
    assert "manifest.json" in archive.namelist()
    assert "textures/terrain_texture.json" in archive.namelist()
    packaged_atlas = json.loads(archive.read("textures/terrain_texture.json"))
    assert "osmium_bbe_chest" in packaged_atlas["texture_data"]

# Levi Launcher accepts the same package payload under either extension.
shutil.copyfile(package, dist / f"{stem}.levipack")
