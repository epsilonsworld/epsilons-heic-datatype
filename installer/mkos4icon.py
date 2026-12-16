#!/usr/bin/env python3
"""Original OS4-style true-colour icons for the HEIC datatype package (all artwork drawn here).

  mkos4icon.py install <out.info>   installer script icon (project, default tool Installer)
  mkos4icon.py drawer  <out.info>   drawer icon for the package's main drawer
  mkos4icon.py readme  <out.info>   ReadMe text icon (project, default tool MultiView)

Writes a classic DiskObject (with a 4-colour planar fallback image) followed by an
OS 4 FORM ICON: FACE + two zlib-compressed 64x64 ARGB images (normal, selected).
"""
import math, struct, sys, zlib
import cairocffi as cairo
from PIL import Image, ImageFilter, ImageEnhance

S = 4            # drawn at 4x then reduced
N = 64

def surface():
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, N * S, N * S)
    c = cairo.Context(s); c.scale(S, S)
    return s, c

def to_pil(s):
    s.flush()
    im = Image.frombuffer('RGBA', (s.get_width(), s.get_height()), bytes(s.get_data()), 'raw', 'BGRa', 0, 1)
    return im.resize((N, N), Image.LANCZOS)

def rrect(c, x, y, w, h, r):
    c.new_sub_path()
    c.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    c.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    c.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    c.close_path()

def lin(x0, y0, x1, y1, *stops):
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for off, col in stops:
        g.add_color_stop_rgba(off, *col)
    return g

def shadow(im, dx=1.5, dy=2.0, blur=1.6, alpha=0.45):
    a = im.split()[3].filter(ImageFilter.GaussianBlur(blur))
    sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
    sh.putalpha(a.point(lambda v: int(v * alpha)))
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    out.alpha_composite(sh, (int(round(dx)), int(round(dy))))
    out.alpha_composite(im)
    return out

def photo(c, x, y, w, h, angle=0.0):
    """A photo print: white border, sky, hills, sun."""
    c.save()
    c.translate(x + w / 2, y + h / 2); c.rotate(angle); c.translate(-w / 2, -h / 2)
    rrect(c, 0, 0, w, h, 1.2)
    c.set_source(lin(0, 0, 0, h, (0, (1, 1, 1, 1)), (1, (0.9, 0.91, 0.93, 1)))); c.fill_preserve()
    c.set_source_rgba(0.55, 0.58, 0.62, 1); c.set_line_width(0.5); c.stroke()
    b = 2.2; iw, ih = w - 2 * b, h - 2 * b - 1.5
    c.rectangle(b, b, iw, ih)
    c.set_source(lin(0, b, 0, b + ih, (0, (0.25, 0.55, 0.95, 1)), (1, (0.65, 0.85, 1.0, 1)))); c.fill()
    c.arc(b + iw * 0.74, b + ih * 0.30, ih * 0.15, 0, 2 * math.pi)
    c.set_source_rgba(1.0, 0.88, 0.35, 1); c.fill()
    c.move_to(b, b + ih); c.line_to(b, b + ih * 0.72)
    c.curve_to(b + iw * 0.2, b + ih * 0.45, b + iw * 0.35, b + ih * 0.55, b + iw * 0.5, b + ih * 0.7)
    c.curve_to(b + iw * 0.65, b + ih * 0.5, b + iw * 0.85, b + ih * 0.55, b + iw, b + ih * 0.68)
    c.line_to(b + iw, b + ih); c.close_path()
    c.set_source(lin(0, b + ih * 0.5, 0, b + ih, (0, (0.35, 0.72, 0.25, 1)), (1, (0.15, 0.45, 0.12, 1)))); c.fill()
    c.restore()

