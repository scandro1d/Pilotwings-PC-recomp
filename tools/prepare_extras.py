r"""Stages the 3D viewer's files (Settings > Extras) from 'box art\' into 'extras\':

  box_front/back/left/right/top/bottom.jpg   the six box faces (box art\upscale)
  manual_01..24.jpg                          the manual's pages, taken as-is from box art\manual.pdf
  cart.mesh                                  the cartridge model from box art\cartridge\snes_cartridge.blend
  cart_color.jpg, cart_normal.jpg, cart_orm.jpg   its textures, with box art\cartridge\label.png
                                             pasted over the model's own (placeholder) label

Needs Python 3.14+ (compression.zstd: the .blend is zstd-compressed), Pillow, numpy and pypdf.
usage: python tools\prepare_extras.py [source dir] [output dir]
"""
import io, os, struct, sys
# tools\ has a dis.py that would shadow the standard module numpy imports: keep it off the path
_here = os.path.dirname(os.path.abspath(__file__))
sys.path[:] = [p for p in sys.path if os.path.abspath(p or '.') != _here]
import importlib.util
import numpy as np
from PIL import Image
_spec = importlib.util.spec_from_file_location('blendfile', os.path.join(_here, 'blendfile.py'))
_bf = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(_bf)
Blend = _bf.Blend

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'box art')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'extras')
os.makedirs(OUT, exist_ok=True)


def save_jpg(im, name, cap=None, q=92):
    im = im.convert('RGB')
    if cap and max(im.size) > cap:
        s = cap / max(im.size)
        im = im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)
    im.save(os.path.join(OUT, name), quality=q, subsampling=0 if q >= 95 else 2)
    print('  %s %dx%d' % (name, im.width, im.height))


# ------------------------------------------------------------------ box
def do_box():
    up = os.path.join(SRC, 'upscale')
    print('box')
    # right side is scanned upside down (its stripes must meet the front's at the bottom)
    for src, dst, rot in (('front', 'box_front', 0), ('back', 'box_back', 0), ('left_side', 'box_left', 0),
                          ('right_side', 'box_right', 180), ('top', 'box_top', 0), ('bottom', 'box_bottom', 0)):
        im = Image.open(os.path.join(up, src + '.jpg'))
        if rot: im = im.rotate(rot)
        save_jpg(im, dst + '.jpg', cap=4096)


