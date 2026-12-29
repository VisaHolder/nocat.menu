// The picture: screen filters off, night vision. #included by ported_power.cpp, which names where each comes from.

// ---- who holds which value of the game's picture. ViceHook keeps a value every frame, over the weather and the modifiers, until it's cleared. This table is
// the only place here that sets or clears one: night vision goes before the filters, and only what's held here is ever cleared ----
enum Filter { kVignette, kTint, kGrain, kLens, kHaze, kFilters, kNoFilter = -1 };
bool g_filter[kFilters] = {};
struct Look { const char* name; int filter; float neutral; bool night; uint32_t id = 0; float at = 0; bool want = false, held = false, refused = false; float to = 0; };
Look g_looks[] = {
    // vice-patch, filters.cpp: the names and the value each has when it does nothing
    {"postfx_vignette_intensity", kVignette, 0, false},
    {"postfx_grad_top_col_mult", kVignette, 1, false}, {"postfx_grad_middle_col_mult", kVignette, 1, false}, {"postfx_grad_bottom_col_mult", kVignette, 1, false},
    {"postfx_grad_top_dynamic_mult", kVignette, 0, false}, {"postfx_grad_middle_dynamic_mult", kVignette, 0, false}, {"postfx_grad_bot_dynamic_mult", kVignette, 0, false},
    {"postfx_grad_left_dynamic_mult", kVignette, 0, false}, {"postfx_grad_center_dynamic_mult", kVignette, 0, false}, {"postfx_grad_right_dynamic_mult", kVignette, 0, false},
    {"postfx_grad_dynamic_contrast_heuristic_enable", kVignette, 0, false},
    {"color_temperature_target", kTint, 0, false}, {"color_temperature_tint", kTint, 0, false},
    {"postfx_noise", kGrain, 0, true},  // the only one both want
    {"chrom_aberration_coeff", kLens, 0, false}, {"chrom_aberration_coeff2", kLens, 0, false}, {"lens_dist_coeff", kLens, 0, false}, {"lens_dist_cube_coeff", kLens, 0, false},
    {"hh_ly1_minIntensity", kHaze, 0, false}, {"hh_ly1_maxIntensity", kHaze, 0, false}, {"hh_ly2_minIntensity", kHaze, 0, false}, {"hh_ly2_maxIntensity", kHaze, 0, false},
    {"hh_ly3_minIntensity", kHaze, 0, false}, {"hh_ly3_maxIntensity", kHaze, 0, false}, {"hh_ly4_minIntensity", kHaze, 0, false}, {"hh_ly4_maxIntensity", kHaze, 0, false},
    // native-night-vision
    {"postfx_exposure", kNoFilter, 0, true}, {"postfx_intensity_bloom", kNoFilter, 0, true}, {"postfx_noise_size", kNoFilter, 0, true},
    {"postfx_correct_col_r", kNoFilter, 0, true}, {"postfx_correct_col_g", kNoFilter, 0, true}, {"postfx_correct_col_b", kNoFilter, 0, true},
    {"postfx_shift_col_r", kNoFilter, 0, true}, {"postfx_shift_col_g", kNoFilter, 0, true}, {"postfx_shift_col_b", kNoFilter, 0, true},
    {"postfx_grad_top_col_r", kNoFilter, 0, true}, {"postfx_grad_top_col_g", kNoFilter, 0, true}, {"postfx_grad_top_col_b", kNoFilter, 0, true},
    {"postfx_grad_middle_col_r", kNoFilter, 0, true}, {"postfx_grad_middle_col_g", kNoFilter, 0, true}, {"postfx_grad_middle_col_b", kNoFilter, 0, true},
    {"postfx_grad_bottom_col_r", kNoFilter, 0, true}, {"postfx_grad_bottom_col_g", kNoFilter, 0, true}, {"postfx_grad_bottom_col_b", kNoFilter, 0, true},
};
struct LookFns {
    BOOL (*get)(uint32_t, float*) = nullptr;
    BOOL (*set)(uint32_t, float) = nullptr;
    void (*clear)(uint32_t) = nullptr;
    BOOL (*look)(uint32_t, float) = nullptr;
    void (*lookOff)() = nullptr;
};
const LookFns& lookFns() {
    static const LookFns k = [] {
        LookFns f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            get(f.get, "timecycleVarGet");
            get(f.set, "timecycleVarSet");
            get(f.clear, "timecycleVarClear");
            get(f.look, "timecycleSet");
            get(f.lookOff, "timecycleClear");
        }
        return f;
    }();
    return k;
}
bool lookReady() { return lookFns().get && lookFns().set && lookFns().clear; }

