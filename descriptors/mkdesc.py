# Writes the DataTypes descriptors HEIC, HEIX and HEIF (DEVS:DataTypes) into the current drawer.
# Part of heic.datatype; GNU LGPL 3 or later.
import struct, sys
def chunk(id, data):
    n = len(data)
    if n & 1: data += b'\0'
    return id + struct.pack('>I', n) + data
def desc(name, brand, ver):
    mask = [-1, -1, -1, -1] + list(b'ftyp') + list(brand)
    strs = b''
    off = 32 + 2 * len(mask)
    name_off = off; strs += name.encode() + b'\0'
    base_off = off + len(strs); strs += b'heic\0'
    pat_off = off + len(strs); strs += b'#?\0'
    body = struct.pack('>IIII4s4shhHH', name_off, base_off, pat_off, 32, b'pict', b'heic',
                       len(mask), 0, 0x0010, 0)
    body += b''.join(struct.pack('>h', m) for m in mask) + strs
    fver = ('$VER: %s 53.1 (15.12.2026)\0' % name).encode()
    form = b'DTYP' + chunk(b'FVER', fver) + chunk(b'NAME', name.encode() + b'\0') + chunk(b'DTHD', body)
    return b'FORM' + struct.pack('>I', len(form)) + form
for name, brand in (('HEIC', b'heic'), ('HEIX', b'heix'), ('HEIF', b'mif1')):
    open(name, 'wb').write(desc(name, brand, 1))
