import json,pathlib,sys,zipfile
root=pathlib.Path(__file__).resolve().parents[2]
library,output,imgui_license=map(pathlib.Path,sys.argv[1:4])
manifest=root/"packaging/levi/manifest.json"
meta=json.loads(manifest.read_text())
assert meta["version"]==(root/"VERSION").read_text().strip()=="1.0"
assert library.name==meta["entry"]=="osmium_mod.so"
output.parent.mkdir(parents=True,exist_ok=True)
with zipfile.ZipFile(output,"w",zipfile.ZIP_DEFLATED) as z:
    for source,name in [(manifest,"manifest.json"),(library,library.name),(root/"LICENSE","LICENSE"),(imgui_license,"DearImGui-LICENSE.txt"),(root/"third_party/BedrockTools-LICENSE.txt","BedrockTools-LICENSE.txt"),(root/"third_party/Monocraft-OFL.txt","Monocraft-OFL.txt")]:
        z.write(source,"osmium/"+name)
with zipfile.ZipFile(output) as z:
    assert z.testzip() is None
    assert "osmium/osmium_mod.so" in z.namelist()
    assert "osmium/libosmium.so" not in z.namelist()
print(output)
