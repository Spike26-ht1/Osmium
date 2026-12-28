"""Gera osmium_inject_payload.h: JS do painel + atlas (PNG em base64) + coordenadas oficiais.
Uso: python3 embed_payload.py <js> <atlas.png> <atlas.json> <saida.h>"""
import base64, json, sys
js_path, png_path, json_path, out = sys.argv[1:5]
js = open(js_path, encoding="utf-8").read()
png_b64 = base64.b64encode(open(png_path, "rb").read()).decode()
atlas = json.load(open(json_path, encoding="utf-8"))
sprites = {}
for entry in atlas:
    for k, v in entry["coordinates"].items():
        sprites[k.split("/")[-1]] = {"x": v["x"], "y": v["y"], "width": v["width"], "height": v["height"]}
prelude = (f"window.__OSMIUM_ATLAS__='data:image/png;base64,{png_b64}';"
           f"window.__OSMIUM_SPRITES__={json.dumps(sprites, separators=(',', ':'))};")
payload = prelude + "\n" + js
with open(out, "w", encoding="utf-8") as f:
    f.write("#pragma once\n// Gerado por tools/inject/embed_payload.py. Não editar à mão.\n")
    f.write('namespace osmium::inject {\nstatic const char kPayload[] = R"OSMPAYLOAD(' + payload + ')OSMPAYLOAD";\n}\n')
print("payload bytes:", len(payload), "sprites:", len(sprites))
