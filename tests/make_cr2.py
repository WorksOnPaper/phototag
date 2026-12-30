"""Small stand-ins for CR2 files: the two directories and JPEGs that phototag looks at, with made-up pictures"""
import io, struct, sys
import numpy as np
from PIL import Image

def jpeg(im, q=90): b = io.BytesIO(); im.save(b, 'JPEG', quality=q, subsampling=1); return b.getvalue()
def picture(kind, w=640, h=427):
    y, x = np.mgrid[0:h, 0:w] / [[[h]], [[w]]]; a = np.zeros((h, w, 3))
    if kind == 'hills':
        a[:] = np.stack([.45 + .3 * y, .65 + .2 * y, .95 - 0 * y], -1)
        for i, c in enumerate(((.45, .55, .6), (.3, .45, .3), (.15, .3, .1))):
            a[y > .45 + .15 * i + .08 * np.sin(x * (5 + 3 * i) + i)] = c
        a += np.random.default_rng(1).normal(0, .02, a.shape)
    elif kind == 'grey': a = np.repeat((.2 + .6 * (np.sin(x * 20) * np.sin(y * 14) > 0))[..., None], 3, 2)
    elif kind == 'dark': a[:] = .02
    return Image.fromarray((a.clip(0, 1) * 255).astype(np.uint8))
def cr2(im, turn=1):
    th = Image.new('RGB', (160, 120)); th.paste(im.resize((160, 107)), (0, 6)); T, B = jpeg(th), jpeg(im)
    d0 = [(0x100, 4, 6240), (0x101, 4, 4160), (0x111, 4, 0), (0x112, 3, turn), (0x117, 4, len(B))]; d1 = [(0x201, 4, 0), (0x202, 4, len(T))]
    a0 = 16; a1 = a0 + 2 + 12 * len(d0) + 4; at = a1 + 2 + 12 * len(d1) + 4; d1[0] = (0x201, 4, at); d0[2] = (0x111, 4, at + len(T))
    e = lambda d, n: struct.pack('<H', len(d)) + b''.join(struct.pack('<HHII', t, y, 1, v) for t, y, v in d) + struct.pack('<I', n)
    return (b'II*\0' + struct.pack('<I', a0) + b'CR\2\0' + bytes(4) + e(d0, a1) + e(d1, 0) + T + B).ljust(1200000, b'\0')     # less than a megabyte isn't taken for a photo

if __name__ == '__main__':
    out = sys.argv[1]
    if len(sys.argv) == 5:                                  # DIR KIND FIRST LAST: many photos of one kind, which take no room
        b = cr2(picture(sys.argv[2])); n = len(b); b = b.rstrip(b'\0')
        for i in range(int(sys.argv[3]), int(sys.argv[4]) + 1):
            with open(f'{out}/IMG_{i:04d}.CR2', 'wb') as f: f.write(b); f.truncate(n)
        sys.exit()
    for n, k, t in ((6595, 'hills', 6), (6684, 'hills', 1), (6685, 'grey', 1), (6845, 'dark', 1)): open(f'{out}/IMG_{n}.CR2', 'wb').write(cr2(picture(k), t))
    b = bytearray(cr2(picture('hills'))); b[16:18] = b'\xff\xff'; open(f'{out}/IMG_6900.CR2', 'wb').write(b)         # a broken one
