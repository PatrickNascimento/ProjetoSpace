#!/usr/bin/env python3
# _blend2glb.py — converte "NCC 1701.blend" (formato Blender nativo) em GLB
# Lê a SDNA do .blend (auto-descritivo), extrai Object(type=MESH)->Mesh
# (mvert/mface ou mloop/mpoly), aplica obmat, triangula e grava um .glb
# com uma primitiva por material (baseColorFactor).
import json, math, struct, sys, os

PATH_IN  = "assets/models/NCC 1701.blend"
PATH_OUT = "assets/models/NCC1701.glb"

data = open(PATH_IN, "rb").read()
assert data[:7] == b"BLENDER", "não é um .blend"
ptr_size = 8 if data[7:8] == b"-" else 4
endian   = "<" if data[8:9] == b"v" else ">"
print(f"blender v{data[9:12].decode()} ptr={ptr_size*8}bits endian={'LE' if endian=='<' else 'BE'}")

U16, U32, U64 = endian + "H", endian + "I", endian + "Q"
def ptr_unpack(b, o): return struct.unpack_from(endian + ("Q" if ptr_size == 8 else "I"), b, o)[0]

# ---------- blocos ----------
blocks = []          # (code, size, addr, sdna, count, data_offset)
off = 12
while off < len(data):
    code = data[off:off + 4]
    size = struct.unpack_from(U32, data, off + 4)[0]
    addr = ptr_unpack(data, off + 8)
    sdna = struct.unpack_from(U32, data, off + 8 + ptr_size)[0]
    cnt  = struct.unpack_from(U32, data, off + 12 + ptr_size)[0]
    hsz  = 16 + ptr_size
    blocks.append((code, size, addr, sdna, cnt, off + hsz))
    off += hsz + size
    if code == b"ENDB": break
print(f"{len(blocks)} blocos")

# ---------- SDNA ----------
dna_blk = next(b for b in blocks if b[0] == b"DNA1")
d = data[dna_blk[5]:dna_blk[5] + dna_blk[1]]
o = 4  # pula "SDNA"
assert d[o:o + 4] == b"NAME"; o += 4
n_names = struct.unpack_from(U32, d, o)[0]; o += 4
names = []
for _ in range(n_names):
    e = d.index(b"\x00", o); names.append(d[o:e].decode()); o = e + 1
o = (o + 3) & ~3
assert d[o:o + 4] == b"TYPE"; o += 4
n_types = struct.unpack_from(U32, d, o)[0]; o += 4
types = []
for _ in range(n_types):
    e = d.index(b"\x00", o); types.append(d[o:e].decode()); o = e + 1
o = (o + 3) & ~3
assert d[o:o + 4] == b"TLEN"; o += 4
tlens = list(struct.unpack_from(endian + f"{n_types}H", d, o)); o += 2 * n_types
o = (o + 3) & ~3
assert d[o:o + 4] == b"STRC"; o += 4
n_strcs = struct.unpack_from(U32, d, o)[0]; o += 4
strcs = []
for _ in range(n_strcs):
    ti, nf = struct.unpack_from(endian + "HH", d, o); o += 4
    fl = []
    for _ in range(nf):
        fti, fni = struct.unpack_from(endian + "HH", d, o); o += 4
        fl.append((types[fti], names[fni]))
    strcs.append((types[ti], fl))

def field_info(ftype, fname):
    """retorna (eh_ptr, tamanho_base, n_elementos)"""
    is_ptr = "*" in fname
    dims = 1
    if "[" in fname:
        for part in fname.split("[")[1:]:
            dims *= int(part.split("]")[0])
    tn = ftype
    base = ptr_size if is_ptr else tlens[types.index(tn)]
    return is_ptr, base, dims

# offsets dos campos por struct (alinhamento natural, máx 8)
st_by_name = {}
for si, (tn, fl) in enumerate(strcs):
    pos = 0; fields = {}
    for ftype, fname in fl:
        is_ptr, base, dims = field_info(ftype, fname)
        algn = min(base, 8)
        if not is_ptr and tn != "DNA" and ftype in st_by_name:
            algn = st_by_name[ftype][1]
        pos = (pos + algn - 1) // algn * algn
        fields[fname] = (pos, ftype, is_ptr, base, dims)
        pos += base * dims
    algn_max = 1
    for ftype, fname in fl:
        is_ptr, base, dims = field_info(ftype, fname)
        algn_max = max(algn_max, min(base, 8))
    st_by_name[tn] = (fields, min(algn_max, 8), si)

