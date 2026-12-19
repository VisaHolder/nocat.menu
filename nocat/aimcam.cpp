// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// What the Aimbot needs from the game: where body parts are, your aim button and sticks, and turning the camera.
#include "main.h"
#include "natives.h"
#include "core.h"
#include "engine.h"
#include "kerosene.h"
#include <algorithm>
#include <cmath>
namespace nocat {
namespace {
Entity E(const engine::Handle& h) { Entity e; e.a = h.a; e.b = h.b; return e; }
float units() {  // camera natives in degrees or radians: told by the size of what they return
    static bool degrees = false;
    if (!degrees) { const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2); if (std::fabs(r.z) > 6.5f || std::fabs(r.x) > 3.3f) degrees = true; }
    return degrees ? 0.01745329252f : 1.f;
}
}  // namespace
bool aiming() { return (PLAYER::IS_PLAYER_FREE_AIMING(game::player()) & 0xFF) != 0; }  // only the low byte of the answer counts
float cameraPitch() { return CAM::GET_GAMEPLAY_CAM_ROT(2).x * units(); }
float cameraHeading() { return CAM::GET_GAMEPLAY_CAM_ROT(2).z * units(); }
void lookAt(float heading, float pitch) {  // radians, in the world
    vh::invoke<void>(0xE18B647351886512ull, heading, pitch, 1.0f, TRUE);  // CAMERA::_CAM_SET_GAMEPLAY_HEADING_AND_PITCH
}
engine::Vec3 velocity(const engine::Handle& h) { const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, E(h), FALSE); return {v.x, v.y, v.z}; }
// Jason or Lucia, whoever you are now: shooting the other one ends the game's day.
bool lead(const engine::Handle& h) {
    const Entity e = E(h);
    if (e == game::me() || e == game::basePed()) return true;
    const Entity who = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(e);
    if (!who.valid()) return false;
    const uint32_t name = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(who));
    return name == util::joaat("player_jason") || name == util::joaat("player_lucia");
}
// Really there: people far away exist without a body yet, and the game breaks when asked for their head or given damage.
bool loaded(const engine::Handle& h) {
    const Entity e = E(h);
    return (ENTITY::DOES_ENTITY_HAVE_DRAWABLE(e) & 0xFF) && (ENTITY::DOES_ENTITY_HAVE_PHYSICS(e) & 0xFF);
}
// A body part's place, by the joaat of its bone's name (skel_head). False when the game has no such bone on them (an animal, or not streamed in): use the ped's middle.
bool bone(const engine::Handle& h, int tag, const engine::Vec3& origin, engine::Vec3* out) {
    const Vector3 p = PED::GET_PED_BONE_COORDS(E(h), tag, Vector3{});
    const float d = std::sqrt((p.x - origin.x) * (p.x - origin.x) + (p.y - origin.y) * (p.y - origin.y) + (p.z - origin.z) * (p.z - origin.z));
    if (!std::isfinite(d) || d < 0.005f || d > 2.2f) return false;
    *out = {p.x, p.y, p.z};
    return true;
}
void line(float x0, float y0, float x1, float y1, float pixels, uint32_t colour) {
    ui::noteDrew();
    drawLine(x0, y0, x1, y1, pixels / 1080.f, colour);
}
// The game's own time for this frame (slow motion slows people and bullets alike). wall: what the clock says, used when the game's answer can't be right.
float frameTime(float wall) {
    const float t = MISC::GET_FRAME_TIME();
    return std::isfinite(t) && t > 0.0005f && t <= 0.25f && t <= wall * 1.5f + 0.01f ? t : wall;
}
// How hard you're moving the camera yourself, 0 to 1: the right stick, or what the game makes of the mouse.
float lookInput() {
    float most = 0;
    util::Pad p{};
    if (ui::padReading(&p)) most = std::hypot(float(p.rx), float(p.ry)) / 32767.f;
    static const uint32_t kLook[] = {util::joaat("INPUT_LOOK_LR"), util::joaat("INPUT_LOOK_UD")};
    for (uint32_t c : kLook) { const float v = std::fabs(PAD::GET_CONTROL_NORMAL(0, c)); if (std::isfinite(v) && v <= 1.01f) most = std::max(most, v); }
    return std::clamp((most - 0.15f) / 0.6f, 0.f, 1.f);
}
void pullTrigger() { PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, util::joaat("INPUT_ATTACK"), 1.f); }
// Aim Key: the choice on the menu (1 Left Alt and so on, in kAimKeys' order in aimbot_patch.py).
bool keyHeld(int choice) {
    static const int kKeys[] = {0, VK_LMENU, VK_LSHIFT, VK_CAPITAL, 'X', 'C', 'V', VK_XBUTTON1, VK_XBUTTON2};
    static const int kPads[] = {0x0100, 0x0200, 0x0040, 0x0080};  // LB, RB, left and right stick pressed
    if (choice >= 1 && choice < 9) {
        DWORD pid = 0;
        const HWND w = GetForegroundWindow();
        if (w) GetWindowThreadProcessId(w, &pid);
        return pid == GetCurrentProcessId() && (GetAsyncKeyState(kKeys[choice]) & 0x8000);
    }
    util::Pad p{};
    return choice >= 9 && choice < 13 && ui::padReading(&p) && (p.buttons & kPads[choice - 9]);
}
// The usual bullet speed of the weapon's kind, for one that isn't in the catalogue.
float kindSpeed(uint32_t weapon) {
    const uint32_t g = WEAPON::GET_WEAPONTYPE_GROUP(weapon);
    static const struct { uint32_t group; float speed; } kKinds[] = {
        {util::joaat("GROUP_PISTOL"), 370.f}, {util::joaat("GROUP_SMG"), 400.f}, {util::joaat("GROUP_RIFLE"), 720.f}, {util::joaat("GROUP_MG"), 810.f},
        {util::joaat("GROUP_SHOTGUN"), 200.f}, {util::joaat("GROUP_SNIPER"), 860.f}, {util::joaat("GROUP_HEAVY"), 510.f}};
    for (const auto& k : kKinds) if (k.group == g) return k.speed;
    return 700.f;
}
}  // namespace nocat