# ------------------------------------------------------------------ manual
def do_manual():
    import pypdf
    print('manual')
    r = pypdf.PdfReader(os.path.join(SRC, 'manual.pdf'))
    for i, p in enumerate(r.pages):
        ims = list(p.images)
        assert len(ims) == 1, 'page %d: expected one scanned image' % (i + 1)
        data = ims[0].data
        name = 'manual_%02d.jpg' % (i + 1)
        if data[:2] == b'\xff\xd8':
            open(os.path.join(OUT, name), 'wb').write(data)   # the scan itself, not re-encoded
            print('  %s (%d KB)' % (name, len(data) // 1024))
        else:
            save_jpg(ims[0].image, name, q=95)


# ------------------------------------------------------------------ cartridge
def do_cart():
    from compression import zstd
    print('cartridge')
    raw = open(os.path.join(SRC, 'cartridge', 'snes_cartridge.blend'), 'rb').read()
    if raw[:4] == b'\x28\xb5\x2f\xfd':
        raw = zstd.decompress(raw)
    tmp = os.path.join(OUT, '_cart.blend')
    open(tmp, 'wb').write(raw)
    try:
        B = Blend(tmp)
    finally:
        os.remove(tmp)

    # packed textures
    tex = {}
    for b in B.blocks:
        if b[0][:2] != b'IM': continue
        o = b[5]
        name = B.get('ID', B.get('Image', o, 'id'), 'name')[2:]
        ipf = B.blk(B.get('ListBase', B.get('Image', o, 'packedfiles'), 'first'))
        pf = B.blk(B.get('ImagePackedFile', ipf[5], 'packedfile'))
        size = B.get('PackedFile', pf[5], 'size')
        db = B.blk(B.get('PackedFile', pf[5], 'data'))
        tex[name] = Image.open(io.BytesIO(B.d[db[5]:db[5] + size]))
    color = next(v for k, v in tex.items() if 'BaseColor' in k).convert('RGB')
    normal = next(v for k, v in tex.items() if 'Normal' in k).convert('RGB')
    orm = next(v for k, v in tex.items() if 'Occlusion' in k).convert('RGB')

    # mesh
    me = [b for b in B.blocks if b[0][:2] == b'ME'][0]
    o = me[5]
    lsz = B.tlen[B.types.index('CustomDataLayer')]

    def layer(cd, name):
        c = B.get('Mesh', o, cd)
        lb = B.blk(B.get('CustomData', c, 'layers'))
        for i in range(B.get('CustomData', c, 'totlayer')):
            lo = lb[5] + i * lsz
            if B.get('CustomDataLayer', lo, 'name') == name:
                db = B.blk(B.get('CustomDataLayer', lo, 'data'))
                return B.d[db[5]:db[5] + db[1]]
        raise KeyError(name)
    P = np.frombuffer(layer('vdata', 'position'), np.float32).reshape(-1, 3).astype(np.float64)
    corner_vert = np.frombuffer(layer('ldata', '.corner_vert'), np.int32)
    uvs = np.frombuffer(layer('ldata', 'UVMap'), np.float32).reshape(-1, 2).astype(np.float64)
    db = B.blk(B.get('Mesh', o, 'poly_offset_indices'))
    offs = np.frombuffer(B.d[db[5]:db[5] + db[1]], np.int32)

    # Blender Z-up -> Y-up, centred, in metres
    P = np.stack([P[:, 0], P[:, 2], -P[:, 1]], axis=1)
    P -= (P.min(0) + P.max(0)) / 2
    uvs = np.stack([uvs[:, 0], 1 - uvs[:, 1]], axis=1)   # image rows top first

    # triangles (fans) with their corner indices
    tris = []
    face_of_tri = []
    for f in range(len(offs) - 1):
        a, b = offs[f], offs[f + 1]
        for k in range(a + 1, b - 1):
            tris.append((a, k, k + 1))
            face_of_tri.append(f)
    tris = np.array(tris)
    nf = len(offs) - 1
    # face normals (area weighted, summed over the fan)
    fn = np.zeros((nf, 3))
    for t, f in zip(tris, face_of_tri):
        p0, p1, p2 = P[corner_vert[t]]
        fn[f] += np.cross(p1 - p0, p2 - p0)
    fn_u = fn / np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-20)
    # corner normals: faces around the vertex within 40 degrees of this face (auto-smooth)
    face_of_corner = np.zeros(len(corner_vert), np.int64)
    for f in range(nf): face_of_corner[offs[f]:offs[f + 1]] = f
    faces_at = [[] for _ in range(len(P))]
    for f in range(nf):
        for c in range(offs[f], offs[f + 1]): faces_at[corner_vert[c]].append(f)
    cosl = np.cos(np.radians(40))
    cn = np.zeros((len(corner_vert), 3))
    for c in range(len(corner_vert)):
        f = face_of_corner[c]
        acc = np.zeros(3)
        for g in set(faces_at[corner_vert[c]]):
            if fn_u[g] @ fn_u[f] >= cosl: acc += fn[g]
        n = np.linalg.norm(acc)
        cn[c] = acc / n if n > 0 else fn_u[f]
    # tangents per triangle, accumulated per output vertex
    key_index = {}
    verts = []   # [pos, nrm, uv, tan_acc, bit_acc]
    idx = []
    for t in tris:
        p = P[corner_vert[t]]; w = uvs[t]
        e1, e2 = p[1] - p[0], p[2] - p[0]
        d1, d2 = w[1] - w[0], w[2] - w[0]
        r = d1[0] * d2[1] - d2[0] * d1[1]
        if abs(r) > 1e-20:
            T = (e1 * d2[1] - e2 * d1[1]) / r
            Bt = (e2 * d1[0] - e1 * d2[0]) / r
        else:
            T = np.zeros(3); Bt = np.zeros(3)
        for c in t:
            k = (int(corner_vert[c]), round(uvs[c][0] * 65536), round(uvs[c][1] * 65536),
                 round(cn[c][0] * 1000), round(cn[c][1] * 1000), round(cn[c][2] * 1000))
            i = key_index.get(k)
            if i is None:
                i = key_index[k] = len(verts)
                verts.append([P[corner_vert[c]], cn[c], uvs[c], np.zeros(3), np.zeros(3)])
            verts[i][3] += T; verts[i][4] += Bt
            idx.append(i)
    out = np.zeros((len(verts), 12), np.float32)
    for i, (p, n, w, T, Bt) in enumerate(verts):
        T = T - n * (n @ T)
        l = np.linalg.norm(T)
        if l < 1e-12:
            T = np.cross(n, [0, 1, 0] if abs(n[1]) < 0.9 else [1, 0, 0]); l = np.linalg.norm(T)
        T /= l
        # Bt runs along +v of the flipped UVs (down the image); the normal map's green channel
        # (OpenGL convention, as Blender bakes it) points up the image, so the sign uses -Bt
        hand = -1.0 if np.cross(n, T) @ -Bt < 0 else 1.0
        out[i] = [*p, *n, *w, *T, hand]
    with open(os.path.join(OUT, 'cart.mesh'), 'wb') as f:
        f.write(b'PWMS' + struct.pack('<II', len(out), len(idx)))
        f.write(out.tobytes())
        f.write(np.array(idx, np.uint32).tobytes())
    print('  cart.mesh %d vertices, %d triangles, size %s m' % (len(out), len(idx) // 3, np.round(P.max(0) - P.min(0), 4)))

    # the model's label (a placeholder from another game) is replaced by label.png
    a = np.asarray(color).astype(np.int32)
    W, H = color.size
    region = a[int(H * 0.2):int(H * 0.62), 0:int(W * 0.22)]
    ys, xs = np.nonzero(region.sum(axis=2) < 120)
    y0, y1 = ys.min() + int(H * 0.2), ys.max() + int(H * 0.2) + 1
    x0, x1 = xs.min(), xs.max() + 1
    # which way the label faces (for the viewer's opening angle)
    lab = [f for f in range(nf) if (lambda m: x0 / W <= m[0] <= x1 / W and y0 / H <= m[1] <= y1 / H)(uvs[offs[f]:offs[f + 1]].mean(0))]
    ln = fn[lab].sum(0); ln /= np.linalg.norm(ln)
    print('  label at %d,%d-%d,%d of the texture; faces %s' % (x0, y0, x1, y1, np.round(ln, 3)))
    label = Image.open(os.path.join(SRC, 'cartridge', 'label.png')).convert('RGB').rotate(90, expand=True)
    label = label.resize((x1 - x0, y1 - y0), Image.LANCZOS)
    # rounded corners like the label it replaces (radius ~ 1/20 of its width), anti-aliased
    rad = (x1 - x0) / 20.0
    yy, xx = np.mgrid[0:y1 - y0, 0:x1 - x0].astype(np.float64) + 0.5
    cx = np.clip(xx, rad, (x1 - x0) - rad); cy = np.clip(yy, rad, (y1 - y0) - rad)
    d = np.hypot(xx - cx, yy - cy)
    m = np.clip(rad - d + 0.5, 0, 1)[..., None]
    blk = a[y0:y1, x0:x1].astype(np.float64)
    a[y0:y1, x0:x1] = (np.asarray(label, np.float64) * m + blk * (1 - m)).astype(np.int32)
    color = Image.fromarray(a.astype(np.uint8))
    save_jpg(color, 'cart_color.jpg', cap=4096, q=92)
    save_jpg(normal, 'cart_normal.jpg', cap=2048, q=95)
    save_jpg(orm, 'cart_orm.jpg', cap=2048, q=90)


if __name__ == '__main__':
    what = set(os.environ.get('PW_EXTRAS', 'box,manual,cart').split(','))
    if 'box' in what: do_box()
    if 'manual' in what: do_manual()
    if 'cart' in what: do_cart()