def blk_struct_name(b): return strcs[b[3]][0]

def find_field(tn, want):
    fields = st_by_name[tn][0]
    for fname, f in fields.items():
        if fname.replace("*", "").split("[")[0] == want:
            return f, fname
    return None, None

def rd_struct(b, want):
    """lê campo de struct do bloco b (primeiro elemento)"""
    tn = blk_struct_name(b)
    f, fname = find_field(tn, want)
    if f is None: return None
    pos, ftype, is_ptr, base, dims = f
    o = b[5] + pos
    if is_ptr: return ptr_unpack(data, o)
    fmt = {"char": "b", "uchar": "B", "short": "h", "ushort": "H",
           "int": "i", "long": "i", "ulong": "I", "float": "f",
           "double": "d", "int64_t": "q", "uint64_t": "Q", "void": "I"}.get(ftype)
    if fmt is None or dims > 1:
        return [struct.unpack_from(endian + fmt, data, o + i * base)[0]
                for i in range(dims)] if fmt else None
    return struct.unpack_from(endian + fmt, data, o)[0]

def rd_array(addr, tname, want, count):
    """lê campo (array) de `count` structs do tipo tname no endereço `addr`"""
    bmap = addr_map.get(addr)
    if bmap is None: return None
    bidx, boff = bmap
    b = blocks[bidx]
    fields, _, _ = st_by_name[tname]
    f, fname = find_field(tname, want)
    if f is None: return None
    pos, ftype, is_ptr, base, dims = f
    stride = tlens[types.index(tname)]
    fmt = {"char": "b", "uchar": "B", "short": "h", "ushort": "H",
           "int": "i", "uint": "I", "ulong": "I", "float": "f",
           "double": "d", "int64_t": "q", "uint64_t": "Q"}.get(ftype)
    out = []
    for i in range(count):
        o = b[5] + boff + i * stride + pos
        if is_ptr: out.append(ptr_unpack(data, o))
        elif fmt and dims == 1: out.append(struct.unpack_from(endian + fmt, data, o)[0])
        elif fmt: out.append([struct.unpack_from(endian + fmt, data, o + k * base)[0] for k in range(dims)])
        else: out.append(None)
    return out

addr_map = {}   # addr -> (block_idx, offset_dentro_do_bloco)
for i, b in enumerate(blocks):
    if b[2] and b[1] and b[0] != b"DNA1":
        addr_map.setdefault(b[2], (i, 0))

def blk_at(addr):
    m = addr_map.get(addr)
    return blocks[m[0]] if m else None

# ---------- varre Objects -> Meshes ----------
mat_cache = {}
def mat_rgb(maddr):
    if not maddr or maddr in mat_cache: return mat_cache.get(maddr, (0.7, 0.7, 0.7))
    b = blk_at(maddr)
    rgb = (0.7, 0.7, 0.7)
    if b and blk_struct_name(b) == "Material":
        r = rd_struct(b, "r"); g = rd_struct(b, "g"); bl = rd_struct(b, "b")
        if isinstance(r, (int, float)): rgb = (r, g, bl)
    mat_cache[maddr] = rgb
    return rgb

def mat4_mul_vec(m, v):   # obmat é row-major 4x4
    x, y, z = v
    return (m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3],
            m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3],
            m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3])
def mat3_mul_vec(m, v):
    x, y, z = v
    return (m[0][0] * x + m[0][1] * y + m[0][2] * z,
            m[1][0] * x + m[1][1] * y + m[1][2] * z,
            m[2][0] * x + m[2][1] * y + m[2][2] * z)

