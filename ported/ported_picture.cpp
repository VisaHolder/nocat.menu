// Picture (Visuals > Picture, also on Settings): glow, lens flare, motion blur, background blur and the flash on a kill off, on the page that has No Dark
// Edges, No Color Tint, No Film Grain, No Lens Distortion and No Heat Haze (ported_power.cpp). Our own work; what the others' notes told us is in licenses/ported/picture.txt.
//
// Lasting, not once per script tick: each frame the game works out its picture values anew (52A9590) and lays the modifiers over them, with 494CA0 as the
// last step. Right after that step ours go in, on the game's own thread, in every frame there is. So nothing flickers when a script tick is missing, whoever
// else holds a value (Night Vision, City Look, Photo Look) keeps it, and a switch that goes off shows the game's own value in the next frame.
// Nothing is written to the game's settings or its save. The kill flash never starts: the game's own function that starts a screen effect (B2CB00)
// is told "none" for that one effect and leaves by its own way out.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

extern HMODULE g_module;
namespace nocat::ported_power { bool nightPicture(); }
namespace nocat::modes { const char* blocked(); }

namespace nocat::ported_picture {
namespace {
enum Switch { kBloom, kFlare, kMotion, kDepth, kKill, kEdges, kTint, kGrain, kLens, kHaze, kSwitches };
bool g_on[5] = {};                       // our rows. The other five are on the same page and belong to ported_power.cpp
const bool* g_row[kSwitches] = {&g_on[kBloom], &g_on[kFlare], &g_on[kMotion], &g_on[kDepth], &g_on[kKill]};
const char* const kOthers[] = {"No Dark Edges", "No Color Tint", "No Film Grain", "No Lens Distortion", "No Heat Haze"};

// What the picture is made with and the value that does nothing. 1.0.2.1 reads each in one place only (162DDB0, motion blur CA45A0).
struct Value {
    const char* name;
    int of;
    float to;
    std::atomic<int> place{-1};          // in the frame's array
    std::atomic<bool> hold{false};
    std::atomic<bool> wrote{false};      // the array has ours
    std::atomic<uint32_t> own{0};        // what the game had there
    Value(const char* n, int s, float t) : name(n), of(s), to(t) {}
};
Value g_values[] = {
    {"postfx_intensity_bloom", kBloom, 0}, {"postfx_vignette_bloom_intensity", kBloom, 0},
    {"postfx_lens_flares_intensity", kFlare, 0},
    {"postfx_motionblur_strength_scale", kMotion, 0}, {"postfx_motionblurlength", kMotion, 0},     // the most and the least of it
    {"postfx_dof_override_fnumber_blend", kDepth, 1}, {"postfx_dof_fnumber", kDepth, 256},         // a lens this narrow has everything sharp; 256 is the end of the game's own scale
    {"postfx_dof_max_plane_coc", kDepth, 0},
    // the other five: ported_power_look.inl's values
    {"postfx_vignette_intensity", kEdges, 0},
    {"postfx_grad_top_col_mult", kEdges, 1}, {"postfx_grad_middle_col_mult", kEdges, 1}, {"postfx_grad_bottom_col_mult", kEdges, 1},
    {"postfx_grad_top_dynamic_mult", kEdges, 0}, {"postfx_grad_middle_dynamic_mult", kEdges, 0}, {"postfx_grad_bot_dynamic_mult", kEdges, 0},
    {"postfx_grad_left_dynamic_mult", kEdges, 0}, {"postfx_grad_center_dynamic_mult", kEdges, 0}, {"postfx_grad_right_dynamic_mult", kEdges, 0},
    {"postfx_grad_dynamic_contrast_heuristic_enable", kEdges, 0},
    {"color_temperature_target", kTint, 0}, {"color_temperature_tint", kTint, 0},
    {"postfx_noise", kGrain, 0},
    {"chrom_aberration_coeff", kLens, 0}, {"chrom_aberration_coeff2", kLens, 0}, {"lens_dist_coeff", kLens, 0}, {"lens_dist_cube_coeff", kLens, 0},
    {"hh_ly1_minIntensity", kHaze, 0}, {"hh_ly1_maxIntensity", kHaze, 0}, {"hh_ly2_minIntensity", kHaze, 0}, {"hh_ly2_maxIntensity", kHaze, 0},
    {"hh_ly3_minIntensity", kHaze, 0}, {"hh_ly3_maxIntensity", kHaze, 0}, {"hh_ly4_minIntensity", kHaze, 0}, {"hh_ly4_maxIntensity", kHaze, 0},
};
constexpr uint32_t kFrame = 0xAB468C0 + 0x2480, kNames = 0x65D9A20;  // the frame's array; the names: {place, hash, first value, ...}, 24 bytes each
constexpr int kNameCount = 1407;
constexpr uint32_t kLastStep = 0x494CA0, kStart = 0xB2CB00;
constexpr uint8_t kLastStepIs[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x31, 0xC9, 0x31, 0xF6, 0xE8, 0x12, 0x4D, 0xE1, 0x04};
constexpr uint8_t kStartIs[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78};
constexpr uint32_t kKillFlash = 0x09350507;  // joaat("Player_PedKill")

bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}
volatile uint32_t* frame() { return reinterpret_cast<volatile uint32_t*>(base() + kFrame); }
uint32_t bits(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
float number(uint32_t b) { float v; memcpy(&v, &b, 4); return v; }

// ---- in the game's own frame ----
using LastStep = uint64_t (*)();
using Start = uint64_t (*)(uint32_t effect, uint32_t, uint32_t, float strength, uint8_t);
LastStep g_lastStep = nullptr;
Start g_start = nullptr;
int g_hookStep = 0, g_hookStart = 0;
std::atomic<int> g_inside{0};
std::atomic<bool> g_noFlash{false};
struct Inside { Inside() { ++g_inside; } ~Inside() { --g_inside; } };

void put() {
    for (Value& v : g_values) {
        const int place = v.place.load(std::memory_order_relaxed);
        if (place < 0) continue;
        volatile uint32_t& at = frame()[place];
        const uint32_t ours = bits(v.to);
        if (v.hold.load(std::memory_order_acquire)) {
            const uint32_t is = at;
            if (!v.wrote.load(std::memory_order_relaxed) || is != ours) v.own.store(is, std::memory_order_relaxed);
            at = ours;
            v.wrote.store(true, std::memory_order_relaxed);
        } else if (v.wrote.exchange(false, std::memory_order_relaxed) && at == ours) at = v.own.load(std::memory_order_relaxed);  // the game sets it anew anyway
    }
}
uint64_t lastStep() {
    const Inside in;
    const uint64_t r = g_lastStep();
    put();
    return r;
}
uint64_t start(uint32_t effect, uint32_t a, uint32_t b, float strength, uint8_t c) {
    const Inside in;
    const bool stop = effect == kKillFlash && g_noFlash.load(std::memory_order_relaxed);
    return g_start(stop ? 0 : effect, a, b, strength, c);  // 0 is no effect: it returns without doing anything
}

// ---- in and out ----
template <class T> T hookFn(const char* name) {
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    return m ? reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}
void findPlaces() {
    for (Value& v : g_values) {
        const uint32_t h = util::joaat(v.name);
        for (int i = 0; i < kNameCount; ++i) {
            uint32_t row[2] = {};
            if (!peek(base() + kNames + uintptr_t(i) * 24, row, sizeof row) || row[0] != uint32_t(i)) return;  // not the table we know
            if (row[1] == h) { v.place = i; break; }
        }
        if (v.place < 0) util::log("picture: this game has no %s", v.name);
    }
}
bool ready() {  // the hooks go in when a switch is first on
    static bool s_asked = false;
    if (s_asked) return g_hookStep > 0;
    s_asked = true;
    const auto hook = hookFn<int (*)(HMODULE, void*, void*, void**, const void*, int)>("hookInstall");
    if (!base() || !hook) return util::log("picture: off, another version of the game or an old ViceHook"), false;
    findPlaces();
    g_hookStep = hook(g_module, reinterpret_cast<void*>(base() + kLastStep), reinterpret_cast<void*>(&lastStep), reinterpret_cast<void**>(&g_lastStep), kLastStepIs, int(sizeof kLastStepIs));
    g_hookStart = hook(g_module, reinterpret_cast<void*>(base() + kStart), reinterpret_cast<void*>(&start), reinterpret_cast<void**>(&g_start), kStartIs, int(sizeof kStartIs));
    if (g_hookStep <= 0) util::log("picture: the picture's values can't be held (%d)", g_hookStep);
    if (g_hookStart <= 0) util::log("picture: the kill flash can't be stopped (%d)", g_hookStart);
    return g_hookStep > 0;
}
void letGo() {  // unload: the game's own values and code again
    g_noFlash = false;
    for (Value& v : g_values) v.hold = false;
    const auto unhook = hookFn<BOOL (*)(int)>("hookRemove");
    for (int* h : {&g_hookStep, &g_hookStart}) { if (*h > 0 && unhook) unhook(*h); *h = 0; }
    for (int i = 0; g_inside.load() && i < 200; ++i) Sleep(1);
    if (base()) for (Value& v : g_values) if (v.wrote.exchange(false) && v.place >= 0 && frame()[v.place] == bits(v.to)) frame()[v.place] = v.own;
}

// ---- what you ask for on another page goes first: Photo Look's sliders while its camera flies, and the goggles' glow and noise ----
struct Photo { int of; const char* key; const bool* b = nullptr; const int* i = nullptr; };
Photo g_photo[] = {{kBloom, "Glow"}, {kFlare, "Lens Flare"}, {kMotion, "Motion Blur"}, {kDepth, "Blurred Background"}, {kEdges, "Dark Corners"}, {kGrain, "Film Grain"}, {kLens, "Color Fringes"}};
const bool* g_photoOn = nullptr;
bool wanted(int s) {
    if (!g_row[s] || !*g_row[s]) return false;
    if ((s == kBloom || s == kGrain) && ported_power::nightPicture()) return false;
    if (g_photoOn && *g_photoOn && freecam::active())
        for (const Photo& p : g_photo) if (p.of == s && ((p.b && *p.b) || (p.i && *p.i))) return false;
    return true;
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (!ui::get(m).copies && ui::get(m).title == title) return m; return -1; }
const ui::Item* rowOf(int page, const char* key) {
    if (page >= 0) for (const ui::Item& it : ui::get(page).items) if (it.label == key || it.key == key) return &it;
    return nullptr;
}
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    const int page = pageOf("Screen Filters");  // "Picture" in the menu (ported_tidy_tables.inl)
    if (page < 0) return util::log("picture: no page Screen Filters");
    for (int i = 0; i < int(std::size(kOthers)); ++i) if (const ui::Item* it = rowOf(page, kOthers[i])) g_row[kEdges + i] = it->b;
    const int photo = pageOf("Photo Look");
    if (const ui::Item* it = rowOf(photo, "Photo Look")) g_photoOn = it->b;
    for (Photo& p : g_photo) if (const ui::Item* it = rowOf(photo, p.key)) p.b = it->b, p.i = it->i;
    ui::get(page).toggle("No Bloom", &g_on[kBloom], "Bright lights no longer glow.")
        .toggle("No Lens Flare", &g_on[kFlare], "No streaks and spots from the sun and bright lights.")
        .toggle("No Motion Blur", &g_on[kMotion], "The picture stays sharp when you turn or drive fast.")
        .toggle("No Depth of Field", &g_on[kDepth], "The background stays sharp, also when you aim and in cutscenes.")
        .toggle("No Kill Flash", &g_on[kKill], "The screen no longer flashes when you kill someone.");
}
void tick(double) {
    bool want[kSwitches], any = false;
    for (int s = 0; s < kSwitches; ++s) any |= want[s] = wanted(s);
    if (any && !ready() && g_hookStart <= 0) return;
    g_noFlash = want[kKill];
    for (Value& v : g_values) if (v.hold.load(std::memory_order_relaxed) != want[v.of]) v.hold.store(want[v.of], std::memory_order_release);
}
void off() {
    std::fill(std::begin(g_on), std::end(g_on), false);
    g_noFlash = false;
    for (Value& v : g_values) v.hold = false;  // the other five come back with the next tick if their rows are still on
}
}  // namespace nocat::ported_picture
