// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The manual gearbox tells you its buttons: a small bar at the bottom while you drive in manual (Vehicle > Drivetrain & Sound).
// And the speedometer beside the map (interface.inl draws it): whenever you drive a car or a bike, manual or not.
#include "kerosene.h"
#include "drivetrain.h"
#include <string>
#include <vector>
namespace drive { bool nocatGear(std::string* gear, float* revs, int* speed, const char** unit); bool nocatGauge(std::string* gear, float* revs, int* speed, const char** unit); }
namespace vehicles { bool drivetrainSupported(uint64_t model); }
namespace ui { void hudRow(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); void hudGear(const std::string& gear, int speed, const char* unit, float revs); void hudShift(const std::string& down, const std::string& up); }
namespace nativeWardrobe { bool nocatShopUp(); }  // native_wardrobe.cpp: the game's own shop menu is up, nothing of ours over it
namespace nocat::gearhint {
int g_mode = 1;  // 0 off, 1 always in manual, 2 the first 20 seconds
int* mode() { return &g_mode; }
bool g_gauge = true;  // Vehicle > Speedometer > Show Gauge
bool* gauge() { return &g_gauge; }
bool g_pad = false;
bool atWheel() {  // at the wheel of something with gears: not a helicopter, plane or boat. Auto Drive counts
    if (!game::driverSeat() || noclip::active() || freecam::active() || spooner::active()) return false;
    static Vehicle s_v;
    static bool s_is = false;
    const Vehicle v = game::vehicle();
    static double s_look = 0.0;  // a car just made isn't known yet: asked again until it is
    const double now = util::now();
    if (!(v == s_v)) { s_v = v; s_is = false; s_look = 0.0; }
    if (!s_is && now >= s_look) { s_look = now + 1.0; s_is = game::exists(v) && vehicles::drivetrainSupported(game::modelOf(v)); }
    return s_is;
}
bool driving() { return !vautodrive::active() && atWheel(); }  // you are the one changing gear
double g_swapped = -100.0;
int g_gaugeDrawn = 0;
// Our speedometer is on the screen this frame: Kerosene's own speedometer and its tachometer stay away then (src/ asks).
bool gaugeUp() {
    if (!g_gauge || ui::hidden() || !atWheel() || nativeWardrobe::nocatShopUp()) return false;  // it stays while the menu is open: the switch shows what it does
    return ((CAM::IS_GAMEPLAY_CAM_RENDERING() & 0xFF) || firstperson::on()) && !(CAM::IS_SCREEN_FADING_OUT() & 0xFF) && !(CAM::IS_SCREEN_FADED_OUT() & 0xFF);  // not over a cutscene or a black screen
}
bool gaugeCar() { return g_gauge && atWheel(); }  // a car our speedometer is for: the plain one never takes its place there
void drawGauge() {
    static float s_revs = 0;
    std::string gear;
    float revs = 0;
    int speed = 0;
    const char* unit = "";
    if (!gaugeUp() || !drive::nocatGauge(&gear, &revs, &speed, &unit)) { s_revs = 0; return; }
    s_revs += (revs - s_revs) * 0.35f;
    // The overlay repaints when what is drawn changes: the number ten times a second and the band in steps of half a
    // degree still read as live, and a car standing still repaints nothing.
    static double s_at = -1.0;
    static int s_speed = 0;
    const double now = util::now();
    if (now - s_at >= 0.1 || now < s_at) { s_at = now; s_speed = speed; }
    ++g_gaugeDrawn;
    ui::hudGear(gear, s_speed, unit, std::round(s_revs * 540.f) / 540.f);
}
// X and B held together: manual or automatic. (Held buttons never shift: drivetrain.cpp only takes taps.)
void tick(double now) {
    static double s_both = 0.0;
    static bool s_done = false;
    util::Pad p{};
    g_pad = util::padState(&p);
    auto& o = drive::settings;
    if (!o.enabled || !g_pad || (p.buttons & 0x6000) != 0x6000 || ui::isOpen() || !driving()) { s_both = 0.0; s_done = false; return; }
    if (s_both == 0.0) s_both = now;
    if (s_done || now - s_both < 0.6) return;
    s_done = true;
    o.mode = 1 - o.mode;
    drive::save();
    g_swapped = now;  // the gear and its buttons appear or go: "Automatic" shows in their place for a moment
}
void draw(double now) {
    tick(now);
    drawGauge();
    ui::hudShift("", "");  // set again below while you shift yourself: shown from the next frame
    static double s_since = -1.0;
    const auto& o = drive::settings;
    if (o.enabled && o.mode != 0 && now - g_swapped < 2.0 && !ui::isOpen() && !ui::hidden() && driving()) ui::hudRow("Automatic", {});
    if (!g_mode || !o.enabled || o.mode != 0 || ui::isOpen() || ui::hidden() || !driving()) { if (!o.enabled || o.mode != 0 || !driving()) s_since = -1.0; return; }
    if (s_since < 0.0) s_since = now;
    if (g_mode == 2 && now - s_since > 20.0) return;
    const bool pad = g_pad && ui::padHints() && o.preset > 0;
    const int fam = util::padFamily();
    static const char* const kUp[3][4] = {{"", "RB", "D-PAD UP", "B"}, {"", "R1", "UP", "CIRCLE"}, {"", "R", "UP", "A"}};
    static const char* const kDown[3][4] = {{"", "LB", "D-PAD DOWN", "X"}, {"", "L1", "DOWN", "SQUARE"}, {"", "L", "DOWN", "Y"}};
    static const char* const kClutch[3][3] = {{"", "LB", "RB"}, {"", "L1", "R1"}, {"", "L", "R"}};
    static const char* const kKeyUp[] = {"NUM 9", "E", "R", "NUM +"}, * const kKeyDown[] = {"NUM 7", "Q", "F", "NUM -"};
    const int f = fam >= 0 && fam < 3 ? fam : 0, p = std::max(0, std::min(3, o.preset)), k = std::max(0, std::min(3, o.keys)), c = std::max(0, std::min(2, o.clutch));
    // Beside the gear on the speedometer, not a bar of its own, and only a controller's: a key's "7" there reads as a number.
    (void)c; (void)k; (void)kClutch; (void)kKeyUp; (void)kKeyDown;
    if (pad) ui::hudShift(kDown[f][p], kUp[f][p]);
}
// The same bar for anything that flies: a title and the buttons, on a controller the controller's (noclip.cpp, freecam.cpp).
void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v) { ui::hudRow(title, v); }
}  // namespace nocat::gearhint
