// daylook.h: the car as the game shows it parked by day (own file, hooked into carpaint.h; paint/daylook.py is the same).
// Light bars and roof lamps: the game's pictures of parked cars (nocat rare shots: dominatorbuggy 007, caracara 032,
// crawler 047, sandkingxt 103, impaler5 071) show every bar off by day, its lenses in their own plastic's colour.
// Dirt and wear: a part in the dirt slot 18824E6B has a 52CB3C20 record, 5D003E62 = the dirt level 0..1; a part in the wear
// slot 5F826643 has a 9B5344D6 record, CFE0EC27 = the wear 0..255. The game draws them with its grime masks and wear
// palettes (not read yet); here, as paint/daylook.py, an even film: dirt a dusty colour over the outside, no gloss or coat;
// wear fades and dulls the paint.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <cstdint>
#include <cstddef>
#include <vector>
namespace daylook {
inline bool barsLit() { return false; }  // a light bar's lenses glow (red left, blue right): not by day

struct Weather { float dirt = 0, wear = 0; };
// The car's dirt and wear from its fitted parts. Cat: vehmeta::Catalog (find, features).
template <class Cat> Weather levels(const Cat& cat, const std::vector<uint32_t>& parts) {
    Weather w;
    for (uint32_t h : parts) {
        const auto r = cat.find(h, 0x0CAEF606u); if (!r) continue;
        const uint32_t slot = r.u32(0x37A6F9EFu);  // slot
        for (const auto& q : cat.features(r)) {
            if (slot == 0x18824E6Bu && q.kind == 0x52CB3C20u) w.dirt = (std::max)(w.dirt, (std::min)(1.f, (std::max)(0.f, q.f32(0x5D003E62u))));
            if (slot == 0x5F826643u && q.kind == 0x9B5344D6u) {  // a 32-bit field, 0..255 in all 200 of _common's records; the deviant's
                const uint32_t v = q.u32(0xCFE0EC27u);           // (0x0353F7CE) and patriot3's (0x10A3D709) own records hold numbers that
                if (v <= 255) w.wear = (std::max)(w.wear, v / 255.f);  // are no amount (their photos, rare 049 / 085, are clean): no wear
            }
        }
    }
    return w;
}
// A wrap's picture (RGBA bytes) faded by the car's wear, as weather() fades a painted zone (paint/daylook.py fade_print).
inline void fadePrint(uint8_t* rgba, size_t pixels, const Weather& w) {
    if (!w.wear) return; const float k = .75f * w.wear, d = 1 - .45f * w.wear;
    for (size_t i = 0; i < pixels; ++i) { uint8_t* p = rgba + 4 * i; const float g = .3f * p[0] + .59f * p[1] + .11f * p[2];
        for (int c = 0; c < 3; ++c) p[c] = uint8_t((std::min)(255.f, (std::max)(0.f, std::round((1 - k) * p[c] + k * g * d)))); }
}
inline float srgbToLinear(float c) { const float x = c / 255.f; return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }
// A look (carpaint::Look) with the car's dirt and wear: outside surfaces only (not glass, lamps, the interior or stickers).
template <class Look> void weather(Look* o, const Weather& w) {
    if (!w.dirt && !w.wear) return;
    static const char* const inside[] = {"glass", "lamp", "reflector", "hide", "gauges", "animlight", "sticker"};
    for (const char* r : inside) if (o->role == r) return;
    if (o->glass || !o->from.compare(0, 4, "int_")) return;
    if (o->wrapUvs) return;  // a wrap's print: base white times the picture, factors 1 times its metal-rough picture; changing them darkens or glosses all of it (fadePrint is for the picture)
    float b[3] = {float(o->srgb[0]), float(o->srgb[1]), float(o->srgb[2])};
    if (w.wear && (o->group || o->clearcoat > 0)) {  // faded paint: towards its own grey and a little lighter, duller
        const float g = .3f * b[0] + .59f * b[1] + .11f * b[2], k = .75f * w.wear;  // fitted by eye to the game's slamvan 108 (paint/daylook.py)
        for (float& x : b) x = (1 - k) * x + k * g * (1 - .45f * w.wear);
        o->roughness = (std::min)(1.f, o->roughness + .35f * w.wear); o->clearcoat *= 1 - w.wear; o->flake *= 1 - w.wear;
    }
    if (w.dirt) {
        static const float dust[3] = {150, 132, 108};  // dry dust (our choice, as paint/daylook.py)
        const float k = (o->role == "rubber" ? .5f : .35f) * w.dirt;
        for (int i = 0; i < 3; ++i) b[i] = (1 - k) * b[i] + k * dust[i];
        o->roughness = (std::min)(1.f, o->roughness * (1 - w.dirt) + .9f * w.dirt); o->metallic *= 1 - .6f * w.dirt; o->clearcoat *= 1 - w.dirt; o->flake *= 1 - w.dirt;
    }
    for (int i = 0; i < 3; ++i) { const float x = (std::min)(255.f, (std::max)(0.f, b[i])); o->srgb[i] = uint8_t(std::lround(x)); o->base[i] = srgbToLinear(x); }
}
}  // namespace daylook
