// carmodel.h: a decoded .zft or .zdr entry (rpf9.h) as bones and meshes, highest detail, with what following bones and
// painting by zone needs. In glTF's axes (metres, y up, the front of a car towards -z). C++17, no library.
// Ported from vicerpf 0.9.6 src/model.rs and src/vehicle.rs (MIT, LICENSE-vicerpf.txt), by way of our
// carmesh.h. The paint zone's place in the vertex streams was found in the data.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace carmodel {
// A placement: a 3x3 part and a move. (a * b) does b first.
struct Placement {
    double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, t[3] = {0, 0, 0};
    void apply(const double v[3], double out[3]) const { for (int i = 0; i < 3; ++i) out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + t[i]; }
    Placement operator*(const Placement& b) const {
        Placement r;
        for (int i = 0; i < 3; ++i) { for (int j = 0; j < 3; ++j) { r.m[i][j] = 0; for (int k = 0; k < 3; ++k) r.m[i][j] += m[i][k] * b.m[k][j]; } }
        apply(b.t, r.t); return r;
    }
    double determinant() const { return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]); }
    // The 3x3 part's inverse, 0 for one that has none; `turned` for the matrix normals take (its transpose).
    void inverse3(double out[3][3], bool turned = false) const {
        const double det = determinant(), k = det ? 1 / det : 0;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
            const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, e = (i + 2) % 3;
            (turned ? out[j][i] : out[i][j]) = (m[a][c] * m[b][e] - m[a][e] * m[b][c]) * k;
        }
    }
};
inline Placement moved(double x, double y, double z) { Placement p; p.t[0] = x; p.t[1] = y; p.t[2] = z; return p; }
inline Placement scaled(double x, double y, double z) { Placement p; p.m[0][0] = x; p.m[1][1] = y; p.m[2][2] = z; return p; }
inline Placement turnedAbout(double x, double y, double z, double angle) {  // the axis a unit vector
    Placement p; const double c = std::cos(angle), s = std::sin(angle), a[3] = {x, y, z}, w[3][3] = {{0, -z, y}, {z, 0, -x}, {-y, x, 0}};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) p.m[i][j] = (i == j ? c : 0) + s * w[i][j] + (1 - c) * a[i] * a[j];
    return p;
}

struct Texture { uint32_t use; uint64_t name; };                                         // what the shader takes it for (joaat of the parameter), and the texture stores' key
struct Param { uint32_t name = 0; uint8_t count = 0; float v[8] = {}; };                     // a shader's float parameter (joaat of its name; up to 8 floats, as paint/zmodel.py reads them)
struct Shader { uint32_t name = 0; uint64_t diffuse = 0; std::vector<Texture> textures; std::vector<Param> params; };
struct Bone { std::string name; uint32_t hash = 0; int parent = -1; Placement place; };  // `place` in the model's space
struct Mesh {
    int shader = -1; std::vector<float> positions, normals, uvs, wrapUvs, atlasUvs, grimeUvs; std::vector<uint32_t> indices;  // normals and uvs may be empty; wrapUvs: stream 30, a wrap's UV set; atlasUvs: stream 31, the glass's sticker atlas (empty when none); grimeUvs: stream 29, the paint's second UV set (one unwrap of the body: paint/wear.py)
    int influences = 0; std::vector<uint16_t> joints; std::vector<uint8_t> weights;               // 0, 4 or 8 bones a vertex
    std::vector<uint8_t> areas;                                                                   // byte 0 of stream 24, a byte a vertex: the sticker area (window and body stickers), empty when none
    std::vector<uint8_t> zones, tints;                                                            // a byte a vertex, empty when the model has none (tints: a lamp's colour, stream 25 byte 0; a tyre's 128 on the tread, stream 26 byte 1)
    size_t vertices() const { return positions.size() / 3; }
    int mainBone(size_t v) const {                                                                // the bone with the most weight, -1 when it follows none
        if (!influences) return -1;
        size_t best = v * influences; for (size_t k = best + 1; k < (v + 1) * influences; ++k) if (weights[k] > weights[best]) best = k;
        return joints[best];
    }
};
struct Bound { float radius, halfWidth; };                                                        // a wheel's collision cylinder
struct Model {
    std::vector<Shader> shaders; std::vector<Bone> bones; std::vector<Mesh> meshes; std::unordered_map<uint32_t, int> boneOf; std::unordered_map<uint32_t, Bound> bounds;
    int bone(uint32_t hash) const { const auto i = boneOf.find(hash); return i == boneOf.end() ? -1 : i->second; }
    double halfHeight() const { double top = 0; for (const Mesh& m : meshes) for (size_t i = 1; i < m.positions.size(); i += 3) top = (std::max)(top, std::fabs(double(m.positions[i]))); return top; }
};