def label(c, x, y, w, h, text='HEIC'):
    rrect(c, x, y, w, h, 1.5)
    c.set_source(lin(0, y, 0, y + h, (0, (0.95, 0.35, 0.25, 1)), (1, (0.75, 0.12, 0.08, 1)))); c.fill()
    c.select_font_face('DejaVu Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    c.set_font_size(h * 0.78)
    xb, yb, tw, th, _, _ = c.text_extents(text)
    c.move_to(x + (w - tw) / 2 - xb, y + (h - th) / 2 - yb)
    c.set_source_rgba(1, 1, 1, 1); c.show_text(text)

def arrow(c, cx, top, w, h):
    """Glossy green down arrow (install)."""
    sw = w * 0.42
    c.move_to(cx - sw / 2, top); c.line_to(cx + sw / 2, top); c.line_to(cx + sw / 2, top + h * 0.48)
    c.line_to(cx + w / 2, top + h * 0.48); c.line_to(cx, top + h); c.line_to(cx - w / 2, top + h * 0.48)
    c.line_to(cx - sw / 2, top + h * 0.48); c.close_path()
    c.set_source(lin(cx - w / 2, 0, cx + w / 2, 0, (0, (0.30, 0.80, 0.25, 1)), (0.5, (0.45, 0.92, 0.35, 1)), (1, (0.12, 0.55, 0.10, 1))))
    c.fill_preserve()
    c.set_source_rgba(0.05, 0.30, 0.05, 0.9); c.set_line_width(0.7); c.stroke()
    c.move_to(cx - sw / 2 + 1, top + 1); c.line_to(cx - sw / 2 + 2.2, top + 1); c.line_to(cx - sw / 2 + 2.2, top + h * 0.48 + 1)
    c.line_to(cx - sw / 2 + 1, top + h * 0.48 + 1); c.close_path()
    c.set_source_rgba(1, 1, 1, 0.45); c.fill()

def art_install():
    s, c = surface()
    # installer box (open cardboard package)
    rrect(c, 9, 30, 38, 26, 2)
    c.set_source(lin(9, 0, 47, 0, (0, (0.80, 0.62, 0.38, 1)), (1, (0.62, 0.45, 0.25, 1)))); c.fill_preserve()
    c.set_source_rgba(0.40, 0.27, 0.12, 1); c.set_line_width(0.7); c.stroke()
    c.rectangle(9.5, 30.5, 37, 4); c.set_source_rgba(0, 0, 0, 0.18); c.fill()     # inside shadow
    # flaps
    c.move_to(9, 30); c.line_to(3, 24); c.line_to(17, 24); c.line_to(22, 30); c.close_path()
    c.set_source(lin(3, 24, 22, 30, (0, (0.88, 0.72, 0.48, 1)), (1, (0.74, 0.56, 0.33, 1)))); c.fill_preserve()
    c.set_source_rgba(0.40, 0.27, 0.12, 1); c.stroke()
    c.move_to(47, 30); c.line_to(53, 24); c.line_to(39, 24); c.line_to(34, 30); c.close_path()
    c.set_source(lin(53, 24, 34, 30, (0, (0.88, 0.72, 0.48, 1)), (1, (0.74, 0.56, 0.33, 1)))); c.fill_preserve()
    c.set_source_rgba(0.40, 0.27, 0.12, 1); c.stroke()
    # photos coming out of the box
    photo(c, 13, 6, 24, 20, -0.16)
    photo(c, 19, 9, 26, 21, 0.10)
    label(c, 14, 40, 26, 9)
    arrow(c, 52, 36, 15, 22)
    return shadow(to_pil(s))

def art_drawer():
    s, c = surface()
    # back of the drawer
    rrect(c, 5, 14, 54, 40, 4)
    c.set_source(lin(0, 14, 0, 54, (0, (0.33, 0.55, 0.90, 1)), (1, (0.15, 0.32, 0.70, 1)))); c.fill()
    rrect(c, 5, 10, 22, 8, 3)
    c.set_source(lin(0, 10, 0, 18, (0, (0.45, 0.66, 0.96, 1)), (1, (0.30, 0.52, 0.88, 1)))); c.fill()
    # a photo standing in the drawer
    photo(c, 16, 9, 30, 24, 0.08)
    # front panel
    rrect(c, 4, 22, 56, 36, 4)
    c.set_source(lin(0, 22, 0, 58, (0, (0.55, 0.75, 1.0, 1)), (0.5, (0.35, 0.58, 0.95, 1)), (1, (0.18, 0.38, 0.80, 1))))
    c.fill_preserve()
    c.set_source_rgba(0.08, 0.20, 0.50, 1); c.set_line_width(0.8); c.stroke()
    rrect(c, 6, 23.5, 52, 10, 3); c.set_source_rgba(1, 1, 1, 0.28); c.fill()     # gloss
    label(c, 19, 41, 26, 10)
    return shadow(to_pil(s))

def art_readme():
    s, c = surface()
    # a sheet of paper with a folded corner and lines of text
    c.move_to(12, 4); c.line_to(42, 4); c.line_to(52, 14); c.line_to(52, 60); c.line_to(12, 60); c.close_path()
    c.set_source(lin(0, 4, 0, 60, (0, (1, 1, 1, 1)), (1, (0.88, 0.90, 0.93, 1)))); c.fill_preserve()
    c.set_source_rgba(0.45, 0.48, 0.55, 1); c.set_line_width(0.8); c.stroke()
    c.move_to(42, 4); c.line_to(42, 14); c.line_to(52, 14); c.close_path()
    c.set_source_rgba(0.78, 0.81, 0.86, 1); c.fill_preserve()
    c.set_source_rgba(0.45, 0.48, 0.55, 1); c.stroke()
    c.set_line_width(1.6)
    for i, y in enumerate((12, 17, 22, 27, 32, 37)):
        c.move_to(17, y); c.line_to(38 if i < 2 else (47 if i % 3 else 41), y)
        c.set_source_rgba(0.35, 0.40, 0.50, 1); c.stroke()
    label(c, 17, 45, 26, 10)
    return shadow(to_pil(s))

def selected(im):
    """OS4-style selected state: slightly darker, with a yellow glow around the shape."""
    dark = ImageEnhance.Brightness(im).enhance(0.78)
    a = im.split()[3].filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.6))
    glow = Image.new('RGBA', im.size, (255, 214, 40, 0)); glow.putalpha(a.point(lambda v: min(255, int(v * 1.3))))
    out = Image.new('RGBA', im.size, (0, 0, 0, 0)); out.alpha_composite(glow); out.alpha_composite(dark)
    return out

