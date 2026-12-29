// The camera, photos, and three small things beside them. The copied parts are in the ported_photo_*.inl files beside this one.
//   Fly in Photo Studio          GTA-VI-Free-Camera-Photo-Studio, HTTPJXRDN, 54462a9 (MIT)
//   Photo Look                   ViceEditor, crxhvrd, a05d276 (MIT)
//   Camera Tracks                MangoMenu, Lorkydey, 9e0cb7a (MIT)
//   Shake, Tilt, smooth tracks   simplecameraVI, crxhvrd, eff0016 (MIT)
//   Radio Volume Button    VolumeTiers, realdegrees, 5c7c507 (MIT)
//   Rivers and Lakes             street-names, the Street Names authors, 0160e8a (MIT)
//   Photo Poses                  FurryWardrobe, TNTBomber178, c67a636 (MIT)
// The licences are in licenses/ported/photo.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

extern HMODULE g_module;  // main.cpp
namespace nocat::gearhint { void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); }
namespace nocat::headphones { bool supported(); bool state(const Ped& me, std::string* what); }

namespace nocat::ported_photo {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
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
bool same(uintptr_t at, const uint8_t* want, size_t n) {
    uint8_t now[16];
    return n <= sizeof now && peek(at, now, n) && !memcmp(now, want, n);
}
struct HookFns {  // what only newer ViceHooks have: null where it hasn't
    BOOL (*varGet)(uint32_t, float*) = nullptr;
    BOOL (*varSet)(uint32_t, float) = nullptr;
    void (*varClear)(uint32_t) = nullptr;
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    BOOL (*unhook)(int) = nullptr;
};
const HookFns& hookFns() {
    static const HookFns k = [] {
        HookFns f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            get(f.varGet, "timecycleVarGet");
            get(f.varSet, "timecycleVarSet");
            get(f.varClear, "timecycleVarClear");
            get(f.hook, "hookInstall");
            get(f.unhook, "hookRemove");
        }
        return f;
    }();
    return k;
}
#include "ported_photo_studio.inl"
#include "ported_photo_look.inl"
#include "ported_photo_moves.inl"
#include "ported_photo_radio.inl"
#include "ported_photo_water.inl"
#include "ported_photo_poses.inl"

// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    studio::out();
    wheel::out();
    look::clear();
    moves::stop();
    poses::stop();
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_photo: no page %s", page);
}
}  // namespace

// ---- called by the freecam (in src/), every frame its own camera is up ----
bool camBefore(int, Vector3* pos, float* yaw, float* pitch, float* fov) {  // before it's put in place: a track has it
    moves::Key k;
    if (moves::step(&k)) { *pos = k.pos; *yaw = k.yaw; *pitch = k.pitch; *fov = k.fov; }
    moves::g_shot = {*pos, *yaw, *pitch, *fov};
    moves::g_shotAt = util::now();
    return moves::playing();
}
void camAfter(int cam, const Vector3& pos, float yaw, float pitch, float fov, float dt) {
    moves::shake(pos, dt);
    moves::push(cam, pos, yaw, pitch);
    look::lens(cam, pos, fov);
}
bool camPlaying() { return moves::playing(); }  // the freecam's button bar stays out of the shot