constexpr uint32_t kDiffuse = 0xC8E8C282, kLampShader = 0x389206D1, kGlassShader = 0xFA9CC069, kTyreShader = 0x99AD6FC9;
constexpr uint64_t kNoTexture = 0x5D7A3A87CC19967Dull;

// The entry's memory: a virtual block (pointers 0x5000'0000 on) and then a physical one (0x6000'0000 on). A read outside
// it gives 0 and sets `bad`.
class Page {
    const uint8_t* d; size_t n, virt;
    template <class T> T get(size_t o) { T v{}; if (o > n || sizeof v > n - o) bad = true; else memcpy(&v, d + o, sizeof v); return v; }
public:
    bool bad = false;
    Page(const uint8_t* data, size_t size, size_t virtualSize) : d(data), n(size), virt((std::min)(virtualSize, size)) {}
    size_t virtualSize() const { return virt; }
    bool inside(size_t at, size_t bytes) const { return at <= n && bytes <= n - at; }
    uint8_t u8(size_t o) { return get<uint8_t>(o); }
    uint16_t u16(size_t o) { return get<uint16_t>(o); }
    uint32_t u32(size_t o) { return get<uint32_t>(o); }
    uint64_t u64(size_t o) { return get<uint64_t>(o); }
    float f32(size_t o) { return get<float>(o); }
    // Where a pointer leads, 0 when it isn't one (nothing we look for lies at 0). These never set `bad`.
    size_t virtualAt(size_t o) const { uint64_t p = 0; if (!inside(o, 8)) return 0; memcpy(&p, d + o, 8); p -= 0x50000000ull; return p < virt ? size_t(p) : 0; }
    size_t physicalAt(size_t o) const { uint64_t p = 0; if (!inside(o, 8)) return 0; memcpy(&p, d + o, 8); p -= 0x60000000ull; return p < n - virt ? virt + size_t(p) : 0; }
    std::string text(size_t o) const { std::string s; for (; o < virt && d[o] && s.size() < 128; ++o) s += char(d[o]); return s; }
};

