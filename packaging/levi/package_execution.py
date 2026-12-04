import json,pathlib,sys,zipfile
root=pathlib.Path(__file__).resolve().parents[2]
lib,out=map(pathlib.Path,sys.argv[1:3])
meta=json.loads((root/"packaging/levi/manifest.json").read_text())
assert meta["entry"]==lib.name=="osmium_mod.so"
assert meta["version"]==(root/"VERSION").read_text().strip()=="1.0"
out.parent.mkdir(parents=True,exist_ok=True)
with zipfile.ZipFile(out,"w",zipfile.ZIP_DEFLATED) as z:
    for p,n in [(lib,lib.name),(root/"packaging/levi/manifest.json","manifest.json"),(root/"LICENSE","LICENSE")]:
        z.write(p,"osmium/"+n)
with zipfile.ZipFile(out) as z:
    assert z.testzip() is None
    assert set(z.namelist())=={"osmium/osmium_mod.so","osmium/manifest.json","osmium/LICENSE"}
print(out)