void install() {
    util::onPluginUnload(&letGo);  // the game mustn't be left calling into a plugin that's gone
    // pages first: making one can move the others
    const int lookP = ui::create("Photo Look", "nocat_photolook"), track = ui::create("Camera Tracks", "nocat_track"), pose = ui::create("Photo Poses", "nocat_poses");
    int groups[6];
    for (int g = 0; g < 6; ++g) groups[g] = ui::create(poses::kGroups[g], "nocat_poses");

    look::Settings& s = look::g_s;
    ui::get(lookP).toggle("Photo Look", &look::g_on, "Changes the picture with the settings below while Detached Freecam is on. The game looks normal again when you leave it.")
        .list("Filter", &s.filter, look::filterNames(), "A ready-made look.")
        .integer("Filter Strength", &s.strength, 0, 100, 5, "%d%%", "How strong the filter is.")
        .toggle("Blurred Background", &s.dof, "Only what's in focus is sharp, as with a real camera.")
        .toggle("Focus on You", &s.focusOnYou, "Your character is always the sharp one. Off: Focus Distance decides.")
        .real("Focus Distance", &s.focus, 0.3f, 300.f, 0.5f, "%.1f m", "How far away things are sharp, with Focus on You off.")
        .integer("Blur Amount", &s.blur, 0, 100, 5, "%d%%", "How blurred everything else gets.")
        .integer("Brightness", &s.bright, -100, 100, 5, "%+d", "Darker or brighter.")
        .integer("Contrast", &s.contrast, -100, 100, 5, "%+d", "The difference between dark and light.")
        .integer("Color", &s.colour, -100, 100, 5, "%+d", "All the way down is black and white.")
        .integer("Warmth", &s.warmth, -100, 100, 5, "%+d", "Shifts the picture's color temperature.")
        .integer("Tint", &s.tint, -100, 100, 5, "%+d", "Shifts the picture between green and pink.")
        .integer("Shadows", &s.shadows, -100, 100, 5, "%+d", "Darker or lighter dark parts.")
        .integer("Highlights", &s.highlights, -100, 100, 5, "%+d", "Darker or lighter bright parts.")
        .integer("Midtones", &s.gamma, -100, 100, 5, "%+d", "Darker or lighter in between.")
        .integer("Dark Corners", &s.vignette, 0, 100, 5, "%d%%", "Darkens the edges of the picture.")
        .integer("Film Grain", &s.grain, 0, 100, 5, "%d%%", "The fine noise of old film.")
        .integer("Glow", &s.bloom, 0, 100, 5, "%d%%", "Bright lights glow.")
        .integer("Lens Flare", &s.flare, 0, 100, 5, "%d%%", "Streaks from bright lights.")
        .integer("Color Fringes", &s.fringe, 0, 100, 5, "%d%%", "Colored edges, as from a cheap lens.")
        .integer("Motion Blur", &s.motion, 0, 100, 5, "%d%%", "Blurs what moves.")
        .toggle("Mirror Picture", &s.mirror, "Swaps left and right.")
        .action("Reset Photo Look", "Every setting on this page back to normal.", [] { look::g_s = look::Settings{}; });

    std::vector<std::string> shakes;
    for (const moves::Shake& k : moves::kShakes) shakes.push_back(k.label);
    ui::get(track).action("Add Camera Point", "Saves where the freecam is now. Fly on and add the next one.", [] { moves::add(); }).val([] { moves::load(); return util::fmt("%d", int(moves::g_keys.size())); })
        .action("Play Track", "The freecam flies through your points. {B} stops it.", [] { moves::play(); })
        .real("Seconds per Point", &moves::g_seconds, 1.f, 20.f, 0.5f, "%.1f s", "How long it takes from one point to the next.")
        .list("Path", &moves::g_path, {"Smooth", "Stop at Each"}, "Flow through every point, or slow down at each one.")
        .toggle("Loop", &moves::g_loop, "Starts over at the end, until you press {B}.").noSave()
        .action("Remove Last Point", "Takes away the point you added last.", [] { moves::undo(); })
        .action("Remove All Points", "Start a new track.", [] { moves::wipe(); })
        .list("Camera Shake", &moves::g_shake, shakes, "The freecam moves as if somebody holds it.")
        .toggle("Shake Only When Moving", &moves::g_still, "Steady while the camera stands still.")
        .integer("Tilt", &moves::g_tilt, -180, 180, 5, "%d\xC2\xB0", "Leans the freecam to one side.");

    ui::Menu& p = ui::get(pose);
    for (int g = 0; g < 6; ++g) p.link(poses::kGroups[g], groups[g], "Pick a pose. It works anywhere, also on a roof or a car.");
    p.action("Move the Pose", "Left stick moves you, triggers go up and down, LB and RB turn you. {B} when it's right.", [] { poses::startMoving(); })
        .action("Face the Camera", "Turns you toward the camera.", [] { poses::faceCamera(); })
        .action("Put on the Ground", "Down onto whatever is under you.", [] { poses::onGround(); })
        .action("Stop Posing", "You can walk again.", [] { poses::stop(); }).val([] { return poses::g_playing ? poses::g_name : std::string(); });
    for (const poses::Pose& k : poses::kPoses) {
        const uint32_t h = k.hash;
        const std::string name = k.name;
        ui::get(groups[k.group]).action(name, "You hold this pose until you pick Stop Posing.", [h, name] { poses::play(h, name); })
            .val([h] { return poses::g_playing == h ? std::string("On") : std::string(); });
    }
    for (int g = 0; g < 6; ++g) ui::get(groups[g]).action("Stop Posing", "You can walk again.", [] { poses::stop(); });

    on("Creator & Freecam", [&](ui::Menu& m) {
        m.link("Photo Look", lookP, "Blurred background, light, colors and filters for the freecam.")
            .link("Camera Tracks", track, "Let the freecam fly by itself, shake it or tilt it.")
            .link("Photo Poses", pose, "Hold a pose anywhere for a picture.")
            .toggle("Fly in Photo Studio", &studio::g_on, "In the game's own Photo Studio, press {Y} to hide its menu. Sticks and triggers fly the camera then, D-pad zooms and tilts.");
    });
    int radio = -1;
    for (int m = 0; m < ui::menuCount() && radio < 0; ++m) for (const ui::Item& i : ui::get(m).items) if (i.label == "Radio Volume Keys") { radio = m; break; }
    if (radio >= 0) ui::get(radio).toggle("Radio Volume Button", &wheel::g_on, "Adds a volume button to the game's own radio menu, in a car and with headphones on. Your own volume comes back when the radio is off.");
    else util::log("ported_photo: no page with Radio Volume Keys");
    on("Street Names", [](ui::Menu& m) { m.toggle("Rivers and Lakes", &water::g_on, "Shows the name of the water when you swim or take a boat out."); });
}

void tick(double now) {
    studio::tick();
    if (!wheel::g_checked) wheel::recover();
    look::tick(now);
    if (moves::playing() && util::now() - moves::g_shotAt > 0.5) moves::stop();  // the freecam is off
    if (!wheel::g_on && !wheel::g_in && !water::g_on && !poses::g_playing) return;
    const Ped me = game::me();
    if (!me.valid()) return;
    wheel::tick(me, now);
    water::tick(me, now);
    poses::tick(me);
}

void off() {
    studio::g_on = wheel::g_on = look::g_on = water::g_on = moves::g_loop = false;
    moves::g_shake = moves::g_tilt = 0;
    letGo();
}

}  // namespace nocat::ported_photo