namespace detail {
struct Stream { size_t at; int size, format; };
struct Buffer {  // a geometry's vertex buffer
    size_t data, declaration;
    Stream stream(Page& r, int slot) const { return {data + r.u32(declaration + 4 * slot), r.u8(declaration + 0xD0 + slot), r.u8(declaration + 0x104 + slot)}; }
};
inline bool looksLikeGeometry(const Page& r, size_t g) {
    const size_t vb = r.virtualAt(g + 8), m = r.virtualAt(g + 0x40), meshlets = m ? r.virtualAt(m) : 0;
    return vb && meshlets && r.physicalAt(vb + 0x18) && r.virtualAt(vb + 0x40) && r.physicalAt(meshlets + 0x18);
}
// The models of a list, when it is one.
inline bool modelList(Page& r, size_t list, std::vector<size_t>* out) {
    const size_t a = r.virtualAt(list), n = r.inside(list + 8, 2) ? r.u16(list + 8) : 0; if (!a || !n || n > 64) return false;
    out->clear();
    for (size_t i = 0; i < n; ++i) {
        const size_t m = r.virtualAt(a + 8 * i), g = m ? r.virtualAt(m + 8) : 0, count = m && r.inside(m, 0x38) ? r.u16(m + 0x36) : 0;
        if (!g || !count || count > 1024) return false;
        for (size_t k = 0; k < count; ++k) if (const size_t q = r.virtualAt(g + 8 * k); !q || !looksLikeGeometry(r, q)) return false;
        out->push_back(m);
    }
    return true;
}
inline std::vector<Shader> shaders(Page& r, size_t group) {
    std::vector<Shader> out; const size_t a = r.virtualAt(group + 0x10), n = r.u16(group + 0x18);
    for (size_t i = 0; a && i < n && i < 4096; ++i) {
        Shader s;
        if (const size_t at = r.virtualAt(a + 8 * i)) {
            s.name = r.u32(at); const size_t tex = r.virtualAt(at + 0x10), par = r.virtualAt(at + 0x20); const int count = par ? r.u8(par + 1) : 0;
            // the float parameters follow the textures in the list: each `hash, word`, its floats at (word >> 8 & 0x1FF) in the
            // value block (+8 from the pointer at +8), (word >> 22 & 7) of them
            if (const size_t val = r.virtualAt(at + 8); par && val) for (int k = count, all = r.u8(par + 4); k < all; ++k) {
                const uint32_t w = r.u32(par + 12 + 8 * k); Param q; q.name = r.u32(par + 8 + 8 * k); q.count = uint8_t(w >> 22 & 7);
                for (int c = 0; c < q.count; ++c) q.v[c] = r.f32(val + 8 + (w >> 8 & 0x1FF) + 4 * size_t(c));
                s.params.push_back(q);
            }
            for (int k = 0; tex && k < count; ++k) {
                const size_t t = r.virtualAt(tex + 8 * size_t(r.u32(par + 12 + 8 * k) / 4)), h = t ? r.virtualAt(t + 0x30) : 0; if (!h) continue;
                const Texture x{r.u32(par + 8 + 8 * k), r.u64(h + 8)}; if (!x.name || x.name == kNoTexture) continue;
                s.textures.push_back(x); if (x.use == kDiffuse) s.diffuse = x.name;
            }
        }
        out.push_back(std::move(s));
    }
    return out;
}
// The game's axes (x right, y forward, z up) to glTF's.
inline void toGltf(const float v[3], float* out) { out[0] = v[0]; out[1] = v[2]; out[2] = -v[1]; }
inline Placement toGltf(const Placement& g) {
    static const int from[3] = {0, 2, 1}; static const double sign[3] = {1, 1, -1}; Placement p;
    for (int i = 0; i < 3; ++i) { p.t[i] = sign[i] * g.t[from[i]]; for (int j = 0; j < 3; ++j) p.m[i][j] = sign[i] * sign[j] * g.m[from[i]][from[j]]; }
    return p;
}
inline bool skeleton(Page& r, size_t s, std::vector<Bone>* out) {
    const size_t a = r.virtualAt(s + 0x28), n = r.u16(s + 0x6C); if (!a || !n || n > 4096 || !r.inside(a, 0x50 * n)) return false;
    std::vector<Placement> game;  // before the change of axes
    for (size_t i = 0; i < n; ++i) {
        const size_t b = a + 0x50 * i; Bone bone; bone.hash = r.u32(b + 0x1C); bone.parent = int16_t(r.u16(b + 0x46)); if (bone.parent >= int(i)) return false;
        if (const size_t name = r.virtualAt(b + 0x30)) bone.name = r.text(name);
        const double x = r.f32(b), y = r.f32(b + 4), z = r.f32(b + 8), w = r.f32(b + 12); Placement p;
        const double q[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)}, {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)}, {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        for (int k = 0; k < 3; ++k) { p.t[k] = r.f32(b + 0x10 + 4 * k); for (int j = 0; j < 3; ++j) p.m[k][j] = q[k][j] * r.f32(b + 0x20 + 4 * j); }
        game.push_back(bone.parent >= 0 ? game[bone.parent] * p : p); bone.place = toGltf(game.back()); out->push_back(std::move(bone));
    }
    return true;
}
// The triangles: meshlets of up to 128 vertices each, three 7-bit numbers a triangle.
inline bool triangles(Page& r, size_t geometry, std::vector<uint32_t>* out, uint32_t* top) {
    const size_t buffer = r.virtualAt(r.virtualAt(geometry + 0x40)), at = r.physicalAt(buffer + 0x18), length = size_t(r.u32(buffer + 8)) * (r.u16(buffer + 12) & 0xFFF);
    const size_t count = r.u16(at), triCount = r.u32(at + 4), refCount = r.u32(at + 8), tris = at + 12 + 16 * count, refs = tris + 4 * triCount;
    if (r.bad || triCount > 2000000 || refCount > 4000000 || !r.inside(tris, 4 * triCount)) return false;
    const bool wide = length && 12 + 16 * count + 4 * triCount + 2 * refCount > length; const size_t each = wide ? 4 : 2;
    if (!r.inside(refs, each * refCount)) return false;
    std::vector<std::pair<size_t, size_t>> start(count + 1, {refCount, triCount}); size_t lastRef = 0, lastTri = 0;
    for (size_t k = 0; k < count; ++k) {  // the two starts are 16 bits and go round
        size_t v = r.u16(at + 16 + 16 * k), t = r.u16(at + 18 + 16 * k); while (v < lastRef) v += 65536; while (t < lastTri) t += 65536;
        start[k] = {lastRef = v, lastTri = t};
    }
    out->reserve(3 * triCount); *top = 0;
    for (size_t k = 0; k < count; ++k) {
        const size_t v0 = start[k].first, t0 = start[k].second, v1 = start[k + 1].first, t1 = start[k + 1].second; if (t0 > t1 || t1 > triCount || v0 > v1 || v1 > refCount) return false;
        for (size_t t = t0; t < t1; ++t) {
            const uint32_t q = r.u32(tris + 4 * t);
            for (int s = 0; s < 21; s += 7) {
                const size_t l = q >> s & 127; if (l >= v1 - v0) return false;
                const uint32_t i = wide ? r.u32(refs + 4 * (v0 + l)) : r.u16(refs + 2 * (v0 + l)); out->push_back(i); *top = (std::max)(*top, i);
            }
        }
    }
    return !r.bad;
}
inline bool positions(Page& r, const Buffer& b, size_t n, std::vector<float>* out) {
    const Stream s = b.stream(r, 0); out->resize(3 * n); if (!r.inside(s.at, s.size * n)) return false;
    if (s.size == 12 && s.format == 6) { for (size_t i = 0; i < n; ++i) { const float v[3] = {r.f32(s.at + 12 * i), r.f32(s.at + 12 * i + 4), r.f32(s.at + 12 * i + 8)}; toGltf(v, &(*out)[3 * i]); } return true; }
    if (s.size != 8 || s.format != 0x10) return false;
    float move[3], scale[3]; for (int k = 0; k < 3; ++k) { move[k] = r.f32(b.data + 0x60 + 4 * k); scale[k] = r.f32(b.data + 0x70 + 4 * k); }
    static const int orders[3][3] = {{2, 1, 0}, {1, 2, 0}, {0, 1, 2}}; const uint32_t order = r.u32(b.data + 0x6C); if (order > 2) return false;
    for (size_t i = 0; i < n; ++i) {
        const uint64_t q = r.u64(s.at + 8 * i); const float f[3] = {float(q >> 8 & 0xFFFFFF) * scale[0] + move[0], float((q >> 32 & 0xFFFF) << 8 | (q & 255)) * scale[1] + move[1], float(q >> 48) * scale[2] + move[2]};
        const float v[3] = {f[orders[order][0]], f[orders[order][1]], f[orders[order][2]]}; toGltf(v, &(*out)[3 * i]);
    }
    return true;
}
inline void normals(Page& r, const Buffer& b, size_t n, std::vector<float>* out) {
    const Stream s = b.stream(r, 4); const bool packed = s.size == 4 && (s.format == 0x29 || s.format == 0x18), plain = s.size == 12 && s.format == 6; if ((!packed && !plain) || !r.inside(s.at, s.size * n)) return;
    out->resize(3 * n);
    for (size_t i = 0; i < n; ++i) {
        float v[3];
        if (plain) for (int k = 0; k < 3; ++k) v[k] = r.f32(s.at + 12 * i + 4 * k);
        else {
            const uint32_t q = r.u32(s.at + 4 * i); const bool octahedral = s.format == 0x29; const int bits = octahedral && !(q >> 31) ? 8 : 10; const uint32_t mask = (1u << bits) - 1;
            for (int k = 0; k < 3; ++k) v[k] = float(q >> bits * k & mask) / mask * 2 - 1;
            if (octahedral) { v[2] = 1 - std::fabs(v[0]) - std::fabs(v[1]); const float f = (std::max)(-v[2], 0.f); v[0] -= std::copysign(f, v[0]); v[1] -= std::copysign(f, v[1]); }
        }
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) for (float& c : v) c /= l; else { v[0] = v[1] = 0; v[2] = 1; }
        toGltf(v, &(*out)[3 * i]);
    }
}
inline void uvs(Page& r, const Buffer& b, size_t n, std::vector<float>* out, int slot = 28) {
    const Stream s = b.stream(r, slot); const bool halves = s.size == 4 && s.format == 0x26; if ((!halves && !(s.size == 8 && s.format == 0x10)) || !r.inside(s.at, s.size * n)) return;
    out->resize(2 * n); for (size_t i = 0; i < 2 * n; ++i) (*out)[i] = halves ? float(int16_t(r.u16(s.at + 2 * i))) / 8192 : r.f32(s.at + 4 * i);
}
// The bones a vertex follows: up to four in each of two sets of streams. Nothing when a number leads to no bone.
inline void skin(Page& r, const Buffer& b, size_t n, size_t boneCount, Mesh* m) {
    const int sets = b.stream(r, 20).size ? (b.stream(r, 21).size ? 2 : 1) : 0; if (!sets || !boneCount) return;
    const int each = 4 * sets; m->joints.assign(n * each, 0); m->weights.assign(n * each, 0); m->influences = each;
    auto drop = [&] { m->joints.clear(); m->weights.clear(); m->influences = 0; };
    for (int set = 0; set < sets; ++set) {
        const Stream j = b.stream(r, 20 + set), w = b.stream(r, 16 + set); int width, count;
        if (j.size == 1 && j.format == 0x3E) width = 1, count = 1; else if (j.size == 2 && j.format == 0x39) width = 2, count = 1; else if (j.size == 4 && j.format == 0x1E) width = 1, count = 4;
        else if (j.size == 8 && j.format == 0x0C) width = 2, count = 4; else if (j.size == 16 && j.format == 0x03) width = 4, count = 4; else return drop();
        if (w.size && (w.size != 4 || w.format != 0x1C)) return drop();
        if (!r.inside(j.at, j.size * n) || !r.inside(w.at, w.size * n)) return drop();
        for (size_t i = 0; i < n; ++i) for (int k = 0; k < count; ++k) {
            const uint8_t weight = w.size ? r.u8(w.at + 4 * i + k) : k ? 0 : 255; if (!weight) continue;
            const size_t at = j.at + j.size * i + width * k; const uint32_t bone = width == 1 ? r.u8(at) : width == 2 ? r.u16(at) : r.u32(at) & 0xFFF; if (bone >= boneCount) return drop();
            m->joints[i * each + 4 * set + k] = uint16_t(bone); m->weights[i * each + 4 * set + k] = weight;
        }
    }
}
// One byte of a four-byte stream, for each vertex.
inline void channel(Page& r, const Buffer& b, size_t n, int slot, int byte, std::vector<uint8_t>* out) {
    const Stream s = b.stream(r, slot); if (s.size != 4 || !r.inside(s.at, 4 * n)) return;
    out->resize(n); for (size_t i = 0; i < n; ++i) (*out)[i] = r.u8(s.at + 4 * i + byte);
}
inline bool mesh(Page& r, size_t geometry, uint32_t shaderName, size_t boneCount, Mesh* m) {
    const size_t vb = r.virtualAt(geometry + 8); const Buffer b{r.physicalAt(vb + 0x18), r.virtualAt(vb + 0x40)}; uint32_t top = 0;
    if (!r.inside(b.declaration, 0x138) || !triangles(r, geometry, &m->indices, &top) || top > 4000000) return false;
    if (m->indices.empty()) return true;
    const size_t n = size_t(top) + 1; if (!positions(r, b, n, &m->positions)) return false;
    normals(r, b, n, &m->normals); uvs(r, b, n, &m->uvs); uvs(r, b, n, &m->wrapUvs, 30); uvs(r, b, n, &m->atlasUvs, 31); uvs(r, b, n, &m->grimeUvs, 29); skin(r, b, n, boneCount, m);
    channel(r, b, n, shaderName == 0x4AA38282 ? 25 : 24, shaderName == 0x4AA38282 ? 3 : 0, &m->areas);  // the paint shader keeps its sticker area in stream 25 byte 3 (63 = none; paint CHANGES.md item 54)
    if (shaderName == kGlassShader) channel(r, b, n, 25, 3, &m->zones); else channel(r, b, n, 24, shaderName == kLampShader ? 2 : 3, &m->zones);
    if (shaderName == kLampShader) channel(r, b, n, 25, 0, &m->tints);
    else if (shaderName == kTyreShader) channel(r, b, n, 26, 1, &m->tints);  // 128 on the tread, 20 on the walls (paint/zones.py)
    return !r.bad;
}
// The wheels' cylinders of a fragment, by the bone they belong to.
inline void bounds(Page& r, std::unordered_map<uint32_t, Bound>* out) {
    const size_t groups = r.virtualAt(0x20), children = r.virtualAt(0x28), a = r.virtualAt(0x10), c = a ? r.virtualAt(a + 0x20) : 0, list = c ? r.virtualAt(c + 0x70) : 0; if (!groups || !children || !list) return;
    for (size_t i = 0, n = r.inside(0x34, 2) ? r.u16(0x34) : 0; i < n; ++i) {
        const size_t g = groups + 0x70 * i; if (!r.inside(g, 0x70)) return;
        const size_t child = children + 0x50 * size_t(r.u16(g + 0x1A)); if (!r.inside(child, 0x50)) continue;
        const size_t b = r.virtualAt(list + 8 * size_t(r.u16(child + 0x4A))); if (!b || !r.inside(b, 0x2C)) continue;
        const Bound q{r.f32(b + 0x28), r.f32(b + 0x20)}; if (q.radius > 0 && q.radius < 10 && q.halfWidth > 0 && q.halfWidth < 10) (*out)[r.u32(g + 8)] = q;
    }
}
}  // namespace detail

