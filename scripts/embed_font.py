import pathlib, sys
source,output=map(pathlib.Path,sys.argv[1:3])
data=source.read_bytes()
assert 12<len(data)<4*1024*1024 and data[:4] in (b"\x00\x01\x00\x00",b"OTTO")
output.parent.mkdir(parents=True,exist_ok=True)
output.write_text("#pragma once\ninline constexpr unsigned char osmium_font_data[]={\n"+",\n".join(",".join(str(x) for x in data[i:i+32]) for i in range(0,len(data),32))+"\n};\n")