bool g_night = false, g_nightLive = false, g_nightRead = false;  // the switch; it's starting or on; its own values are read, so the sliders may act
Look* lookAt(const char* name) { for (Look& l : g_looks) if (!std::strcmp(l.name, name)) return &l; return nullptr; }
void lookSync() {  // what's wanted now, and only what changed goes to the game
    if (!lookReady()) return;
    static double s_again = 0;
    const double now = util::now();
    const bool again = now >= s_again || s_again - now > 2.0;  // Did another page that holds the same one let it go? Set again then
    if (again) s_again = now + 1.0;
    for (Look& l : g_looks) {
        bool want = false;
        float to = 0;
        if (g_nightLive && l.night) want = g_nightRead && l.want, to = l.at;
        else if (l.filter != kNoFilter && g_filter[l.filter]) want = true, to = l.neutral;
        if (!want) {
            if (l.held) lookFns().clear(l.id);
            l.held = l.refused = false;
            continue;
        }
        if (l.refused) continue;
        if (l.held && l.to == to) {
            float v = to;  // the exposure is left as it is: City Look puts its own light on top of ours
            if (!again || !std::strcmp(l.name, "postfx_exposure") || !yes(lookFns().get(l.id, &v)) || std::fabs(v - to) < 0.01f) continue;
        }
        if (!l.id) l.id = util::joaat(l.name);
        if (yes(lookFns().set(l.id, to))) l.held = true, l.to = to;
        else {
            l.refused = true;
            util::log("ported_power: this game has no picture value %s", l.name);
        }
    }
}

// ---- night vision: the game's own goggles picture, with its exposure, glow, noise and colours held on top of it ----
constexpr const char* kTints[5][3] = {{"postfx_correct_col_r", "postfx_correct_col_g", "postfx_correct_col_b"}, {"postfx_shift_col_r", "postfx_shift_col_g", "postfx_shift_col_b"},
                                      {"postfx_grad_top_col_r", "postfx_grad_top_col_g", "postfx_grad_top_col_b"}, {"postfx_grad_middle_col_r", "postfx_grad_middle_col_g", "postfx_grad_middle_col_b"},
                                      {"postfx_grad_bottom_col_r", "postfx_grad_bottom_col_g", "postfx_grad_bottom_col_b"}};
struct Style { const char* name; float r, g, b; };
constexpr Style kStyles[] = {{"Goggles", -1, -1, -1}, {"Green", 0.25f, 1.f, 0.25f}, {"Blue", 0.25f, 0.55f, 1.f}, {"Cyan", 0.2f, 1.f, 1.f}, {"Red", 1.f, 0.18f, 0.12f},
                             {"Amber", 1.f, 0.65f, 0.1f}, {"Purple", 0.7f, 0.3f, 1.f}, {"Pink", 1.f, 0.35f, 0.75f}, {"White", 1.f, 1.f, 1.f}, {"Just Brighter", -1, -1, -1}};