// False when the entry isn't a model, or is one of a form that isn't known. `fragment`: a .zft, which can have wheels' bounds.
inline bool read(const std::vector<uint8_t>& bytes, size_t virtualSize, bool fragment, Model* out) {
    Page r(bytes.data(), bytes.size(), virtualSize); std::vector<size_t> models; bool any = false; *out = {};
    for (size_t o = 0; o + 0x60 < r.virtualSize(); o += 16) {  // drawables are told by their shape: an entry can hold several
        const size_t list = r.virtualAt(o + 0x50); if (!list || !detail::modelList(r, list, &models)) continue;
        const size_t group = r.virtualAt(o + 0x10), firstShader = group ? out->shaders.size() : 0; if (!group && r.u64(o + 0x10)) continue;  // one without shaders uses the first one's
        if (group) for (Shader& s : detail::shaders(r, group)) out->shaders.push_back(std::move(s));
        const size_t shaderCount = group ? out->shaders.size() - firstShader : out->shaders.size();
        std::vector<Bone> bones; if (const size_t s = r.virtualAt(o + 0x18); s && !detail::skeleton(r, s, &bones)) bones.clear();
        if (out->bones.empty()) out->bones = bones;
        const size_t boneCount = bones.size() == out->bones.size() ? bones.size() : 0;  // a second drawable has the first one's skeleton, or none we use
        for (size_t m : models) {
            const size_t list2 = r.virtualAt(m + 8), count = r.u16(m + 0x36), map = r.virtualAt(m + 0x20);
            for (size_t i = 0; i < count; ++i) {
                const size_t s = map ? r.u16(map + 2 * i) : 0; Mesh q; if (s < shaderCount) q.shader = int(firstShader + s);
                if (!detail::mesh(r, r.virtualAt(list2 + 8 * i), q.shader < 0 ? 0 : out->shaders[q.shader].name, boneCount, &q)) return false;
                if (!q.indices.empty()) { out->meshes.push_back(std::move(q)); any = true; }
            }
        }
    }
    for (size_t i = 0; i < out->bones.size(); ++i) out->boneOf.emplace(out->bones[i].hash, int(i));
    if (fragment) detail::bounds(r, &out->bounds);
    return any;
}
}  // namespace carmodel
