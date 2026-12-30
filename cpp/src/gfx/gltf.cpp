// gltf.cpp — loader de modelos .glb (JSON mínimo + texturas embutidas)
#include "gfx_internal.h"

struct JVal {
    enum T { NUL, NUM, STR, ARR, OBJ, BOL } t = NUL;
    double n = 0; bool b = false; std::string s;
    std::vector<JVal> a;
    std::vector<std::pair<std::string, JVal>> o;
    const JVal* get(const char* k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
    double num(double d = 0) const { return t == NUM ? n : d; }
};
static const char* jsSkip(const char* p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char* jsVal(const char* p, JVal& v);
static const char* jsStr(const char* p, std::string& s) {
    s.clear(); p++;
    while (*p && *p != '"') {
        if (*p == '\\') { p++; if (*p == 'u') { p += 4; s += '?'; p++; } else { s += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p; p++; } }
        else s += *p++;
    }
    return p + 1;
}
static const char* jsVal(const char* p, JVal& v) {
    p = jsSkip(p);
    if (*p == '{') {
        v.t = JVal::OBJ; p = jsSkip(p + 1);
        while (*p && *p != '}') {
            std::string k; p = jsStr(p, k); p = jsSkip(p); p++;
            JVal e; p = jsVal(p, e); v.o.push_back({ k, e });
            p = jsSkip(p); if (*p == ',') p = jsSkip(p + 1);
        }
        return p + 1;
    }
    if (*p == '[') {
        v.t = JVal::ARR; p = jsSkip(p + 1);
        while (*p && *p != ']') {
            JVal e; p = jsVal(p, e); v.a.push_back(e);
            p = jsSkip(p); if (*p == ',') p = jsSkip(p + 1);
        }
        return p + 1;
    }
    if (*p == '"') { v.t = JVal::STR; return jsStr(p, v.s); }
    if (!strncmp(p, "true", 4)) { v.t = JVal::BOL; v.b = true; return p + 4; }
    if (!strncmp(p, "false", 5)) { v.t = JVal::BOL; v.b = false; return p + 5; }
    if (!strncmp(p, "null", 4)) { v.t = JVal::NUL; return p + 4; }
    v.t = JVal::NUM; char* e; v.n = strtod(p, &e); return e;
}

// ---------- loader GLB ----------
// Extrai os triângulos do arquivo glTF binário: POSITION+NORMAL por primitiva,
// cor do material assada no vértice. Cena plana (nós sem transform).
bool glbLoad(const char* path, std::vector<VSIn>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); const long fsz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf(fsz);
    if (fread(buf.data(), 1, fsz, f) != (size_t)fsz) { fclose(f); return false; }
    fclose(f);
    if (fsz < 20 || memcmp(buf.data(), "glTF", 4)) return false;
    const unsigned jlen = *(const unsigned*)(buf.data() + 12);
    const unsigned char* json = buf.data() + 20;
    const unsigned char* bin = json + jlen;
    if (bin + 8 > buf.data() + fsz) return false;
    const unsigned blen = *(const unsigned*)bin;
    bin += 8;
    if (bin + blen > buf.data() + fsz) return false;

    std::string js((const char*)json, jlen);
    JVal root;
    jsVal(js.c_str(), root);
    const JVal* meshes = root.get("meshes");
    const JVal* accs = root.get("accessors");
    const JVal* bvs = root.get("bufferViews");
    const JVal* mats = root.get("materials");
    if (!meshes || !accs || !bvs) return false;

    // ponteiro crua p/ o atributo de um accessor (componentes float32/uint16/uint32)
    auto accPtr = [&](int ai, int& comp, int& ncomp, int& cnt, int& stride) -> const unsigned char* {
        const JVal& a = accs->a[ai];
        const JVal& bv = bvs->a[(int)a.get("bufferView")->num()];
        comp = (int)a.get("componentType")->num();
        cnt = (int)a.get("count")->num();
        const char* t = a.get("type") ? a.get("type")->s.c_str() : "SCALAR";
        ncomp = t[0] == 'S' ? 1 : t[1] == 'E' ? (t[3] == '2' ? 2 : t[3] == '3' ? 3 : 4) : 16;
        const int isz = comp == 5126 || comp == 5125 ? 4 : comp == 5123 ? 2 : 1;
        stride = bv.get("byteStride") ? (int)bv.get("byteStride")->num() : ncomp * isz;
        return bin + (unsigned)bv.get("byteOffset")->num() + (unsigned)(a.get("byteOffset") ? a.get("byteOffset")->num() : 0);
    };
    auto accF3 = [&](const unsigned char* p, int stride, int i) -> const float* {
        return (const float*)(p + (size_t)i * stride);
    };

    for (auto& m : meshes->a) {
        const JVal* prims = m.get("primitives");
        if (!prims) continue;
        for (auto& pr : prims->a) {
            if (pr.get("mode") && (int)pr.get("mode")->num() != 4) continue;
            const JVal* at = pr.get("attributes");
            const JVal* pa = at->get("POSITION"); const JVal* na = at->get("NORMAL");
            if (!pa || !na) continue;
            int c1, nc1, np_, sp, c2, nc2, nn_, sn;
            const unsigned char* pp = accPtr((int)pa->num(), c1, nc1, np_, sp);
            const unsigned char* pn = accPtr((int)na->num(), c2, nc2, nn_, sn);
            if (c1 != 5126 || c2 != 5126) continue;
            float cr = 0.8f, cg = 0.8f, cb = 0.8f;
            if (pr.get("material") && mats) {
                const JVal& mt = mats->a[(int)pr.get("material")->num()];
                const JVal* pbr = mt.get("pbrMetallicRoughness");
                const JVal* bc = pbr ? pbr->get("baseColorFactor") : nullptr;
                if (bc && bc->a.size() >= 3) {
                    // glTF baseColorFactor é linear — converte p/ sRGB (exibição direta)
                    auto l2s = [](float v) {
                        return v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.f / 2.4f) - 0.055f;
                    };
                    cr = l2s((float)bc->a[0].n); cg = l2s((float)bc->a[1].n); cb = l2s((float)bc->a[2].n);
                }
            }
            std::vector<unsigned> idx;
            if (pr.get("indices")) {
                int ci, nci, ni, si;
                const unsigned char* pi = accPtr((int)pr.get("indices")->num(), ci, nci, ni, si);
                idx.reserve(ni);
                for (int i = 0; i < ni; i++) {
                    const unsigned char* q = pi + (size_t)i * si;
                    idx.push_back(ci == 5123 ? *(const unsigned short*)q : ci == 5125 ? *(const unsigned*)q : *q);
                }
            } else { idx.reserve(np_); for (int i = 0; i < np_; i++) idx.push_back(i); }
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                for (int k = 0; k < 3; k++) {
                    const int vi = idx[i + k];
                    const float* P = accF3(pp, sp, vi);
                    const float* N = accF3(pn, sn, vi);
                    VSIn vv;
                    // glTF: nariz +Z, asas X, topo +Y → local: nariz +X, topo +Y, asas Z
                    // (rotação +90° em Y: x'=z, y'=y, z'=-x)
                    vv.x = P[2]; vv.y = P[1]; vv.z = -P[0];
                    vv.nx = N[2]; vv.ny = N[1]; vv.nz = -N[0];
                    vv.cr = cr; vv.cg = cg; vv.cb = cb; vv.u = vv.v = 0;
                    out.push_back(vv);
                }
            }
        }
    }
    return !out.empty();
}

