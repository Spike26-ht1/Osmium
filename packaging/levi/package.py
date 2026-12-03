import json
import pathlib
import sys
import zipfile

root = pathlib.Path(__file__).resolve().parents[2]
library = pathlib.Path(sys.argv[1])
output = pathlib.Path(sys.argv[2])
manifest = root / "packaging/levi/manifest.json"
meta = json.loads(manifest.read_text())
assert meta["version"] == (root / "VERSION").read_text().strip() == "1.0"
assert library.name == meta["entry"]
output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as z:
    z.write(manifest, "osmium/manifest.json")
    z.write(library, "osmium/" + meta["entry"])
with zipfile.ZipFile(output) as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"osmium/manifest.json", "osmium/libosmium.so"}
print(output)
