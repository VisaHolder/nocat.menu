// The photo look for the freecam: depth of field and the Photo Studio's picture settings. #included by ported_photo.cpp, which names where it comes from.
// postfx_exposure is never held here: Night Vision (extras_fun.cpp, expose()) has that one. Brightness is the colour grading's gain instead, so the
// source's filters that need postfx_exposure are left out.
namespace look {
struct Var { const char* name; float value; };
struct Filter { const char* label; std::vector<Var> vars; };
const std::vector<Filter>& filters() {
    static const std::vector<Filter> f = {
        {"None", {}},
        {"Strong Contrast", {{"postfx_local_exposure_sh_contrast", 0.25f}, {"postfx_local_exposure_hl_contrast", 0.75f}, {"postfx_local_exposure_dt_contrast", 2.0f},
                             {"postfx_local_exposure_blur_lum_amount", 1.0f}}},
        {"Fisheye", {{"lens_dist_coeff", 0.75f}, {"lens_dist_use_auto_scaling", 1.0f}, {"postfx_local_exposure_sh_contrast", 0.5f}, {"postfx_local_exposure_hl_contrast", 0.75f}}},
        {"Crisp", {{"postfx_local_exposure_hl_contrast", 0.75f}, {"postfx_local_exposure_blur_lum_amount", 0.75f}, {"postfx_local_exposure_sh_contrast", 0.5f},
                   {"postfx_local_exposure_dt_contrast", 2.0f}}},
        {"Soft", {{"postfx_local_exposure_sh_contrast", 0.75f}, {"postfx_local_exposure_hl_contrast", 0.75f}}},
        {"Faded", {{"postfx_local_exposure_sh_contrast", 0.75f}, {"postfx_local_exposure_hl_contrast", 0.75f}, {"postfx_desaturation", 1.1f}}},
    };
    return f;
}
std::vector<std::string> filterNames() { std::vector<std::string> n; for (const Filter& f : filters()) n.push_back(f.label); return n; }

struct Settings {  // -100 to 100 or 0 to 100: 0 leaves the game's look alone
    bool dof = false, focusOnYou = true, mirror = false;
    float focus = 10.f;
    int blur = 50, filter = 0, strength = 100, bright = 0, contrast = 0, colour = 0, gamma = 0, shadows = 0, highlights = 0, warmth = 0, tint = 0, vignette = 0, grain = 0, bloom = 0,
        flare = 0, fringe = 0, motion = 0;
};
bool g_on = false;
Settings g_s;
std::unordered_map<uint32_t, float> g_now, g_held, g_game;  // what's wanted this frame, what's held, the game's own values under it
int g_dofCam = -1, g_blurCam = -1;
float g_sharpAt = 0;

bool ready() { return hookFns().varGet && hookFns().varSet && hookFns().varClear; }
void hold(const char* name, float v) { g_now[util::joaat(name)] = v; }
float gameValue(const char* name) {  // read before it's held: afterwards it would be ours
    const uint32_t h = util::joaat(name);
    const auto it = g_game.find(h);
    if (it != g_game.end() && g_held.count(h)) return it->second;
    float v = 0;
    if (!yes(hookFns().varGet(h, &v)) || !std::isfinite(v)) v = 0;
    return g_game[h] = v;
}
float lerp(float a, float b, float k) { return a + (b - a) * k; }
float both(float s, float least, float middle, float most) { return s < 0 ? lerp(middle, least, -s) : lerp(middle, most, s); }
void clear() {
    if (!g_held.empty() && ready()) for (const auto& v : g_held) hookFns().varClear(v.first);
    g_held.clear();
    g_game.clear();
    g_now.clear();
}
void apply(double now) {
    static double s_again = 0;
    const Settings& s = g_s;
    const auto of = [](int v) { return float(v) / 100.f; };
    g_now.clear();
    if (s.bright || s.colour || s.gamma || s.shadows || s.highlights || s.contrast) {
        hold("postfx_color_grading_alt_enabled", 1.f);
        hold("postfx_color_grading_alt_global_gain_a", both(of(s.bright), 0.f, 1.f, 2.f));
        hold("postfx_color_grading_alt_global_saturation_a", both(of(s.colour), 0.f, 1.f, 2.f));
        hold("postfx_color_grading_alt_global_gamma_a", both(of(s.gamma), 0.5f, 1.f, 2.f));
        const float sh = std::clamp(of(s.shadows - s.contrast), -1.f, 1.f), hl = std::clamp(of(s.highlights + s.contrast), -1.f, 1.f);  // contrast: darks down, lights up
        hold("postfx_color_grading_alt_shadows_offset_a", both(sh, -0.1f, 0.f, 0.1f));
        hold("postfx_color_grading_alt_shadows_gain_a", both(sh, 0.f, 1.f, 2.f));
        hold("postfx_color_grading_alt_highlights_offset_a", both(hl, -0.1f, 0.f, 0.1f));
        hold("postfx_color_grading_alt_highlights_gain_a", both(hl, 0.f, 1.f, 2.f));
    }
    if (s.warmth) {
        float was = gameValue("postfx_white_balance_dst_color_temp");
        if (was < 1000.f) was = 6500.f;
        hold("postfx_white_balance_dst_color_temp", both(of(s.warmth), 2500.f, was, 8000.f));
    }
    if (s.tint) hold("postfx_white_balance_src_color_tint", of(s.tint));
    if (s.vignette) hold("postfx_vignette_intensity", of(s.vignette));
    if (s.grain) hold("postfx_noise", of(s.grain));
    if (s.bloom) hold("postfx_intensity_bloom", of(s.bloom));
    if (s.flare) hold("postfx_lens_flares_intensity", of(s.flare) * 0.1f);
    if (s.fringe) { hold("chrom_aberration_coeff", -0.1f * of(s.fringe)); hold("chrom_aberration_coeff2", -0.05f * of(s.fringe)); }
    if (s.mirror) hold("postfx_uv_transform_flip_x", 1.f);
    if (s.filter > 0 && s.filter < int(filters().size()))
        for (const Var& v : filters()[size_t(s.filter)].vars) hold(v.name, lerp(gameValue(v.name), v.value, of(s.strength)));

    const bool again = now >= s_again;
    if (again) s_again = now + 1.0;
    for (const auto& v : g_now) {
        const auto was = g_held.find(v.first);
        if (again || was == g_held.end() || was->second != v.second) hookFns().varSet(v.first, v.second);
    }
    for (const auto& v : g_held) if (!g_now.count(v.first)) { hookFns().varClear(v.first); g_game.erase(v.first); }
    g_held = g_now;
}
void tick(double now) {
    if (!g_on || !freecam::active()) { if (!g_held.empty() || !g_game.empty()) clear(); return; }
    if (!ready()) {
        g_on = false;
        return util::notify("Photo Look needs a newer ViceHook");
    }
    apply(now);
}

// ---- the lens itself ----
struct Dof {  // what _SET_CAM_DOF_PARAMS reads in 1.0.2.1
    float fnum, fnumMin = 0.5f, fnumMax = 256.f, focal, focalMin = 35.f, focalMax = 50.f;
    uint8_t useFnum = 1, rest[7] = {};
};
static_assert(sizeof(Dof) == 0x20, "the game's layout");
constexpr uint64_t kDof = 0x0B0E404D1B486BA1ull, kDofOff = 0x2CF00221E03938D8ull, kFocus = 0xE48A98CDEE0CD449ull, kMotion = 0x9BE7E061BA0276ECull;
float fNumber(float narrow) { return 1.4f * std::pow(22.f / 1.4f, std::clamp(narrow, 0.f, 1.f)); }
float focalLength(float fov) { return 12.f / std::tan(std::clamp(fov, 1.f, 130.f) * 0.008726646f); }
void lens(int cam, const Vector3& at, float fov) {  // every frame of the freecam's own camera
    const bool dof = g_on && g_s.dof && game::nativeOk(kDof) && game::nativeOk(kDofOff) && game::nativeOk(kFocus);
    if (dof) {
        g_sharpAt = std::max(0.3f, g_s.focusOnYou ? game::dist(at, game::coords(game::me())) : g_s.focus);
        vh::invoke<void>(kFocus, cam, g_sharpAt);
        alignas(16) Dof d;
        d.fnum = fNumber(1.f - float(g_s.blur) / 100.f);
        d.focal = focalLength(fov);
        vh::invoke<void>(kDof, cam, reinterpret_cast<Any>(&d));
        g_dofCam = cam;
    } else if (g_dofCam == cam) {  // the camera keeps the last blur until told
        vh::invoke<void>(kDofOff, cam);
        vh::invoke<void>(kFocus, cam, 1000.f);
        g_dofCam = -1;
    }
    const bool motion = g_on && g_s.motion && game::nativeOk(kMotion);
    if (motion || g_blurCam == cam) {
        vh::invoke<void>(kMotion, cam, motion ? float(g_s.motion) / 100.f : 0.f);
        g_blurCam = motion ? cam : -1;
    }
}
}  // namespace look