// ---------- loader GLB completo (modelos com textura, ex.: sun.glb) ----------
// Cada primitiva vira uma "parte": vbuffer próprio + textura do material
// (baseColorTexture embutida, decodificada via WIC). Respeita a hierarquia
static Mat matQuat(float x, float y, float z, float w) {
    Mat r = matIdent();
    r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + z * w);     r.m[2] = 2 * (x * z - y * w);
    r.m[4] = 2 * (x * y - z * w);     r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + x * w);
    r.m[8] = 2 * (x * z + y * w);     r.m[9] = 2 * (y * z - x * w);     r.m[10] = 1 - 2 * (x * x + y * y);
    return r;
}

bool glbLoadModel(const char* path, std::vector<GlbPart>& parts) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); const long fsz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf(fsz);
    if (fread(buf.data(), 1, fsz, f) != (size_t)fsz) { fclose(f); return false; }
    fclose(f);
    if (fsz < 20 || memcmp(buf.data(), "glTF", 4)) return false;
    const unsigned jlen = *(const unsigned*)(buf.data() + 12);
    const unsigned char* json = buf.data() + 20;
    const unsigned char* bin = json + jlen;
    if (bin + 8 > buf.data() + fsz) return false;
    const unsigned blen = *(const unsigned*)bin;
    bin += 8;
    if (bin + blen > buf.data() + fsz) return false;

    std::string js((const char*)json, jlen);
    JVal root;
    jsVal(js.c_str(), root);
    const JVal* meshes = root.get("meshes");
    const JVal* accs = root.get("accessors");
    const JVal* bvs = root.get("bufferViews");
    const JVal* mats = root.get("materials");
    const JVal* nodes = root.get("nodes");
    const JVal* scenes = root.get("scenes");
    const JVal* texs = root.get("textures");
    const JVal* imgs = root.get("images");
    if (!meshes || !accs || !bvs || !nodes || !scenes) return false;

    auto accPtr = [&](int ai, int& comp, int& ncomp, int& cnt, int& stride) -> const unsigned char* {
        const JVal& a = accs->a[ai];
        const JVal* bvp = a.get("bufferView");
        if (!bvp || (int)bvp->num() >= (int)bvs->a.size()) return (const unsigned char*)nullptr;
        const JVal& bv = bvs->a[(int)bvp->num()];
        comp = (int)a.get("componentType")->num();
        cnt = (int)a.get("count")->num();
        const char* t = a.get("type") ? a.get("type")->s.c_str() : "SCALAR";
        ncomp = t[0] == 'S' ? 1 : t[1] == 'E' ? (t[3] == '2' ? 2 : t[3] == '3' ? 3 : 4) : 16;
        const int isz = comp == 5126 || comp == 5125 ? 4 : comp == 5123 ? 2 : 1;
        stride = bv.get("byteStride") ? (int)bv.get("byteStride")->num() : ncomp * isz;
        const JVal* bo = bv.get("byteOffset");            // byteOffset é opcional (default 0)
        return bin + (unsigned)(bo ? bo->num() : 0) + (unsigned)(a.get("byteOffset") ? a.get("byteOffset")->num() : 0);
    };

    // transform local do nó: matrix (col-major glTF → transposta p/ row-vector) ou TRS
    auto nodeLocal = [](const JVal& n) -> Mat {
        const JVal* mm = n.get("matrix");
        if (mm && mm->a.size() == 16) {
            Mat r;
            for (int i = 0; i < 16; i++) r.m[(i % 4) * 4 + i / 4] = (float)mm->a[i].n;
            return r;
        }
        Mat t = matIdent(), q = matIdent(), s = matIdent();
        const JVal* tv = n.get("translation");
        if (tv && tv->a.size() == 3) t = matTrans((float)tv->a[0].n, (float)tv->a[1].n, (float)tv->a[2].n);
        const JVal* qv = n.get("rotation");
        if (qv && qv->a.size() == 4) q = matQuat((float)qv->a[0].n, (float)qv->a[1].n, (float)qv->a[2].n, (float)qv->a[3].n);
        const JVal* sv = n.get("scale");
        if (sv && sv->a.size() == 3) {
            s.m[0] = (float)sv->a[0].n; s.m[5] = (float)sv->a[1].n; s.m[10] = (float)sv->a[2].n;
        }
        return matMul(matMul(s, q), t);   // row-vector: escala → rotação → translação
    };

    // textura baseColor do material → SRV (imagem embutida no chunk BIN)
    auto matTex = [&](int mi) -> ID3D11ShaderResourceView* {
        if (!mats || !texs || !imgs || mi < 0 || mi >= (int)mats->a.size()) return nullptr;
        const JVal* pbr = mats->a[mi].get("pbrMetallicRoughness");
        const JVal* bct = pbr ? pbr->get("baseColorTexture") : nullptr;
        if (!bct || !bct->get("index")) return nullptr;
        int ti = (int)bct->get("index")->num();
        if (ti < 0 || ti >= (int)texs->a.size()) return nullptr;
        const JVal* src = texs->a[ti].get("source");
        if (!src) return nullptr;
        int ii = (int)src->num();
        if (ii < 0 || ii >= (int)imgs->a.size()) return nullptr;
        const JVal* bvi = imgs->a[ii].get("bufferView");
        if (!bvi) return nullptr;
        const JVal& bv = bvs->a[(int)bvi->num()];
        const JVal* bo = bv.get("byteOffset");            // byteOffset é opcional (default 0)
        const JVal* bl = bv.get("byteLength");
        if (!bl) return nullptr;
        const unsigned char* px = bin + (unsigned)(bo ? bo->num() : 0);
        return texFromMem(px, (UINT)bl->num());
    };

    struct RawPart { std::vector<VSIn> v; ID3D11ShaderResourceView* srv; bool blend; };
    std::vector<RawPart> raw;

    // percorre a cena acumulando world = local × parent (convenção row-vector)
    std::function<void(int, const Mat&)> walk = [&](int ni, const Mat& parent) {
        if (ni < 0 || ni >= (int)nodes->a.size()) return;
        const JVal& n = nodes->a[ni];
        const Mat w = matMul(nodeLocal(n), parent);
        const JVal* mi = n.get("mesh");
        if (mi && (int)mi->num() < (int)meshes->a.size()) {
            const JVal* prims = meshes->a[(int)mi->num()].get("primitives");
            if (prims) for (auto& pr : prims->a) {
                if (pr.get("mode") && (int)pr.get("mode")->num() != 4) continue;
                const JVal* at = pr.get("attributes");
                if (!at) continue;
                const JVal* pa = at->get("POSITION"); const JVal* na = at->get("NORMAL");
                const JVal* ta = at->get("TEXCOORD_0");
                if (!pa || !na) continue;
                int c1, nc1, np_, sp, c2, nc2, nn_, sn, c3 = 0, nc3, nt_ = 0, st_ = 0;
                const unsigned char* pp = accPtr((int)pa->num(), c1, nc1, np_, sp);
                const unsigned char* pn = accPtr((int)na->num(), c2, nc2, nn_, sn);
                const unsigned char* pt = ta ? accPtr((int)ta->num(), c3, nc3, nt_, st_) : nullptr;
                if (!pp || !pn || c1 != 5126 || c2 != 5126) continue;
                RawPart rp = {};
                if (pr.get("material")) {
                    int mii = (int)pr.get("material")->num();
                    rp.srv = matTex(mii);
                    const JVal* am = mats && mii < (int)mats->a.size() ? mats->a[mii].get("alphaMode") : nullptr;
                    rp.blend = am && am->s == "BLEND";
                }
                std::vector<unsigned> idx;
                if (pr.get("indices")) {
                    int ci, nci, ni, si;
                    const unsigned char* pi = accPtr((int)pr.get("indices")->num(), ci, nci, ni, si);
                    if (!pi) continue;
                    idx.reserve(ni);
                    for (int i = 0; i < ni; i++) {
                        const unsigned char* qp = pi + (size_t)i * si;
                        idx.push_back(ci == 5123 ? *(const unsigned short*)qp : ci == 5125 ? *(const unsigned*)qp : *qp);
                    }
                } else { idx.reserve(np_); for (int i = 0; i < np_; i++) idx.push_back(i); }
                rp.v.reserve(idx.size());
                for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                    for (int k = 0; k < 3; k++) {
                        const int vi = idx[i + k];
                        const float* P = (const float*)(pp + (size_t)vi * sp);
                        const float* N = (const float*)(pn + (size_t)vi * sn);
                        VSIn vv = {};
                        // p' = p × w (row-vector); n' = normal × 3x3 de w
                        vv.x = P[0] * w.m[0] + P[1] * w.m[4] + P[2] * w.m[8] + w.m[12];
                        vv.y = P[0] * w.m[1] + P[1] * w.m[5] + P[2] * w.m[9] + w.m[13];
                        vv.z = P[0] * w.m[2] + P[1] * w.m[6] + P[2] * w.m[10] + w.m[14];
                        float nx = N[0] * w.m[0] + N[1] * w.m[4] + N[2] * w.m[8];
                        float ny = N[0] * w.m[1] + N[1] * w.m[5] + N[2] * w.m[9];
                        float nz = N[0] * w.m[2] + N[1] * w.m[6] + N[2] * w.m[10];
                        const float nl = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
                        vv.nx = nx / nl; vv.ny = ny / nl; vv.nz = nz / nl;
                        vv.cr = vv.cg = vv.cb = 1;
                        if (pt && nt_ > 0) {
                            const float* T = (const float*)(pt + (size_t)vi * st_);
                            vv.u = T[0]; vv.v = T[1];
                        }
                        rp.v.push_back(vv);
                    }
                }
                if (!rp.v.empty()) raw.push_back(std::move(rp));
            }
        }
        const JVal* ch = n.get("children");
        if (ch) for (auto& c : ch->a) walk((int)c.num(), w);
    };
    const JVal* roots = scenes->a.size() ? scenes->a[0].get("nodes") : nullptr;
    if (!roots) return false;
    for (auto& r : roots->a) walk((int)r.num(), matIdent());
    if (raw.empty()) return false;

    // normaliza: maior distância ao centro = raio 1
    float rMax = 0;
    for (auto& rp : raw) for (auto& q : rp.v)
        rMax = std::max(rMax, sqrtf(q.x * q.x + q.y * q.y + q.z * q.z));
    if (rMax <= 0) return false;
    const float is = 1.f / rMax;
    for (auto& rp : raw) {
        for (auto& q : rp.v) { q.x *= is; q.y *= is; q.z *= is; }
        GlbPart gp;
        gp.n = (int)rp.v.size();
        gp.vb = mkBuf(rp.v.data(), (int)rp.v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
        gp.srv = rp.srv; gp.blend = rp.blend;
        parts.push_back(gp);
    }
    return !parts.empty();
}

// sol — modelo Sketchfab "Unstable Star" (assets/models/src/sun.glb):
