// wear.h: rust patches from the car's wear (own file, hooked into carpaint.h with one call; paint/wear.py is the same, see there
// for what is read and what is our choice). Behind the switch kOn until it looks right on the five worn cars of nocat's rare
// shots (slamvan 108, rancher 091, dorado 054/055, montagnexl 081).
// One see-through rust picture (1024 a side) laid over every painted body zone on the paint shader's second UV set (the model's
// vertex stream 29: carbuild's Car::grimeUvs): rust where
//   the grime mask (texture b779c132fe254f7d, green; tiled 4 times) x how much the surface faces up x the car's rust amount
// passes a threshold; the mask's red gives fine speckle and the darker rust. The amount: the "Style N" parts' per-group wear
// (08B2439A: Group, level 5F89E0D0 0..4, byte 47909786) on the paint groups; level / 4 x {7: 1, 4: .6, 2: .6}[byte].
// Python and C++ alike, not bit-equal: the up-facing picture is filled by our own rasteriser (pixel centres) where paint.py
// uses PIL's polygon fill, and blurred by a Gaussian of sigma 3 where PIL's GaussianBlur(3) is close to it.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include "texstore.h"
namespace wear {
#ifndef WEAR_RUST
#define WEAR_RUST 0
#endif
constexpr bool kOn = WEAR_RUST != 0;  // paint.py: PAINT_RUST=1; builds for tests: -DWEAR_RUST=1
constexpr int kSize = 1024, kTile = 4, kTileSize = kSize / kTile;
constexpr uint64_t kMask = 0xB779C132FE254F7Dull;
constexpr uint32_t kPaintShader = 0x4AA38282u;
inline bool paintGroup(uint32_t g) { return g == 0x7ED76B9Fu || g == 0x4C440679u || g == 0xA16130B6u || g == 0x70DECFAEu || g == 0x13C5157Cu; }
inline float byteWeight(int b) { return b == 7 ? 1.f : b == 4 ? .6f : b == 2 ? .6f : 0.f; }

// The rust amount 0..1 of the car's fitted parts. Cat: vehmeta::Catalog.
template <class Cat> float amount(const Cat& cat, const std::vector<uint32_t>& parts) {
    float a = 0;
    for (uint32_t h : parts) {
        const auto r = cat.find(h, 0x0CAEF606u); if (!r) continue;
        for (const auto& q : cat.features(r))
            if (q.kind == 0x08B2439Au && paintGroup(q.u32(0xCA2065A9u)))  // group
                a = (std::max)(a, q.template get<uint8_t>(0x5F89E0D0u) / 4.f * byteWeight(q.template get<uint8_t>(0x47909786u)));
    }
    return a;
}

// Adds the rust picture and its see-through copy of the painted zones to the Builder. Look, Picture: carpaint's; fill(m, look)
// fills a Builder material from a look.
template <class Cat, class Stores, class Look, class Picture, class Fill>
void rust(const Cat& cat, const Stores& stores, const carbuild::Car& car, ncar::Builder* b, std::vector<Look>* looks, std::vector<Picture>* pictures, std::vector<std::string>* notes, Fill&& fill) {
    if (!kOn) return;
    const float a = amount(cat, car.parts); if (a <= 0) return;
    if (car.grimeUvs.empty() || car.grimeUvs.size() > b->vertices.size() || looks->size() < car.surfaces.size()) { notes->push_back("rust: carbuild gave no stream 29"); return; }
    texstore::Image m; std::string why;
    if (!stores.decode(kMask, 0, &m, &why) || m.width < kTileSize || m.height < kTileSize) { notes->push_back("rust: no mask texture " + why); return; }
    // the mask down to one tile (a box mean, as paint.py's resize with BOX): green the patches, red the speckle
    std::vector<float> tg(kTileSize * kTileSize), tr(kTileSize * kTileSize);
    { const int fx = m.width / kTileSize, fy = m.height / kTileSize;
      for (int y = 0; y < kTileSize; ++y) for (int x = 0; x < kTileSize; ++x) { double g = 0, r = 0;
          for (int j = 0; j < fy; ++j) for (int i = 0; i < fx; ++i) { const uint8_t* p = &m.rgba[(size_t(y * fy + j) * m.width + size_t(x * fx + i)) * 4]; g += p[1]; r += p[0]; }
          tg[y * kTileSize + x] = float(g / (fx * fy) / 255); tr[y * kTileSize + x] = float(r / (fx * fy) / 255); } }
    // the painted body zones (paint.py: the paint shader, a paint group or clear coat, not the cabin's)
    std::vector<uint32_t> parts;
    for (uint32_t pi = 0; pi < b->parts.size(); ++pi) {
        const ncar::Part& p = b->parts[pi]; if (p.material >= car.surfaces.size() || size_t(p.firstVertex) + p.vertices > car.grimeUvs.size()) continue;  // carbuild's own vertices (stickers' and trims' come after)
        const Look& o = (*looks)[p.material];
        if (car.surfaces[p.material].shader != kPaintShader || !(o.group || o.clearcoat > 0) || !o.role.compare(0, 3, "int")) continue;
        bool any = false; for (uint32_t v = 0; v < p.vertices && !any; ++v) any = car.grimeUvs[p.firstVertex + v][0] || car.grimeUvs[p.firstVertex + v][1];
        if (any) parts.push_back(pi);  // no stream 29: none
    }
    if (parts.empty()) { notes->push_back("rust: no painted zone with stream 29"); return; }
    auto pos = [&](const ncar::Part& p, uint32_t v, float* o) { const ncar::Vertex& q = b->vertices[p.firstVertex + v]; for (int k = 0; k < 3; ++k) o[k] = p.lo[k] + p.size[k] * q.p[k] / 65535.f; };
    auto uv = [&](const ncar::Part& p, uint32_t v, float* o) { for (int k = 0; k < 2; ++k) { const float x = ncar::unhalf(car.grimeUvs[p.firstVertex + v][k]); o[k] = x - std::floor(x); } };
    // how much each texel's surface faces up (or down: the winding isn't always outward): flat tops 1, sides 0
    std::vector<float> up(size_t(kSize) * kSize, 0.f);
    for (uint32_t pi : parts) {
        const ncar::Part& p = b->parts[pi];
        for (uint32_t t = 0; t + 2 < p.indices; t += 3) {
            float P[3][3], Q[3][2];
            for (int k = 0; k < 3; ++k) { const uint32_t v = b->indices[p.firstIndex + t + k]; pos(p, v, P[k]); uv(p, v, Q[k]); Q[k][0] *= kSize; Q[k][1] *= kSize; }
            const float e1[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, e2[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            const float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            const float l = (std::max)(std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), 1e-9f);
            const float f = (std::min)(1.f, (std::max)(0.f, (std::fabs(n[1] / l) - .35f) / .5f));
            const float x0 = (std::min)({Q[0][0], Q[1][0], Q[2][0]}), x1 = (std::max)({Q[0][0], Q[1][0], Q[2][0]}), y0 = (std::min)({Q[0][1], Q[1][1], Q[2][1]}), y1 = (std::max)({Q[0][1], Q[1][1], Q[2][1]});
            if (x1 - x0 > kSize / 2 || y1 - y0 > kSize / 2) continue;  // across the unwrap's seam
            const float d = (Q[1][0] - Q[0][0]) * (Q[2][1] - Q[0][1]) - (Q[2][0] - Q[0][0]) * (Q[1][1] - Q[0][1]);
            for (int y = (std::max)(0, int(std::floor(y0))); y <= (std::min)(kSize - 1, int(std::ceil(y1))); ++y)
                for (int x = (std::max)(0, int(std::floor(x0))); x <= (std::min)(kSize - 1, int(std::ceil(x1))); ++x) {
                    const float px = x + .5f, py = y + .5f;
                    if (std::fabs(d) < 1e-9f) { if (x == int(Q[0][0]) && y == int(Q[0][1])) up[size_t(y) * kSize + x] = f; continue; }
                    const float w1 = ((px - Q[0][0]) * (Q[2][1] - Q[0][1]) - (Q[2][0] - Q[0][0]) * (py - Q[0][1])) / d, w2 = ((Q[1][0] - Q[0][0]) * (py - Q[0][1]) - (px - Q[0][0]) * (Q[1][1] - Q[0][1])) / d;
                    if (w1 >= -1e-4f && w2 >= -1e-4f && w1 + w2 <= 1 + 1e-4f) up[size_t(y) * kSize + x] = f;
                }
        }
    }
    for (float& v : up) v = std::floor(v * 255) / 255;  // paint.py keeps it as bytes (np.uint8: cut) before the blur
    { // Gaussian, sigma 3 (paint.py: PIL GaussianBlur(3)), edges held
        float w[19]; float s = 0; for (int i = -9; i <= 9; ++i) s += w[i + 9] = std::exp(-i * i / 18.f); for (float& x : w) x /= s;
        std::vector<float> t(up.size());
        for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x) { float a2 = 0; for (int i = -9; i <= 9; ++i) a2 += w[i + 9] * up[size_t(y) * kSize + (std::min)(kSize - 1, (std::max)(0, x + i))]; t[size_t(y) * kSize + x] = a2; }
        for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x) { float a2 = 0; for (int i = -9; i <= 9; ++i) a2 += w[i + 9] * t[size_t((std::min)(kSize - 1, (std::max)(0, y + i))) * kSize + x]; up[size_t(y) * kSize + x] = std::round(a2 * 255) / 255; }
    }
    // the picture: rust colour, and its alpha where it shows (paint.py's formula)
    Picture pic; pic.what = "rust"; pic.most = kSize; pic.image.width = kSize; pic.image.height = kSize; pic.image.rgba.resize(size_t(kSize) * kSize * 4);
    static const float rust[3] = {118, 78, 52}, dark[3] = {70, 45, 32};
    for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x) {
        const size_t i = size_t(y) * kSize + x, ti = size_t(y % kTileSize) * kTileSize + x % kTileSize;
        const float g = tg[ti], r = tr[ti], u = up[i];
        float k = .85f * (std::min)(1.f, (std::max)(0.f, ((1 - g) * (.15f + .85f * u) - (1 - .8f * a)) / .25f)) + .4f * a * (std::min)(1.f, (std::max)(0.f, (.45f - r) / .2f)) * (.4f + .6f * u);
        k = (std::min)(.9f, (std::max)(0.f, k));
        const float dk = (std::min)(1.f, (std::max)(0.f, 1 - r * 1.6f));
        for (int c = 0; c < 3; ++c) pic.image.rgba[i * 4 + c] = uint8_t((std::min)(255.f, (std::max)(0.f, rust[c] + (dark[c] - rust[c]) * dk)));
        pic.image.rgba[i * 4 + 3] = uint8_t((std::min)(255.f, (std::max)(0.f, k * 255)));
    }
    pictures->push_back(std::move(pic)); const int pidx = int(pictures->size()) - 1;
    Look o; o.role = "rust"; o.from = "rust/wear"; o.metallic = 0; o.roughness = .95f; o.blend = true; o.baseTexture = pidx;
    ncar::Material mat = ncar::Builder::material("rust/wear"); fill(&mat, o); mat.flags = 1 | 4;
    { auto& im = (*pictures)[size_t(pidx)].image; im.rgba.clear(); im.rgba.shrink_to_fit(); }  // in the Builder now
    const uint32_t mi = uint32_t(b->materials.size()); b->materials.push_back(mat); looks->push_back(o);
    // the zones' own triangles again, with the stream-29 UVs (each corner wrapped into 0..1, as paint.py)
    std::vector<float> P, N, UV; std::vector<uint32_t> I;
    for (uint32_t pi : parts) {
        const ncar::Part& p = b->parts[pi];
        for (uint32_t t = 0; t + 2 < p.indices; t += 3) for (int k = 0; k < 3; ++k) {
            const uint32_t v = b->indices[p.firstIndex + t + k]; float x[3], n[3], q[2]; pos(p, v, x); ncar::unoct(b->vertices[p.firstVertex + v].n, n); uv(p, v, q);
            for (int c = 0; c < 3; ++c) P.push_back(x[c]), N.push_back(n[c]);
            UV.push_back(q[0]); UV.push_back(q[1]); I.push_back(uint32_t(I.size()));
        }
    }
    b->add(P.data(), N.data(), UV.data(), I.data(), I.size(), mi);
    notes->push_back("rust: " + std::to_string(parts.size()) + " zones, amount " + std::to_string(a));
}
}  // namespace wear
