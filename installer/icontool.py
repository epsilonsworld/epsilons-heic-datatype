#!/usr/bin/env python3
"""Read / rewrite the default tool and tooltypes of an Amiga .info file (keeps images and the OS 3.5/OS4 FORM ICON tail)."""
import struct, sys

def rd_image(b, o):
    # struct Image: LeftEdge, TopEdge, Width, Height, Depth (WORDs), ImageData ptr, PlanePick, PlaneOnOff (BYTEs), NextImage ptr
    le, te, w, h, d, data, pp, poo, nxt = struct.unpack('>hhhhhIBBI', b[o:o+20])
    size = ((w + 15) // 16) * 2 * h * d if data else 0
    return o + 20 + size

def rd_str(b, o):
    n = struct.unpack('>I', b[o:o+4])[0]
    return b[o+4:o+4+n], o + 4 + n

def parse(b):
    assert b[:2] == b'\xe3\x10', 'not an icon'
    hdr = bytearray(b[:78])
    gadget_render, select_render = struct.unpack('>II', b[22:30])
    o = 78
    dtype = b[48]
    drawer = struct.unpack('>I', b[66:70])[0]
    if drawer:
        o += 56
    o_img = o
    if gadget_render: o = rd_image(b, o)
    if select_render: o = rd_image(b, o)
    images = b[o_img:o]
    dt_ptr = struct.unpack('>I', b[50:54])[0]
    tt_ptr = struct.unpack('>I', b[54:58])[0]
    deftool = None
    if dt_ptr:
        s, o = rd_str(b, o); deftool = s.rstrip(b'\0').decode('latin-1')
    tts = []
    if tt_ptr:
        n = struct.unpack('>I', b[o:o+4])[0] // 4 - 1; o += 4
        for _ in range(n):
            s, o = rd_str(b, o); tts.append(s.rstrip(b'\0').decode('latin-1'))
    tooltip = None
    if struct.unpack('>I', b[70:74])[0]:   # do_ToolWindow
        s, o = rd_str(b, o)
    if drawer and (struct.unpack('>H', b[4:6])[0] & 0xff) == 1 and b[6] != 0:
        pass
    return hdr, images, dtype, deftool, tts, b[o:]

def build(hdr, images, dtype, deftool, tts, tail):
    hdr = bytearray(hdr)
    hdr[48] = dtype
    struct.pack_into('>I', hdr, 50, 1 if deftool else 0)
    struct.pack_into('>I', hdr, 54, 1 if tts else 0)
    struct.pack_into('>I', hdr, 66, 0)   # no DrawerData for a project
    struct.pack_into('>I', hdr, 70, 0)   # no ToolWindow
    struct.pack_into('>ii', hdr, 58, -2147483648, -2147483648)  # NO_ICON_POSITION
    out = bytes(hdr) + images
    def s(x):
        e = x.encode('latin-1') + b'\0'
        return struct.pack('>I', len(e)) + e
    if deftool: out += s(deftool)
    if tts:
        out += struct.pack('>I', (len(tts) + 1) * 4) + b''.join(s(t) for t in tts)
    return out + tail

if __name__ == '__main__':
    b = open(sys.argv[1], 'rb').read()
    hdr, images, dtype, deftool, tts, tail = parse(b)
    print('type', dtype, 'deftool', repr(deftool), 'tooltypes', tts, 'images', len(images), 'tail', len(tail), tail[:4])
    if len(sys.argv) > 3:
        out = build(hdr, images, 4, sys.argv[3], sys.argv[4:], tail)
        open(sys.argv[2], 'wb').write(out)
        print('wrote', sys.argv[2], len(out))
