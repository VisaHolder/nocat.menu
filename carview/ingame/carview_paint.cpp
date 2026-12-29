// carview_paint.cpp: see carview_paint.h. Our own code (nocat.menu).
// -DCARVIEW_WITH_PAINT (and -I render\paint\cpp, carview_texstore.cpp in the build): render\paint\cpp's carpaint.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "carview_paint.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <vector>
#include "carbuild.h"
#ifdef CARVIEW_WITH_PAINT
#include "carpaint.h"
#endif

namespace carview {
namespace paint {
namespace {
using carbuild::Hash;
// Shaders of the game's vehicles (carpaint.h names them the same; joaat of standard_vehicle_*)
constexpr Hash kTyre = 0x99AD6FC9, kGlass = 0xFA9CC069, kLamp = 0x389206D1, kGauges = 0x5A693BBE, kAnimated = 0x29648098;
// The neon slot and its four parts, as seen in the game (nocat\neon-notes.md); the colours are ours, by eye from their names
constexpr Hash kNeonSlot = 0xE709E2D2, kRimLightSlot = 0x439FDDAC, kTyreLightSlot = 0x2BA6699F;
struct Neon { Hash part; float rgb[3]; };
constexpr Neon kNeons[] = {{0x9A2FFC41, {1.f, 1.f, 1.f}}, {0xCCB1EBDE, {1.f, .25f, .69f}}, {0x6B5C3311, {.16f, .36f, 1.f}}, {0xDF912DC6, {.17f, 1.f, .35f}}};

float linear(float c) { return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f); }
std::string num(double v) { char s[32]; snprintf(s, sizeof s, "%.4g", std::isfinite(v) ? v : 0.0); return s; }
std::string colour(const float* rgb) { char s[16]; snprintf(s, sizeof s, "#%02x%02x%02x", int(std::lround(std::clamp(rgb[0], 0.f, 1.f) * 255)), int(std::lround(std::clamp(rgb[1], 0.f, 1.f) * 255)), int(std::lround(std::clamp(rgb[2], 0.f, 1.f) * 255))); return s; }
std::string place(const carmodel::Placement& p, double down = 0) { return "[" + num(p.t[0]) + ", " + num(p.t[1] - down) + ", " + num(p.t[2]) + "]"; }

// The car's own lights: the underglow at the body's neon bones when a neon part is in the neon slot, and a light at each
// wheel's rim light (a model carbuild placed, so only when one is fitted). Their glowing strips are lit too.
std::string lights(const std::string& line, const carbuild::Car& car, ncar::Builder& b) {
    carbuild::Saved s; std::string why; const float* neon = nullptr; bool rimLights = false;
    if (carbuild::parse(line, &s, &why))
        for (const auto& [slot, part] : s.slots) {
            if (slot == kNeonSlot && part) { static const float kWhite[3] = {1, 1, 1}; neon = kWhite; for (const Neon& n : kNeons) if (n.part == part) neon = n.rgb; }
            if ((slot == kRimLightSlot || slot == kTyreLightSlot) && part) rimLights = true;
        }
    std::vector<std::string> out;
    for (const carbuild::Car::Light& l : car.lights) {
        if (out.size() >= 8) break;
        if (l.kind == carbuild::Kind::Body && neon) out.push_back("{\"position\": " + place(l.place) + ", \"radius\": 2.2, \"colour\": \"" + colour(neon) + "\", \"intensity\": 6, \"kind\": \"underglow\"}");
        if (l.kind == carbuild::Kind::RimLight && rimLights) out.push_back("{\"position\": " + place(l.place) + ", \"radius\": 0.9, \"colour\": \"#ffffff\", \"intensity\": 2.5, \"kind\": \"rim\"}");
    }
    // the rim lights' own strips glow: their lamp-like materials, or the whole model when it has none
    if (rimLights) {
        std::vector<int> lit(b.materials.size(), 0);  // 1: of a rim light, 2: and lamp-like
        for (const ncar::Part& p : b.parts) if (p.tag < car.placed.size() && car.placed[p.tag].kind == carbuild::Kind::RimLight && p.material < lit.size()) {
            const Hash sh = p.material < car.surfaces.size() ? car.surfaces[p.material].shader : 0;
            lit[p.material] = sh == kLamp || sh == kGauges || sh == kAnimated ? 2 : 1;
        }
        const bool anyLamp = std::find(lit.begin(), lit.end(), 2) != lit.end();
        for (size_t i = 0; i < lit.size(); ++i) if (lit[i] == 2 || (lit[i] == 1 && !anyLamp)) for (float& g : b.materials[i].glow) g = 2.f;
    }
    std::string j = "\"lights\": [";
    for (size_t i = 0; i < out.size(); ++i) j += (i ? ", " : "") + out[i];
    return j + "]";
}

#ifdef CARVIEW_WITH_PAINT
std::unique_ptr<carpaint::Painter> g_painter;  // the worker's only; open while it builds
#endif
}  // namespace

std::wstring g_dataFolder;  // carview::Setup::dataFolder (setDataFolder)
void setDataFolder(const std::wstring& folder) { g_dataFolder = folder; while (!g_dataFolder.empty() && (g_dataFolder.back() == L'\\' || g_dataFolder.back() == L'/')) g_dataFolder.pop_back(); }
uint32_t version() {
#ifdef CARVIEW_WITH_PAINT
    return 0x50310016;  // 'P1' with the paint port; bump when the paint changes
#else
    return 0x50300002;  // no paint port: carbuild's materials and the few rules below
#endif
}
bool painted() {
#ifdef CARVIEW_WITH_PAINT
    return true;
#else
    return false;
#endif
}

bool apply(carbuild::Source& game, const std::wstring& gameFolder, const std::string& line, const carbuild::Car& car, ncar::Builder& b, std::string* sidecar, std::string* why) {
    std::vector<std::string> looks(b.materials.size());
    bool ok = true; std::string paintLights;  // with the paint port: its lights (the game's light parts, colours as paint.py)
#ifdef CARVIEW_WITH_PAINT
    try {
        if (!g_painter) { auto p = std::make_unique<carpaint::Painter>(); if (p->open(gameFolder, why)) { if (g_dataFolder.empty()) if (const wchar_t* e = _wgetenv(L"CARVIEW_DATA")) setDataFolder(e);  /* tests (rareshot, viewtest): the data folder from the environment */
                if (!g_dataFolder.empty()) p->stickerLayouts(g_dataFolder + L"\\sticker_layouts.bin"); g_painter = std::move(p); } else ok = false; }  // no layouts file: no stickers
        std::vector<carpaint::Look> got;
        if (ok && !g_painter->paint(game, car, &b, &got, why)) ok = false;
        if (ok) looks.resize(b.materials.size());  // paint adds materials (a tyre's tread): one look each
        std::map<int, int> made;  // a picture of the painter -> its texture in B, made once (a wrap's metal-rough tile serves every wrapped material)
        auto texOf = [&](int pic) { auto f = made.find(pic); if (f != made.end()) return f->second; const auto& q = g_painter->pictures[size_t(pic)]; const int t = q.image.rgba.empty() ? -1 : b.texture(q.image.rgba.data(), q.image.width, q.image.height, q.most); made[pic] = t; return t; };
        for (size_t i = 0; ok && i < got.size() && i < looks.size(); ++i) {
            const carpaint::Look& o = got[i]; std::string r;
            auto add = [&](const std::string& kv) { r += (r.empty() ? "" : ", ") + kv; };
            if (o.clearcoat > 0) add("\"clearcoat\": " + num(o.clearcoat)), add("\"clearcoatRoughness\": " + num(o.clearcoatRoughness));
            if (o.flake > 0) add("\"flake\": " + num(o.flake));
            if (o.glass) add("\"glass\": true");
            if (o.blend) add("\"blend\": true");
            if (o.alphaCut > 0) add("\"alphaCut\": " + num(o.alphaCut));
            if (o.hide) add("\"hide\": true");
            if (o.flip[0] >= 0) {  // a colour-shift paint (renderer MATERIALS.md): the ramp below; flipTint only from an older paint
                if (o.flipPower > 0) add("\"flipTint\": [" + num(o.flipTint[0]) + ", " + num(o.flipTint[1]) + ", " + num(o.flipTint[2]) + "]"), add("\"flipPower\": " + num(o.flipPower));
                char c[16]; snprintf(c, sizeof c, "\"#%02x%02x%02x\"", o.flip[0] & 255, o.flip[1] & 255, o.flip[2] & 255); add(std::string("\"flipColor\": ") + c);
            }
            if (!o.keepTexture && o.baseTexture < 0) add("\"ignoreBaseTexture\": true");
            if (o.wrapUvs && o.baseTexture >= 0) add("\"uvSets\": 5");  // the wrap's base and metal-rough pictures on the second UV set (paint items 62-63); the normal map on the first
            if (o.uvTransform[0] != 1 || o.uvTransform[1] != 1 || o.uvTransform[2] != 0 || o.uvTransform[3] != 0) {  // a pattern livery's one tile, repeated: on the wrap's two pictures only
                const std::string t = "[" + num(o.uvTransform[0]) + ", " + num(o.uvTransform[1]) + ", " + num(o.uvTransform[2]) + ", " + num(o.uvTransform[3]) + "]";
                add("\"baseUvTransform\": " + t), add("\"metalRoughUvTransform\": " + t);
            }
            if (o.print)  // a print's own finish where the metal-rough picture's red is (renderer MATERIALS.md)
                add("\"printColor\": [" + num(o.printColour[0]) + ", " + num(o.printColour[1]) + ", " + num(o.printColour[2]) + "]"), add("\"printMetallic\": " + num(o.printMetallic)), add("\"printRoughness\": " + num(o.printRoughness)), add("\"printClearcoat\": " + num(o.printClearcoat));
            if (!o.flipRamp.empty()) {  // the game's colour-shift ramp (renderer MATERIALS.md)
                std::string r2 = "\"flipRamp\": ["; char c[16]; const bool table = !o.flipRampPhase.empty();  // a table: rows of 8 with their V.H phases
                for (size_t k = 0; k < o.flipRamp.size(); ++k) {
                    if (table && k % 8 == 0) r2 += (k ? "], [" : "[");
                    else if (k) r2 += ", ";
                    snprintf(c, sizeof c, "\"#%02x%02x%02x\"", o.flipRamp[k][0], o.flipRamp[k][1], o.flipRamp[k][2]); r2 += c;
                }
                add(r2 + (table ? "]]" : "]")), add("\"flipStrength\": " + num(o.flipStrength));
                if (table) { std::string ph = "\"flipRampPhase\": ["; for (size_t k = 0; k < o.flipRampPhase.size(); ++k) ph += (k ? ", " : "") + num(o.flipRampPhase[k]); add(ph + "]"); }
                if (o.flipMaskMetalRough) add("\"flipMask\": \"metalRoughR\"");
            }
            if (o.emissiveTexture >= 0 && size_t(o.emissiveTexture) < g_painter->pictures.size()) {  // where a lamp glows: a texture of B, named by number
                if (const int t = texOf(o.emissiveTexture); t >= 0) add("\"emissiveTexture\": " + std::to_string(t));
            }
            // the wrap's printed layer as its own metal-rough map (G rough, B metal; factors 1). The ncar has no slot for it: the
            // texture goes in B and the look names it ("metalRoughTexture", B's texture number); carview_model sets metalRoughMap and
            // the factors 1. The wrap itself is the material's own texture, on carbuild's wrap UVs (carpaint's paint() puts them in).
            if (o.metalRoughTexture >= 0 && size_t(o.metalRoughTexture) < g_painter->pictures.size()) {
                if (const int t = texOf(o.metalRoughTexture); t >= 0) add("\"metalRoughTexture\": " + std::to_string(t)), add("\"metalRoughFactors\": [" + num(o.metallic) + ", " + num(o.roughness) + "]");  // 1, 1 but where a later rule (black trim) set the factor, as paint.py's metallicFactor
            }
            if (!r.empty()) looks[i] = "{" + r + "}";
        }
        std::vector<carpaint::Light> ls; std::string w;
        if (ok && g_painter->lights(car, &ls, &w)) {
            paintLights = "\"lights\": [";
            for (size_t i = 0; i < ls.size(); ++i) {
                const carpaint::Light& l = ls[i]; char c[16]; snprintf(c, sizeof c, "#%02x%02x%02x", l.rgb[0], l.rgb[1], l.rgb[2]);
                paintLights += (i ? ", " : "") + std::string("{\"position\": [") + num(l.position[0]) + ", " + num(l.position[1]) + ", " + num(l.position[2]) + "], \"radius\": " + num(l.radius) + ", \"colour\": \"" + c + "\", \"intensity\": " + num(l.intensity) + (l.kind.empty() ? std::string() : ", \"kind\": \"" + l.kind + "\"") + "}";  // kind: a tube (underglow) or a ring (rim), not a point light's pool
            }
            paintLights += "]";
        }
    } catch (const std::exception&) { *why = "paint: out of memory"; ok = false; }
#else
    (void)game; (void)gameFolder; *why = "no paint port in this build";
    ok = false;
#endif
    if (!ok)  // without paint, carbuild's white tyres and glass: rubber and dark glass, as carpaint's "rubber" and "glass" have them
        for (size_t i = 0; i < looks.size() && i < car.surfaces.size(); ++i) {
            const Hash sh = car.surfaces[i].shader;
            if (sh == kTyre) looks[i] = "{\"baseColor\": \"#17171a\", \"ignoreBaseTexture\": true, \"metallic\": 0, \"roughness\": 0.82}";
            else if (sh == kGlass) looks[i] = "{\"baseColor\": \"#07080a\", \"opacity\": 0.45, \"metallic\": 0, \"roughness\": 0.03, \"glass\": true, \"ignoreBaseTexture\": true}";
        }
    std::string j = "{\n\"looks\": [";
    for (size_t i = 0; i < looks.size(); ++i) j += (i ? ",\n" : "\n") + (looks[i].empty() ? std::string("{}") : looks[i]);
    j += "],\n" + (paintLights.empty() ? lights(line, car, b) : paintLights) + "\n}\n";
    *sidecar = std::move(j);
    return ok;
}

void close() {
#ifdef CARVIEW_WITH_PAINT
    g_painter.reset();
#endif
}
}  // namespace paint
}  // namespace carview