def argb_chunk(im):
    raw = bytearray()
    for r, g, b, a in im.getdata():
        raw += bytes((a, r, g, b))
    z = zlib.compress(bytes(raw), 9)
    body = b'\x00\x00\x00\x01' + struct.pack('>I', len(z) - 1) + b'\x00\x00' + z
    ch = b'ARGB' + struct.pack('>I', len(body)) + body
    return ch + (b'\0' if len(body) & 1 else b'')

def planar(im):
    """4-colour Workbench fallback image (grey, black, white, blue), 2 planes."""
    w, h = im.size; wpr = (w + 15) // 16
    pal = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    planes = [bytearray(wpr * 2 * h) for _ in range(2)]
    px = im.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128: idx = 0
            else: idx = min(range(4), key=lambda i: (pal[i][0] - r) ** 2 + (pal[i][1] - g) ** 2 + (pal[i][2] - b) ** 2)
            for p in range(2):
                if (idx >> p) & 1:
                    planes[p][y * wpr * 2 + x // 8] |= 0x80 >> (x % 8)
    return struct.pack('>hhhhhIBBI', 0, 0, w, h, 2, 1, 3, 0, 0) + bytes(planes[0] + planes[1])

def strz(t):
    e = t.encode('latin-1') + b'\0'
    return struct.pack('>I', len(e)) + e

def diskobject(kind, norm, sel, deftool=None, tooltypes=()):
    drawer = kind == 'drawer'
    hdr = bytearray(78)
    struct.pack_into('>HH', hdr, 0, 0xE310, 1)
    struct.pack_into('>hhhh', hdr, 8, 0, 0, N, N)            # gadget LeftEdge, TopEdge, Width, Height
    struct.pack_into('>HHH', hdr, 16, 0x0006, 0x0003, 0x0001) # GADGIMAGE|GADGHIMAGE, RELVERIFY|GADGIMMEDIATE, BOOLGADGET
    struct.pack_into('>II', hdr, 22, 1, 1)                     # GadgetRender, SelectRender present
    struct.pack_into('>I', hdr, 44, 1)                         # UserData = WB_DISKREVISION
    hdr[48] = 2 if drawer else 4                               # WBDRAWER / WBPROJECT
    struct.pack_into('>II', hdr, 50, 1 if deftool else 0, 1 if tooltypes else 0)
    struct.pack_into('>ii', hdr, 58, -2147483648, -2147483648) # NO_ICON_POSITION
    struct.pack_into('>I', hdr, 66, 1 if drawer else 0)
    struct.pack_into('>I', hdr, 74, 0 if drawer else 65536)
    out = bytes(hdr)
    if drawer:   # struct NewWindow + dd_CurrentX/Y
        out += struct.pack('>hhhhBBIIIIIIIhhhhHii', 80, 60, 420, 240, 255, 255, 0, 0, 0, 0, 0, 0, 0, 90, 40, -1, -1, 1, 0, 0)
    out += planar(norm) + planar(sel)
    if deftool: out += strz(deftool)
    if tooltypes:
        out += struct.pack('>I', (len(tooltypes) + 1) * 4) + b''.join(strz(t) for t in tooltypes)
    if drawer:   # DrawerData2: dd_Flags (show icons, default), dd_ViewModes (by icon)
        out += struct.pack('>IH', 0, 1)
    face = b'FACE' + struct.pack('>I', 6) + bytes((N - 1, N - 1, 0x02, 0x00)) + struct.pack('>H', 1)
    body = b'ICON' + face + argb_chunk(norm) + argb_chunk(sel)
    return out + b'FORM' + struct.pack('>I', len(body)) + body

if __name__ == '__main__':
    kind, path = sys.argv[1], sys.argv[2]
    if kind == 'install':
        im = art_install()
        data = diskobject('project', im, selected(im), 'SYS:Utilities/Installer', ['APPNAME=heic.datatype', 'MINUSER=AVERAGE'])
    elif kind == 'readme':
        im = art_readme()
        data = diskobject('project', im, selected(im), 'SYS:Utilities/MultiView')
    else:
        im = art_drawer()
        data = diskobject('drawer', im, selected(im))
    open(path, 'wb').write(data)
    prev = Image.new('RGBA', (N * 6 + 20, N * 3 + 10), (120, 150, 190, 255))
    prev.alpha_composite(im.resize((N * 3, N * 3), Image.LANCZOS), (0, 5))
    prev.alpha_composite(selected(im).resize((N * 3, N * 3), Image.LANCZOS), (N * 3 + 20, 5))
    prev.save(path + '.preview.png')
    print('wrote', path, len(data))
