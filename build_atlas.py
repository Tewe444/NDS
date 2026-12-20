#!/usr/bin/env python3
"""Baut aus dem Texture-Pack einen 128x128 Atlas (8x8 Kacheln a 16x16) fuer Quaderland DS
und schreibt source/atlas_pack.h (RGB15 + Bit15, wie libnds GL_RGB es erwartet)."""
import sys
from PIL import Image
TP = sys.argv[1]; OUT = sys.argv[2]
T = TP + "/assets/minecraft/textures/"
GRASS = (110, 190, 70); FOLIAGE = (80, 170, 40)

def load(p):
    return Image.open(T + p + ".png").convert("RGBA")
def first(im):                      # animierte Streifen: erstes Bild
    return im.crop((0, 0, 16, 16))
def tint(im, col):                  # Graustufen * Farbe
    px = im.load(); o = Image.new("RGBA", im.size)
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            o.putpixel((x, y), (r * col[0] // 255, g * col[1] // 255, b * col[2] // 255, a))
    return o
def over(bg, fg):
    o = bg.copy(); o.alpha_composite(fg); return o
def solid(col): return Image.new("RGBA", (16, 16), col + (255,))

grass_top = tint(load("block/grass_block_top"), GRASS)
dirt = load("block/dirt")
grass_side = over(dirt, tint(load("block/grass_block_side_overlay"), GRASS))
leaves = over(solid((30, 70, 15)), tint(load("block/oak_leaves"), FOLIAGE))

def head(path, mode="RGBA"):        # Gesicht (8,8)-(16,16) der Kopf-Textur
    im = load(path); return im.crop((8, 8, 16, 16)).resize((16, 16), Image.NEAREST)

tiles = {
    0: solid((0, 0, 0)),
    1: grass_top, 2: grass_side, 3: dirt,
    4: load("block/stone"),
    5: load("block/oak_log_top"), 6: load("block/oak_log"),
    7: leaves, 8: load("block/oak_planks"), 9: load("block/sand"),
    10: load("block/netherrack"), 11: first(load("block/magma")),
    12: load("block/end_stone"), 13: load("block/crying_obsidian"),
    14: head("entity/creeper/creeper"),
    15: head("entity/enderman/enderman"),
}
atlas = Image.new("RGBA", (128, 128), (0, 0, 0, 255))
for t, im in tiles.items():
    im = over(solid((0, 0, 0)), im)           # keine Transparenz (GL_RGB)
    atlas.paste(im, ((t % 8) * 16, (t // 8) * 16))
atlas.save(OUT + "/atlas_preview.png")
px = atlas.load(); vals = []
for y in range(128):
    for x in range(128):
        r, g, b, _ = px[x, y]
        vals.append((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000)
with open(OUT + "/atlas_pack.h", "w") as f:
    f.write("// automatisch erzeugt von build_atlas.py (Classique-Texture-Pack) - nicht von Hand aendern\n")
    f.write("static const u16 atlas_pack[128 * 128] = {\n")
    for i in range(0, len(vals), 16):
        f.write("    " + ",".join("0x%04X" % v for v in vals[i:i+16]) + ",\n")
    f.write("};\n")
print("ok", len(vals))
