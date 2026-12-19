// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The manual gearbox tells you its buttons: a small bar at the bottom while you drive in manual (Vehicle > Drivetrain & Sound).
#include "kerosene.h"
#include "drivetrain.h"
#include <string>
#include <vector>
namespace vehicles { bool drivetrainSupported(uint64_t model); }
namespace nocat::gearhint {
int g_mode = 1;  // 0 off, 1 always in manual, 2 the first 20 seconds
int* mode() { return &g_mode; }
bool g_pad = false;
bool driving() {  // at the wheel of something with gears: not a helicopter, plane or boat
    if (!game::driverSeat()) return false;
    static Vehicle s_v;
    static bool s_is = false;
    const Vehicle v = game::vehicle();
    if (!(v == s_v)) { s_v = v; s_is = game::exists(v) && vehicles::drivetrainSupported(game::modelOf(v)); }
    return s_is;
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
    util::notify(o.mode ? "Automatic" : "Manual");
}
void draw(double now) {
    tick(now);
    static double s_since = -1.0;
    const auto& o = drive::settings;
    if (!g_mode || !o.enabled || o.mode != 0 || ui::isOpen() || ui::hidden() || !driving()) { if (!o.enabled || o.mode != 0 || !driving()) s_since = -1.0; return; }
    if (s_since < 0.0) s_since = now;
    if (g_mode == 2 && now - s_since > 20.0) return;
    const bool pad = g_pad && o.preset > 0;
    const int fam = util::padFamily();
    static const char* const kUp[3][4] = {{"", "RB", "D-PAD UP", "B"}, {"", "R1", "UP", "CIRCLE"}, {"", "R", "UP", "A"}};
    static const char* const kDown[3][4] = {{"", "LB", "D-PAD DOWN", "X"}, {"", "L1", "DOWN", "SQUARE"}, {"", "L", "DOWN", "Y"}};
    static const char* const kClutch[3][3] = {{"", "LB", "RB"}, {"", "L1", "R1"}, {"", "L", "R"}};
    static const char* const kKeyUp[] = {"NUM 9", "E", "R", "NUM +"}, * const kKeyDown[] = {"NUM 7", "Q", "F", "NUM -"};
    const int f = fam >= 0 && fam < 3 ? fam : 0, p = std::max(0, std::min(3, o.preset)), k = std::max(0, std::min(3, o.keys)), c = std::max(0, std::min(2, o.clutch));
    std::vector<std::pair<std::string, const char*>> v;
    v.push_back({pad ? kUp[f][p] : kKeyUp[k], "gear up"});
    v.push_back({pad ? kDown[f][p] : kKeyDown[k], "gear down"});
    if (o.manualClutch) v.push_back({pad && c ? kClutch[f][c] : "LEFT SHIFT", "hold for clutch"});
    if (pad) v.push_back({std::string(kDown[f][3]) + " + " + kUp[f][3], "hold for automatic"});
    else { v.push_back({"N", "neutral"}); v.push_back({"NUM /", "automatic"}); }
    const float size = 0.0175f, a = std::max(0.5f, ui::winAspect()), letter = size * 0.56f / a, gap = 0.012f / a;
    float w = gap;
    for (const auto& it : v) w += float(it.first.size()) * letter + gap * 1.2f + float(std::string(it.second).size()) * letter * 0.92f + gap * 1.6f;
    const float h = 0.036f, y = 0.945f;
    float x = 0.5f - w * 0.5f;
    ui::rect(x, y, w, h, 0x0A0A0DE6);
    ui::rect(x, y, w, 0.0022f, 0xFF2D85FF);
    x += gap;
    for (const auto& it : v) {
        const float kw = float(it.first.size()) * letter + gap * 0.8f;
        ui::rect(x, y + 0.0065f, kw, h - 0.013f, 0xFFFFFFFF);
        ui::text(it.first, x + kw * 0.5f, y + h * 0.5f, size, 0x111111FF, 1);
        x += kw + gap * 0.5f;
        ui::text(it.second, x, y + h * 0.5f, size, 0xFFFFFFFF, 0);
        x += float(std::string(it.second).size()) * letter * 0.92f + gap * 1.5f;
    }
}
}  // namespace nocat::gearhint