constexpr int kBrighter = 9;            // no goggles picture: ours as it was before, for who doesn't want the colour
constexpr float kBrighterBy = 3.f;
int g_nightStyle = 0, g_nightStrength = 100, g_nightBloom = 100, g_nightNoise = 100, g_nightNoiseSize = 75;
float g_nightExposure = 0.f;
bool g_nightPad = false;
struct { float exposure = 0, bloom = 0, noise = 0, size = 0, tint[5][3] = {}; bool tintOk[5] = {}; } g_own;  // the goggles' own values, read each time it comes on
int g_nightGen = 0, g_nightIndex = -1;
bool g_nightLook = false, g_nightScript = false;  // the picture is on; it's the script modifier (which others use too)
int g_madeStyle = -1, g_madeStrength = 0;
double g_nightAgain = 0;
int lookIndex() { return GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(); }
void nightLookOff() {
    if (!g_nightLook) return;
    g_nightLook = false;
    if (lookFns().lookOff && (!g_nightScript || lookIndex() == g_nightIndex)) lookFns().lookOff();  // someone else's that came after stays
}
void nightEnd() {
    if (!g_nightLive) return;
    ++g_nightGen;
    g_nightLive = g_nightRead = false;
    nightLookOff();
}
void nightJob(int gen) {  // worker: ViceHook waits there until the game has taken the picture
    const auto mine = [gen] { return gen == g_nightGen && g_nightLive; };
    WAIT(60);  // what was held is let go by now, so the game's own values can be read
    if (!mine()) return;
    const int style = g_nightStyle, strength = g_nightStrength;
    if (style == kBrighter) nightLookOff();
    else {
        const int was = lookIndex();
        if (!lookFns().look || !yes(lookFns().look(util::joaat("EquipmentNightVision"), float(strength) / 100.f))) {
            if (mine()) g_night = false;
            return util::notify("Night Vision isn't available in this game build");
        }
        const int now = lookIndex();
        if (now != was) g_nightScript = true;
        g_nightIndex = now;
        g_nightLook = true;
        if (!mine()) { if (!g_nightLive) nightLookOff(); return; }
    }
    WAIT(100);
    if (!mine()) return;
    const auto read = [](const char* name, float* to) { return yes(lookFns().get(util::joaat(name), to)) && std::isfinite(*to); };
    if (!read("postfx_exposure", &g_own.exposure)) g_own.exposure = 0;
    if (!read("postfx_intensity_bloom", &g_own.bloom)) g_own.bloom = 0;
    if (!read("postfx_noise", &g_own.noise)) g_own.noise = 0;
    if (!read("postfx_noise_size", &g_own.size)) g_own.size = 0;
    for (int g = 0; g < 5; ++g) {
        g_own.tintOk[g] = true;
        for (int c = 0; c < 3; ++c) if (!read(kTints[g][c], &g_own.tint[g][c])) g_own.tintOk[g] = false;
    }
    g_madeStyle = style;
    g_madeStrength = strength;
    g_nightRead = true;
}
void nightStart() {
    g_nightLive = true;
    g_nightRead = false;
    lookSync();
    const int gen = ++g_nightGen;
    if (!jobs::post("Night Vision", [gen] { nightJob(gen); })) g_night = false;
}
void nightValues() {
    const auto put = [](const char* name, bool want, float to) { if (Look* l = lookAt(name)) l->want = want, l->at = to; };
    const auto part = [](float own, float fallback, int pct) { return (std::fabs(own) > 0.001f ? own : fallback) * float(pct) / 100.f; };
    const bool plain = g_madeStyle == kBrighter;
    const float by = g_nightExposure + (plain ? kBrighterBy : 0.f);
    put("postfx_exposure", std::fabs(by) > 0.001f, g_own.exposure + by);
    put("postfx_intensity_bloom", !plain && g_nightBloom != 100, part(g_own.bloom, 1.f, g_nightBloom));
    put("postfx_noise", plain ? g_filter[kGrain] : g_nightNoise != 100, plain ? 0.f : part(g_own.noise, 0.25f, g_nightNoise));
    put("postfx_noise_size", !plain && g_nightNoiseSize != 100, part(g_own.size, 1.f, g_nightNoiseSize));
    const Style& s = kStyles[std::clamp(g_madeStyle, 0, kBrighter)];
    const float rgb[3] = {s.r, s.g, s.b};
    for (int g = 0; g < 5; ++g) {
        float peak = std::max({g_own.tint[g][0], g_own.tint[g][1], g_own.tint[g][2]});
        if (peak <= 0.f) peak = 1.f;
        for (int c = 0; c < 3; ++c) put(kTints[g][c], s.r >= 0.f && g_own.tintOk[g], rgb[c] * peak);
    }
}
void nightPad(const Ped& me, double now) {  // D-pad left held alone, on foot, menu closed. In a car it's the radio
    static double s_from = 0;
    util::Pad pad;
    const bool down = !ui::isOpen() && util::padState(&pad) && pad.buttons == 0x0004 && !inCar(me);
    if (!down) { s_from = 0; return; }
    if (s_from == 0) s_from = now;
    if (s_from > 0 && now - s_from > 0.5) { g_night = !g_night; s_from = -1; }
}
void lookTick(const Ped& me, double now) {
    static bool s_any = false;
    static double s_check = 0, s_changed = 0;
    static int s_style = 0, s_strength = 0;
    if (g_nightPad) nightPad(me, now);
    const bool filters = std::any_of(std::begin(g_filter), std::end(g_filter), [](bool b) { return b; });
    if (!g_night && !g_nightLive && !filters && !s_any) return;
    s_any = g_night || filters;  // once more after the last goes off
    if (!lookReady()) {
        g_night = false;
        std::fill(std::begin(g_filter), std::end(g_filter), false);
        return util::notify("This needs a newer ViceHook");
    }
    if (g_night && !g_nightLive) nightStart();
    else if (!g_night && g_nightLive) nightEnd();
    if (g_nightLive && g_nightRead) {
        if (s_style != g_nightStyle || s_strength != g_nightStrength) s_style = g_nightStyle, s_strength = g_nightStrength, s_changed = now;
        if ((g_madeStyle != g_nightStyle || g_madeStrength != g_nightStrength) && now - s_changed > 0.3) nightStart();  // once you've stopped scrolling
        else if (now >= s_check) {
            s_check = now + 1.0;
            if (const int i = g_nightLook && g_nightScript ? lookIndex() : g_nightIndex; i != g_nightIndex) {
                if (i < 0) nightStart();  // a loaded save took it off
                else {
                    g_night = false;
                    nightEnd();
                    util::notify("Night Vision is off: another screen effect came on");
                }
            }
        }
        if (g_nightRead) nightValues();
    }
    lookSync();
}
void lookBack() {
    nightEnd();
    g_night = false;
    std::fill(std::begin(g_filter), std::end(g_filter), false);
    lookSync();
}
