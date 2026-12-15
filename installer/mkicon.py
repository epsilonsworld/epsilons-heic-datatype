#!/usr/bin/env python3
"""Draws the heic.datatype installer icon (original artwork, 4 Workbench colours) and writes Install.info."""
import struct, sys
from PIL import Image, ImageDraw
sys.path.insert(0, '.')
import icontool

W, H = 54, 46
# Workbench colours: 0 grey (background), 1 black, 2 white, 3 blue
im = Image.new('P', (W, H), 0)
d = ImageDraw.Draw(im)
# a photo print, slightly offset shadow
d.rectangle([7, 5, 47, 37], fill=1)
d.rectangle([5, 3, 45, 35], fill=2, outline=1)
d.rectangle([9, 7, 41, 27], fill=3, outline=1)          # picture area (sky)
d.polygon([(9, 27), (19, 15), (26, 22), (31, 17), (41, 27)], fill=1)   # hills
d.ellipse([33, 9, 38, 14], fill=2)                     # sun
# "HEIC" label: 4 tiny block letters under the picture
font = {
 'H': ["101","101","111","101","101"],
 'E': ["111","100","110","100","111"],
 'I': ["111","010","010","010","111"],
 'C': ["011","100","100","100","011"],
}
x0 = 13
for ch in "HEIC":
    for yy, row in enumerate(font[ch]):
        for xx, bit in enumerate(row):
            if bit == '1':
                im.putpixel((x0 + xx, 29 + yy), 1)
    x0 += 5
# down arrow (install) at the bottom right
d.polygon([(44, 33), (52, 33), (48, 41)], fill=3, outline=1)
d.rectangle([46, 27, 50, 33], fill=3, outline=1)

# planar data: 2 planes, rows padded to 16 bits
wpr = (W + 15) // 16
planes = []
for p in range(2):
    data = bytearray()
    for y in range(H):
        row = 0
        bits = bytearray(wpr * 2)
        for x in range(W):
            if (im.getpixel((x, y)) >> p) & 1:
                bits[x // 8] |= 0x80 >> (x % 8)
        data += bits
    planes.append(data)
imgdata = planes[0] + planes[1]
img_struct = struct.pack('>hhhhhIBBI', 0, 0, W, H, 2, 1, 3, 0, 0)

tmpl = open(sys.argv[1], 'rb').read()
hdr, images, dtype, deftool, tts, tail = icontool.parse(tmpl)
hdr = bytearray(hdr)
struct.pack_into('>hh', hdr, 12, W, H + 1)      # gadget width/height
struct.pack_into('>H', hdr, 16, 0x0004)         # GFLG_GADGIMAGE, complement when selected
struct.pack_into('>II', hdr, 22, 1, 0)          # GadgetRender, no SelectRender
out = icontool.build(hdr, img_struct + imgdata, 4, 'SYS:Utilities/Installer',
                     ['APPNAME=heic.datatype', 'MINUSER=AVERAGE'], b'')
open(sys.argv[2], 'wb').write(out)
im.convert('RGB').resize((W * 6, H * 6), Image.NEAREST).save('icon_preview.png')
pal = Image.open('icon_preview.png')
print('wrote', sys.argv[2], len(out))
