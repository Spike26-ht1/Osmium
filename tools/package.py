import pathlib,sys,zipfile,struct,json
root=pathlib.Path(__file__).resolve().parents[1]
so=pathlib.Path(sys.argv[1]); data=so.read_bytes()
assert data[:6]==b'\x7fELF\x02\x01' and struct.unpack_from('<H',data,18)[0]==183
assert struct.unpack_from('<H',data,16)[0]==3
assert json.loads((root/'manifest.json').read_text())['entry']==so.name
dist=root/'dist';dist.mkdir(exist_ok=True)
with zipfile.ZipFile(dist/'Osmium-1.0-client-26-foundation-26.70-arm64.levipack','w',zipfile.ZIP_DEFLATED) as z:
 for p in (so,root/'manifest.json',root/'README.md',root/'LICENSE'): z.write(p,'Osmium/'+p.name)
 z.write(pathlib.Path(sys.argv[2]),'Osmium/DearImGui-LICENSE.txt')
 z.write(root/'third_party/Monocraft-OFL.txt','Osmium/Monocraft-OFL.txt')
 z.write(root/'third_party/3DParticlesVoxel-MIT.txt','Osmium/3DParticlesVoxel-MIT.txt')
with zipfile.ZipFile(dist/'Osmium-1.0-client-26-foundation-26.70-arm64.levipack') as z:
 assert z.testzip() is None and z.read('Osmium/'+so.name)==data
