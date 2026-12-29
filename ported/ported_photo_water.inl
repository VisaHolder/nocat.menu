// Names for rivers, lakes and bays. #included by ported_photo.cpp, which names where they come from.
namespace water {
struct Shape { uint32_t code; int points; const char* name; };
#include "ported_photo_waters.inc"
bool g_on = false;
std::string g_line;
double g_until = 0;
const Shape* at(float x, float y) {  // the game's own map outlines; they reach onto land, so only for someone in or on the water
    const int16_t(*p)[2] = kPoints;
    for (const Shape& s : kShapes) {
        bool in = false;
        for (int i = 0, j = s.points - 1; i < s.points; j = i++) {
            const float ax = p[i][0], ay = p[i][1], bx = p[j][0], by = p[j][1];
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) in = !in;
        }
        if (in) return &s;
        p += s.points;
    }
    return nullptr;
}
const Shape* of(const Ped& me, double now) {  // swimming or in a boat
    static bool s_wet = false;  // a boat is out of the water for a moment on each wave
    static double s_wetAt = 0;
    Entity what = me;
    bool boat = false;
    if (yes(PED::IS_PED_SITTING_IN_ANY_VEHICLE(me))) {
        what = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
        boat = what.valid() && yes(vh::invoke<BOOL>(0xA48BC4EA86630383ull, vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, what)));  // the whole 64-bit model
        if (!boat) { s_wet = false; return nullptr; }
    } else if (!yes(PED::IS_PED_SWIMMING(me))) { s_wet = false; return nullptr; }
    if (yes(ENTITY::IS_ENTITY_IN_WATER(what))) { s_wet = true; s_wetAt = now; }
    else if (!boat || !s_wet || now - s_wetAt >= 4.0) { s_wet = false; return nullptr; }
    const Vector3 p = game::coords(me);
    return at(p.x, p.y);
}
void text(const std::string& s, float y, float size, uint32_t rgb, float alpha) {
    const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
    if (s.empty() || !a) return;
    ui::text(s, 0.985f + size * 0.05f, y + size * 0.07f, size, a * 7 / 10, 2);
    ui::text(s, 0.985f, y, size, rgb | a, 2);
}
void tick(const Ped& me, double now) {
    static double s_next = 0;
    static const Shape* s_shown = nullptr;
    if (!g_on) { s_shown = nullptr; g_line.clear(); return; }
    if (now >= s_next) {
        s_next = now + 0.25;
        const Shape* w = of(me, now);
        if (w && w != s_shown) { g_line = w->name; g_until = now + 6.0; }
        if (!w && s_shown) g_until = std::min(g_until, now + 1.0);
        s_shown = w;
    }
    if (s_shown && yes(PAD::IS_CONTROL_JUST_PRESSED(0, 0xCF8A4ECAu))) g_until = now + 6.0;  // INPUT_REVEAL_HUD: d-pad down, or its key
    const float a = float(std::clamp(g_until - now, 0.0, 1.0));
    if (a <= 0.f || g_line.empty() || ui::hidden()) return;
    if (yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, TRUE)) || yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE))) return;  // the phone is in that corner
    text(g_line, 0.832f, 0.030f, 0xBFE3FF00u, a);  // above the street's three lines
}
}  // namespace water