tris = []        # (mat_key, [v0,v1,v2]) — v = (pos, normal)
for b in blocks:
    if blk_struct_name(b) != "Object": continue
    otype = rd_struct(b, "type")
    if otype != 1: continue                    # OB_MESH
    maddr = rd_struct(b, "data")
    mb = blk_at(maddr)
    if not mb or blk_struct_name(mb) != "Mesh": continue
    obmat = rd_struct(b, "obmat")              # float[16]
    if not isinstance(obmat, list) or len(obmat) < 16:
        obmat = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]
    ob = [obmat[0:4], obmat[4:8], obmat[8:12]]

    totvert = rd_struct(mb, "totvert") or 0
    totloop = rd_struct(mb, "totloop") or 0
    totpoly = rd_struct(mb, "totpoly") or 0
    totface = rd_struct(mb, "totface") or 0
    co = rd_array(maddr + 0, "MVert", "co", 0)  # placeholder
    mv_addr = rd_struct(mb, "mvert")
    verts = []
    if mv_addr and totvert:
        mv = addr_map.get(mv_addr)
        if mv:
            vb = blocks[mv[0]]
            fields = st_by_name["MVert"][0]
            stride = tlens[types.index("MVert")]
            co_f = find_field("MVert", "co")[0]
            no_f = find_field("MVert", "no")[0]
            for i in range(min(totvert, vb[4])):
                o2 = vb[5] + i * stride
                c = struct.unpack_from(endian + "3f", data, o2 + co_f[0])
                n = struct.unpack_from(endian + "3h", data, o2 + no_f[0]) if no_f else (0, 0, 0)
                verts.append((c, tuple(x / 32767.0 for x in n)))
    if not verts: continue

    mats_ptr = rd_struct(mb, "mat")
    totcol = rd_struct(mb, "totcol") or 0
    matptrs = rd_array(mats_ptr, "Link", "next", 0)  # placeholder
    mats = []
    if mats_ptr and totcol:
        mblk = blk_at(mats_ptr)
        if mblk:
            for i in range(totcol):
                pa = ptr_unpack(data, mblk[5] + i * ptr_size)
                mats.append(mat_rgb(pa))
    if not mats: mats = [(0.7, 0.7, 0.7)]

    def emit_poly(vidxs, mat_nr):
        vidxs = [v for v in vidxs if 0 <= v < len(verts)]
        c = mats[mat_nr] if 0 <= mat_nr < len(mats) else mats[0]
        def tv(vi):
            p, n = verts[vi]
            wp = mat4_mul_vec(ob, p)
            wn = mat3_mul_vec(ob, n)
            ln = math.sqrt(wn[0]**2 + wn[1]**2 + wn[2]**2) or 1.0
            return (wp, (wn[0] / ln, wn[1] / ln, wn[2] / ln))
        for k in range(1, len(vidxs) - 1):
            tris.append((c, [tv(vidxs[0]), tv(vidxs[k]), tv(vidxs[k + 1])]))

    if totpoly and totloop:
        ml_addr = rd_struct(mb, "mloop"); mp_addr = rd_struct(mb, "mpoly")
        lb = blk_at(ml_addr); pb = blk_at(mp_addr)
        if lb and pb:
            lstr = tlens[types.index("MLoop")]
            lv_f = find_field("MLoop", "v")[0]
            loops = [struct.unpack_from(U32, data, lb[5] + i * lstr + lv_f[0])[0]
                     for i in range(min(totloop, lb[4]))]
            pstr = tlens[types.index("MPoly")]
            ls_f = find_field("MPoly", "loopstart")[0]
            tl_f = find_field("MPoly", "totloop")[0]
            mn_f = find_field("MPoly", "mat_nr")[0]
            for i in range(min(totpoly, pb[4])):
                o2 = pb[5] + i * pstr
                ls = struct.unpack_from(endian + "i", data, o2 + ls_f[0])[0]
                tl = struct.unpack_from(endian + "i", data, o2 + tl_f[0])[0]
                mn = struct.unpack_from(endian + "h", data, o2 + mn_f[0])[0] if mn_f else 0
                emit_poly([loops[ls + j] for j in range(tl) if ls + j < len(loops)], mn)
    elif totface:
        mf_addr = rd_struct(mb, "mface")
        fb = blk_at(mf_addr)
        if fb:
            fstr = tlens[types.index("MFace")]
            fv = [find_field("MFace", f"v{k}")[0][0] for k in range(1, 5)]
            mn_f = find_field("MFace", "mat_nr")[0]
            for i in range(min(totface, fb[4])):
                o2 = fb[5] + i * fstr
                vv = [struct.unpack_from(U32, data, o2 + fv[k])[0] for k in range(4)]
                mn = struct.unpack_from(endian + "h", data, o2 + mn_f[0])[0] if mn_f else 0
                idxs = [vv[0], vv[1], vv[2]] + ([vv[3]] if vv[3] else [])
                emit_poly(idxs, mn)

