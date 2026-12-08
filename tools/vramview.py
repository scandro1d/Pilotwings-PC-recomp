# vramview.py dump.vram out.png WORDADDR BPP [ntiles] [palette]: render tiles from a test dump
import sys, struct
from PIL import Image
d = open(sys.argv[1], 'rb').read()
vram = d[:0x10000]; cg = struct.unpack('<256H', d[0x10000:0x10200])
base = int(sys.argv[3], 16) * 2; bpp = int(sys.argv[4]); n = int(sys.argv[5]) if len(sys.argv) > 5 else 512
pal = int(sys.argv[6]) if len(sys.argv) > 6 else 0
cols = 16; im = Image.new('RGB', (cols * 8, (n + cols - 1) // cols * 8))
def col(i):
    c = cg[i]; return ((c & 31) * 8, ((c >> 5) & 31) * 8, ((c >> 10) & 31) * 8)
for t in range(n):
    o = base + t * 8 * bpp
    for y in range(8):
        for x in range(8):
            v = 0
            for p in range(bpp):
                b = vram[(o + (p // 2) * 16 + y * 2 + (p & 1)) & 0xffff]
                v |= ((b >> (7 - x)) & 1) << p
            im.putpixel(((t % cols) * 8 + x, (t // cols) * 8 + y), col(pal * (1 << bpp) + v) if v else (255, 0, 255))
im = im.resize((im.width * 3, im.height * 3), Image.NEAREST); im.save(sys.argv[2])
