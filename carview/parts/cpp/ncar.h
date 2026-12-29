// ncar.h: one saved car's 3D model as one small file (.ncar), C++17. Our own format and code.
// The file: Head, then a body (packed with Windows' own XPRESS_HUFF, cabinet.dll): Part[], Material[], Texture[], Vertex[], uint16 index[], pixels,
// then (version 2) a second UV pair for each vertex (half floats: the wrap's UVs, vertex stream 30; a picture picks set 0 or 1).
// Everything in the body can go to the graphics card as it is: 16-byte vertices, 16-bit indices, BC1/BC3 textures with their smaller sizes.
#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "speed.h"

namespace ncar {
constexpr uint32_t kMagic = 0x5241434E, kVersion = 2;  // "NCAR"; a new number makes every kept file be made again
struct Head { uint32_t magic, version; uint64_t key; uint32_t parts, materials, textures, vertices, indices, pixels; float lo[3], hi[3]; uint32_t bodySize, packedSize; uint64_t check; };
struct Vertex { uint16_t p[3], spare; int16_t n[2]; uint16_t uv[2]; };  // DXGI: R16G16B16A16_UNORM (+ Part's lo and size), R16G16_SNORM (octahedral), R16G16_FLOAT
struct Part { uint32_t firstVertex, vertices, firstIndex, indices; float lo[3], size[3]; uint32_t material, tag; };  // indices count from firstVertex
struct Material { char name[32]; float color[4], metal, rough, glow[3]; uint32_t flags; int32_t colorTex, normalTex; uint64_t colorHash; };  // flags: 1 see-through, 2 cut-out, 4 both sides; colorHash: the game's texture when it isn't in the file
struct Texture { uint32_t w, h, mips, format, offset, size; };  // format: a DXGI number, 71 BC1 or 77 BC3
static_assert(sizeof(Head) == 80 && sizeof(Vertex) == 16 && sizeof(Part) == 48 && sizeof(Material) == 88 && sizeof(Texture) == 24, "the file's layout");

// Windows' own compressor (Windows 8 and later), taken from cabinet.dll at run time: no link flag and no _WIN32_WINNT needed.
struct Packer {
    BOOL(WINAPI* makeC)(DWORD, void*, HANDLE*) = nullptr; BOOL(WINAPI* pack)(HANDLE, const void*, SIZE_T, void*, SIZE_T, SIZE_T*) = nullptr; BOOL(WINAPI* endC)(HANDLE) = nullptr;
    BOOL(WINAPI* makeD)(DWORD, void*, HANDLE*) = nullptr; BOOL(WINAPI* unpack)(HANDLE, const void*, SIZE_T, void*, SIZE_T, SIZE_T*) = nullptr; BOOL(WINAPI* endD)(HANDLE) = nullptr;
    static const Packer& get() {
        static const Packer p = [] {
            Packer q; const HMODULE m = LoadLibraryExW(L"cabinet.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto f = [&](auto& to, const char* n) { to = m ? reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, n))) : nullptr; };
            f(q.makeC, "CreateCompressor"); f(q.pack, "Compress"); f(q.endC, "CloseCompressor"); f(q.makeD, "CreateDecompressor"); f(q.unpack, "Decompress"); f(q.endD, "CloseDecompressor"); return q;
        }();
        return p;
    }
};
constexpr DWORD kPack = 4;  // COMPRESS_ALGORITHM_XPRESS_HUFF

inline uint64_t mix(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; return h ^ h >> 32; }
inline uint64_t hash(const void* d, size_t n, uint64_t h = 0x6E6F636174ull) {
    const uint8_t* p = (const uint8_t*)d; uint64_t v;
    for (; n >= 8; n -= 8, p += 8) { memcpy(&v, p, 8); h = mix(h, v); }
    v = 0; memcpy(&v, p, n); return mix(h, v ^ uint64_t(n) << 56);
}
// The name of a car's file: what is on it, not what it is called or where it is saved. `line` is a saved line, name|model|key|...|slot:part,slot:part
// The order of the parts doesn't matter; empty slots (part 0) don't count. `game`: the archive's size and time, so a game update makes new files.
inline uint64_t keyOf(const std::string& line, uint64_t gameSize, uint64_t gameStamp) {
    std::vector<std::string> f(1);
    for (char c : line) if (c == '|') f.emplace_back(); else if (c != '\r' && c != '\n') f.back() += c;
    uint64_t h = mix(mix(kVersion, gameSize), gameStamp);
    for (size_t i = 1; i < f.size(); ++i) {
        if (f[i].find(':') == std::string::npos) { h = hash(f[i].data(), f[i].size(), h); continue; }
        std::vector<std::string> parts(1);
        for (char c : f[i]) if (c == ',') parts.emplace_back(); else parts.back() += c;
        std::sort(parts.begin(), parts.end());
        for (const auto& p : parts) if (p.size() > 2 && p.substr(p.size() - 2) != ":0") h = hash(p.data(), p.size(), h);
    }
    return h;
}

struct Model {
    Head head{}; std::vector<uint8_t> body;
    const Part* parts = nullptr; const Material* materials = nullptr; const Texture* textures = nullptr; const Vertex* vertices = nullptr; const uint16_t* indices = nullptr; const uint8_t* pixels = nullptr;
    const uint16_t* uv1 = nullptr;  // two half floats a vertex: the second UV set
    // points the tables into the body; false when anything in it leads outside
    bool wire() {
        const Head& h = head; uint64_t at = 0; const uint8_t* b = body.data();
        auto take = [&](uint64_t n) { const uint8_t* p = b + (std::min)(at, uint64_t(body.size())); at += n; return p; };
        parts = (const Part*)take(uint64_t(h.parts) * sizeof(Part)); materials = (const Material*)take(uint64_t(h.materials) * sizeof(Material));
        at = (at + 15) & ~15ull; textures = (const Texture*)take(uint64_t(h.textures) * sizeof(Texture)); at = (at + 15) & ~15ull;
        vertices = (const Vertex*)take(uint64_t(h.vertices) * sizeof(Vertex)); indices = (const uint16_t*)take(uint64_t(h.indices) * 2);
        at = (at + 15) & ~15ull; pixels = take(h.pixels);
        at = (at + 15) & ~15ull; uv1 = (const uint16_t*)take(uint64_t(h.vertices) * 4);
        if (at != body.size()) return false;
        for (uint32_t i = 0; i < h.parts; ++i) {
            const Part& p = parts[i];
            if (uint64_t(p.firstVertex) + p.vertices > h.vertices || uint64_t(p.firstIndex) + p.indices > h.indices || p.vertices > 65536 || p.indices % 3 || p.material >= h.materials) return false;
            uint32_t top = 0; for (uint32_t k = 0; k < p.indices; ++k) top = (std::max)(top, uint32_t(indices[p.firstIndex + k]));
            if (p.indices && top >= p.vertices) return false;
        }
        for (uint32_t i = 0; i < h.materials; ++i) for (int32_t t : {materials[i].colorTex, materials[i].normalTex}) if (t < -1 || t >= int32_t(h.textures)) return false;
        for (uint32_t i = 0; i < h.textures; ++i) {
            const Texture& t = textures[i]; uint64_t n = 0;
            if (!t.w || !t.h || t.w > 4096 || t.h > 4096 || !t.mips || t.mips > 13 || (t.format != 71 && t.format != 77)) return false;
            for (uint32_t m = 0; m < t.mips; ++m) n += uint64_t(((std::max)(t.w >> m, 1u) + 3) / 4) * (((std::max)(t.h >> m, 1u) + 3) / 4) * (t.format == 71 ? 8 : 16);
            if (n != t.size || uint64_t(t.offset) + t.size > h.pixels) return false;
        }
        return true;
    }
};

inline bool readAll(const std::wstring& path, std::vector<uint8_t>* out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER s{}; DWORD got = 0; bool ok = GetFileSizeEx(f, &s) && s.QuadPart > 0 && s.QuadPart < (64 << 20);
    if (ok) { out->resize(size_t(s.QuadPart)); ok = ReadFile(f, out->data(), DWORD(out->size()), &got, nullptr) && got == out->size(); }
    CloseHandle(f); return ok;
}
// Loads a car's file. `key` 0: any. False when there is none, or it is damaged, old or another car's: make it again then.
inline bool load(const std::wstring& path, uint64_t key, Model* m) {
    std::vector<uint8_t> f;
    if (!readAll(path, &f) || f.size() < sizeof(Head)) return false;
    Head& h = m->head; memcpy(&h, f.data(), sizeof h);
    if (h.magic != kMagic || h.version != kVersion || (key && h.key != key) || h.packedSize != f.size() - sizeof h || h.bodySize > (128u << 20)) return false;
    if (hash(f.data() + sizeof h, h.packedSize) != h.check) return false;
    m->body.resize(h.bodySize);
    if (h.packedSize == h.bodySize) memcpy(m->body.data(), f.data() + sizeof h, h.bodySize);
    else {
        const Packer& z = Packer::get(); HANDLE d = nullptr; SIZE_T n = 0;
        if (!z.makeD || !z.unpack || !z.endD || !z.makeD(kPack, nullptr, &d)) return false;
        const BOOL ok = z.unpack(d, f.data() + sizeof h, h.packedSize, m->body.data(), h.bodySize, &n);
        z.endD(d); if (!ok || n != h.bodySize) return false;
    }
    return m->wire();
}

// Keeps a folder of cars under `most` bytes: the ones not used for the longest go first, `keep` never. Call touch() when a car is shown.
inline void touch(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return;
    FILETIME t; GetSystemTimeAsFileTime(&t); SetFileTime(f, nullptr, nullptr, &t); CloseHandle(f);
}
inline uint64_t trim(const std::wstring& dir, uint64_t most, const std::wstring& keep = L"") {
    struct F { uint64_t time, size; std::wstring name; }; std::vector<F> all; uint64_t sum = 0; WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\*.ncar").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return 0;
    do { if (d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue; all.push_back({uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime, uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow, d.cFileName}); sum += all.back().size; } while (FindNextFileW(h, &d));
    FindClose(h); std::sort(all.begin(), all.end(), [](const F& a, const F& b) { return a.time < b.time; });
    for (const F& f : all) { if (sum <= most) break; if (f.name != keep && DeleteFileW((dir + L"\\" + f.name).c_str())) sum -= f.size; }
    return sum;
}

inline uint16_t half(float f) {
    uint32_t x; memcpy(&x, &f, 4); const uint32_t s = x >> 16 & 0x8000; const int e = int(x >> 23 & 255) - 112; const uint32_t m = x & 0x7FFFFF;
    if (e <= 0) { if (e < -10) return uint16_t(s); const uint32_t v = (m | 0x800000) >> (14 - e); return uint16_t(s | v); }
    return e >= 31 ? uint16_t(s | 0x7BFF) : uint16_t((s | uint32_t(e) << 10 | m >> 13) + (m >> 12 & 1));
}
inline float unhalf(uint16_t h) { const int e = h >> 10 & 31; const float m = float(h & 1023) / 1024, v = e ? std::ldexp(1 + m, e - 15) : std::ldexp(m, -14); return h & 0x8000 ? -v : v; }
inline void oct(const float n[3], int16_t out[2]) {
    const float l = std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]); float x = l > 0 ? n[0] / l : 0, y = l > 0 ? n[1] / l : 0;
    if (n[2] < 0) { const float a = (1 - std::fabs(y)) * (x < 0 ? -1.f : 1.f), b = (1 - std::fabs(x)) * (y < 0 ? -1.f : 1.f); x = a; y = b; }
    out[0] = int16_t(std::lround(x * 32767)); out[1] = int16_t(std::lround(y * 32767));
}
inline void unoct(const int16_t in[2], float n[3]) {
    float x = in[0] / 32767.f, y = in[1] / 32767.f, z = 1 - std::fabs(x) - std::fabs(y); const float t = (std::max)(-z, 0.f);
    x += x >= 0 ? -t : t; y += y >= 0 ? -t : t; const float l = std::sqrt(x * x + y * y + z * z); n[0] = x / l; n[1] = y / l; n[2] = z / l;
}
// one vertex as floats, for a renderer on the processor (and the tests)
inline void unpack(const Part& p, const Vertex& v, float pos[3], float nor[3], float uv[2]) {
    for (int k = 0; k < 3; ++k) pos[k] = p.lo[k] + v.p[k] * p.size[k] / 65535.f;
    unoct(v.n, nor); uv[0] = unhalf(v.uv[0]); uv[1] = unhalf(v.uv[1]);
}

// ---- BC1 and BC3 (a plain fit along the colours' main direction) ----
inline uint16_t to565(const float c[3]) { auto q = [](float v, int m) { return uint32_t(std::lround((std::min)((std::max)(v, 0.f), 255.f) * m / 255)); }; return uint16_t(q(c[0], 31) << 11 | q(c[1], 63) << 5 | q(c[2], 31)); }
inline void from565(uint16_t v, int c[3]) { c[0] = (v >> 11) * 255 / 31; c[1] = (v >> 5 & 63) * 255 / 63; c[2] = (v & 31) * 255 / 31; }
inline void block(const uint8_t px[64], uint8_t* out, bool alpha) {
    if (alpha) {
        int hi = 0, lo = 255; for (int i = 0; i < 16; ++i) { hi = (std::max)(hi, int(px[4 * i + 3])); lo = (std::min)(lo, int(px[4 * i + 3])); }
        out[0] = uint8_t(hi); out[1] = uint8_t(lo); uint64_t bits = 0;
        if (hi > lo) for (int i = 0; i < 16; ++i) { const int s = ((hi - px[4 * i + 3]) * 7 + (hi - lo) / 2) / (hi - lo); bits |= uint64_t(s == 0 ? 0 : s == 7 ? 1 : s + 1) << 3 * i; }
        memcpy(out + 2, &bits, 6); out += 8;
    }
    float mean[3] = {}, c[6] = {}, ax[3] = {1, 1, 1};
    for (int i = 0; i < 16; ++i) for (int k = 0; k < 3; ++k) mean[k] += px[4 * i + k] / 16.f;
    for (int i = 0; i < 16; ++i) { const float r = px[4 * i] - mean[0], g = px[4 * i + 1] - mean[1], b = px[4 * i + 2] - mean[2]; c[0] += r * r; c[1] += r * g; c[2] += r * b; c[3] += g * g; c[4] += g * b; c[5] += b * b; }
    for (int n = 0; n < 6; ++n) { const float x = c[0] * ax[0] + c[1] * ax[1] + c[2] * ax[2], y = c[1] * ax[0] + c[3] * ax[1] + c[4] * ax[2], z = c[2] * ax[0] + c[4] * ax[1] + c[5] * ax[2], l = (std::max)({std::fabs(x), std::fabs(y), std::fabs(z)}); if (l < 1e-6f) break; ax[0] = x / l; ax[1] = y / l; ax[2] = z / l; }
    const float len = ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]; float a = 1e9f, b = -1e9f;
    for (int i = 0; i < 16; ++i) { float d = 0; for (int k = 0; k < 3; ++k) d += (px[4 * i + k] - mean[k]) * ax[k]; a = (std::min)(a, d / len); b = (std::max)(b, d / len); }
    float e0[3], e1[3]; for (int k = 0; k < 3; ++k) { e0[k] = mean[k] + ax[k] * b; e1[k] = mean[k] + ax[k] * a; }
    uint16_t q0 = to565(e0), q1 = to565(e1); if (q0 < q1) std::swap(q0, q1);
    uint32_t bits = 0;
    if (q0 != q1) {
        int p[4][3]; from565(q0, p[0]); from565(q1, p[1]); for (int k = 0; k < 3; ++k) { p[2][k] = (2 * p[0][k] + p[1][k]) / 3; p[3][k] = (p[0][k] + 2 * p[1][k]) / 3; }
        for (int i = 0; i < 16; ++i) { int best = 0, dist = 1 << 30; for (int j = 0; j < 4; ++j) { int d = 0; for (int k = 0; k < 3; ++k) d += (px[4 * i + k] - p[j][k]) * (px[4 * i + k] - p[j][k]); if (d < dist) dist = d, best = j; } bits |= uint32_t(best) << 2 * i; }
    }
    memcpy(out, &q0, 2); memcpy(out + 2, &q1, 2); memcpy(out + 4, &bits, 4);
}
// The largest size of a texture as RGBA bytes, for a renderer without a graphics card.
inline std::vector<uint8_t> rgba(const Model& m, const Texture& t) {
    std::vector<uint8_t> out(size_t(t.w) * t.h * 4); const uint8_t* s = m.pixels + t.offset;
    for (uint32_t y = 0; y < t.h; y += 4) for (uint32_t x = 0; x < t.w; x += 4) {
        int al[8] = {255}; uint64_t ab = 0;
        if (t.format == 77) { al[0] = s[0]; al[1] = s[1]; for (int k = 2; k < 8; ++k) al[k] = s[0] > s[1] ? ((8 - k) * s[0] + (k - 1) * s[1]) / 7 : k < 6 ? ((6 - k) * s[0] + (k - 1) * s[1]) / 5 : k == 6 ? 0 : 255; memcpy(&ab, s + 2, 6); s += 8; }
        uint16_t q[2]; uint32_t b; memcpy(q, s, 4); memcpy(&b, s + 4, 4); s += 8; int p[4][3]; from565(q[0], p[0]); from565(q[1], p[1]);
        for (int k = 0; k < 3; ++k) { p[2][k] = (2 * p[0][k] + p[1][k]) / 3; p[3][k] = (p[0][k] + 2 * p[1][k]) / 3; }
        for (uint32_t i = 0; i < 16; ++i) if (y + i / 4 < t.h && x + i % 4 < t.w) { uint8_t* o = &out[((y + i / 4) * t.w + x + i % 4) * 4]; for (int k = 0; k < 3; ++k) o[k] = uint8_t(p[b >> 2 * i & 3][k]); o[3] = uint8_t(t.format == 77 ? al[ab >> 3 * i & 7] : 255); }
    }
    return out;
}

