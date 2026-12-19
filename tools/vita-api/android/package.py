from pathlib import Path
import sys, zipfile, struct, json
root = Path(__file__).resolve().parents[1]
repo = root.parents[1]
lib=Path(sys.argv[1])
data=lib.read_bytes()
assert data[:6]==b"\x7fELF\x02\x01"
assert struct.unpack_from("<HH",data,16)==(3,183)
assert json.loads((root/"android/manifest.json").read_text())["entry"]==lib.name
dest=Path(sys.argv[2])
dest.mkdir(parents=True,exist_ok=True)
package=dest/"VitaAPI-0.10.0-ARM64.levipack"
with zipfile.ZipFile(package,"w",zipfile.ZIP_DEFLATED) as z:
    for item in (lib,root/"android/manifest.json",root/"README.md",repo/"LICENSE"):
        z.write(item,"VitaAPI/"+item.name)
    z.write(root/"include/vita_api.h","VitaAPI/include/vita_api.h")
with zipfile.ZipFile(package) as z:
    assert z.testzip() is None
    assert z.read("VitaAPI/libVitaAPI.so")==data
print(package)