if not tris:
    print("NENHUM triângulo extraído — formato não reconhecido"); sys.exit(1)
print(f"{len(tris)} triângulos de {len(mat_cache) or 1} materiais")

# ---------- monta primitivas por material ----------
by_mat = {}
for c, t in tris: by_mat.setdefault(c, []).append(t)

positions = bytearray(); normals = bytearray(); indices = bytearray()
prims = []
for c, tl in sorted(by_mat.items(), key=lambda kv: -len(kv[1])):
    idx = []
    base_v = len(positions) // 12
    for t in tl:
        for p, n in t:
            # Blender (Z-up, nariz -Y) -> glTF (Y-up, nariz +Z)
            positions += struct.pack("<3f", p[0], p[2], -p[1])
            normals += struct.pack("<3f", n[0], n[2], -n[1])
        k = len(idx)
        idx += [base_v + k, base_v + k + 1, base_v + k + 2]
    i0 = len(indices)
    for ix in idx: indices += struct.pack("<I", ix)
    prims.append({"color": c, "vcount": len(idx),
                  "i0": i0, "icount": len(idx)})

# junta tudo num bufferView sequencial (pos|norm|idx por primitiva é mais
# simples como buffer único: aqui está pos-all, norm-all, idx-all)
binbuf = positions + normals + indices
pos_off, norm_off, idx_off = 0, len(positions), len(positions) + len(normals)
total_v = len(positions) // 12

bvs = [{"buffer": 0, "byteOffset": pos_off,  "byteLength": len(positions)},
       {"buffer": 0, "byteOffset": norm_off, "byteLength": len(normals)}]
accs = [{"bufferView": 0, "componentType": 5126, "count": total_v, "type": "VEC3"},
        {"bufferView": 1, "componentType": 5126, "count": total_v, "type": "VEC3"}]
gltf_prims = []; mats = []
pi = 0
for p in prims:
    bvs.append({"buffer": 0, "byteOffset": idx_off + p["i0"], "byteLength": p["icount"] * 4})
    accs.append({"bufferView": len(bvs) - 1, "componentType": 5125,
                 "count": p["icount"], "type": "SCALAR"})
    gltf_prims.append({"attributes": {"POSITION": 0, "NORMAL": 1},
                       "indices": len(accs) - 1, "material": pi, "mode": 4})
    c = p["color"]
    # loader converte linear->sRGB: escreve s2l p/ exibir a cor original
    s2l = lambda v: v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    mats.append({"pbrMetallicRoughness":
                 {"baseColorFactor": [s2l(c[0]), s2l(c[1]), s2l(c[2]), 1.0],
                  "metallicFactor": 0.1, "roughnessFactor": 0.9}})
    pi += 1

gltf = {"asset": {"version": "2.0"}, "scene": 0,
        "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": gltf_prims}],
        "materials": mats,
        "accessors": accs, "bufferViews": bvs,
        "buffers": [{"byteLength": len(binbuf)}]}
js = json.dumps(gltf, separators=(",", ":")).encode()
js += b" " * ((4 - len(js) % 4) % 4)
binbuf += b"\x00" * ((4 - len(binbuf) % 4) % 4)
out = struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(js) + 8 + len(binbuf))
out += struct.pack("<II", len(js), 0x4E4F534A) + js
out += struct.pack("<II", len(binbuf), 0x004E4942) + binbuf
open(PATH_OUT, "wb").write(out)
print(f"OK -> {PATH_OUT} ({len(out)} bytes, {total_v} verts, {len(prims)} prims)")