// Puts a car together and writes its file.
struct Builder {
    std::vector<Part> parts; std::vector<Material> materials; std::vector<Texture> textures; std::vector<Vertex> vertices; std::vector<uint16_t> indices; std::vector<uint8_t> pixels;
    std::vector<std::array<uint16_t, 2>> uv1;  // the second UV set, one a vertex (half floats); a vertex past its end saves its own uv there
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    static Material material(const std::string& name) { Material m{}; strncpy(m.name, name.c_str(), 31); m.color[0] = m.color[1] = m.color[2] = m.color[3] = 1; m.rough = .8f; m.colorTex = m.normalTex = -1; return m; }
    // `pos` and `nor` are 3 floats a vertex, `uv` 2 (nor and uv may be null). More than 65,536 vertices become several parts.
    void add(const float* pos, const float* nor, const float* uv, const uint32_t* idx, size_t n, uint32_t mat, uint32_t tag = 0) {
        for (size_t at = 0; at + 3 <= n;) {
            std::unordered_map<uint32_t, uint16_t> at16; std::vector<uint32_t> used; Part p{}; p.firstVertex = uint32_t(vertices.size()); p.firstIndex = uint32_t(indices.size()); p.material = mat; p.tag = tag;
            for (; at + 3 <= n && used.size() <= 65533; at += 3) {
                const uint32_t a = idx[at], b = idx[at + 1], c = idx[at + 2]; if (a == b || b == c || a == c) continue;
                for (uint32_t v : {a, b, c}) { auto [i, fresh] = at16.try_emplace(v, uint16_t(used.size())); if (fresh) used.push_back(v); indices.push_back(i->second); }
            }
            if (used.empty()) return;
            float l[3], h[3]; for (int k = 0; k < 3; ++k) { l[k] = 1e9f; h[k] = -1e9f; for (uint32_t v : used) { l[k] = (std::min)(l[k], pos[3 * v + k]); h[k] = (std::max)(h[k], pos[3 * v + k]); } p.lo[k] = l[k]; p.size[k] = h[k] - l[k]; lo[k] = (std::min)(lo[k], l[k]); hi[k] = (std::max)(hi[k], h[k]); }
            for (uint32_t v : used) {
                Vertex q{}; for (int k = 0; k < 3; ++k) q.p[k] = p.size[k] > 0 ? uint16_t(std::lround((pos[3 * v + k] - l[k]) / p.size[k] * 65535)) : 0;
                const float up[3] = {0, 1, 0}; oct(nor ? nor + 3 * v : up, q.n); if (uv) { q.uv[0] = half(uv[2 * v]); q.uv[1] = half(uv[2 * v + 1]); }
                vertices.push_back(q);
            }
            p.vertices = uint32_t(used.size()); p.indices = uint32_t(indices.size()) - p.firstIndex; parts.push_back(p);
        }
    }
    // RGBA pixels, made `most` pixels a side or less (a power of two), with every smaller size. The number a material uses.
    int texture(const uint8_t* px, int w, int h, int most = 512) {
        auto two = [&](int v) { int p = 4; while (p * 2 <= v && p * 2 <= most) p *= 2; return p; };
        int W = two(w), H = two(h); std::vector<uint8_t> a(size_t(W) * H * 4); bool alpha = false;
        speed::resample(px, w, h, a.data(), W, H, &alpha);  // the mean of what each new pixel covers
        Texture t{uint32_t(W), uint32_t(H), 0, alpha ? 77u : 71u, uint32_t(pixels.size()), 0};
        for (;; ++t.mips) {
            { const size_t o = pixels.size(); pixels.resize(o + size_t((W + 3) / 4) * ((H + 3) / 4) * (alpha ? 16 : 8)); speed::blocks(a.data(), W, H, alpha, &pixels[o], block); }
            if (W == 1 && H == 1) { ++t.mips; break; }
            const int w2 = (std::max)(W / 2, 1), h2 = (std::max)(H / 2, 1); std::vector<uint8_t> s(size_t(w2) * h2 * 4);
            (void)s; speed::halve(a, W, H, (std::max)(w2, h2));
        }
        t.size = uint32_t(pixels.size()) - t.offset; textures.push_back(t); return int(textures.size()) - 1;
    }
    // Written beside it first and then put in its place: a stopped write never leaves half a file under the name.
    bool save(const std::wstring& path, uint64_t key, bool pack = true) const {
        if (parts.empty()) return false;
        std::vector<uint8_t> b; auto put = [&](const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }; auto pad = [&] { b.resize((b.size() + 15) & ~size_t(15)); };
        put(parts.data(), parts.size() * sizeof(Part)); put(materials.data(), materials.size() * sizeof(Material)); pad(); put(textures.data(), textures.size() * sizeof(Texture)); pad();
        put(vertices.data(), vertices.size() * sizeof(Vertex)); put(indices.data(), indices.size() * 2); pad(); put(pixels.data(), pixels.size()); pad();
        for (size_t v = 0; v < vertices.size(); ++v) put(v < uv1.size() ? uv1[v].data() : vertices[v].uv, 4);
        Head h{kMagic, kVersion, key, uint32_t(parts.size()), uint32_t(materials.size()), uint32_t(textures.size()), uint32_t(vertices.size()), uint32_t(indices.size()), uint32_t(pixels.size()), {lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}, uint32_t(b.size()), 0, 0};
        const Packer& k = Packer::get(); HANDLE c = nullptr; SIZE_T n = 0;
        if (pack && k.makeC && k.pack && k.endC && k.makeC(kPack, nullptr, &c)) { std::vector<uint8_t> z(b.size() + 65536); if (k.pack(c, b.data(), b.size(), z.data(), z.size(), &n) && n < b.size()) { z.resize(n); b.swap(z); } k.endC(c); }
        h.packedSize = uint32_t(b.size()); h.check = hash(b.data(), b.size());
        const std::wstring tmp = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp"; DWORD w1 = 0, w2 = 0;
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
        const bool ok = WriteFile(f, &h, sizeof h, &w1, nullptr) && w1 == sizeof h && WriteFile(f, b.data(), DWORD(b.size()), &w2, nullptr) && w2 == b.size(); CloseHandle(f);
        if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        DeleteFileW(tmp.c_str()); return false;
    }
};
}  // namespace ncar
