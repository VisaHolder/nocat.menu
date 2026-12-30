#ifndef NOCAT_SKYBASE_SPOTS
#define NOCAT_SKYBASE_SPOTS
// The skybase: its places, by name, for whoever hangs a prompt on one. Included by ported_skybase.cpp after the room.
// room: where you stand there, in the room's own measure (what toRoom() gives); yaw: where you look then, 0 to the view, 90 to the left, -90 to the right.
struct Spot {
    Vector3 room;
    float yaw;
    Vector3 position() const { return toWorld(room); }   // in the world, at your middle
    float heading() const { return facing(yaw); }        // as SET_ENTITY_HEADING takes it
    bool here(const Vector3& r, float reach = 0.85f) const { return std::hypot(r.x - room.x, r.y - room.y) < reach && std::fabs(r.z - room.z) < 1.2f; }  // r in the room's measure
};
Spot spotLocker() { return {v3(-kHalfX + 1.15f, kLockerY + 0.12f, 1.02f), 90.f}; }
Spot spotAmmo() { return {v3(-kHalfX + 1.25f, kAmmoY - 0.10f, 1.02f), 90.f}; }
Spot spotChutes() { return {v3(kRackX - 1.1f, kRackY, 1.02f), -90.f}; }
Spot spotWeapons() { return {v3(-kShopX, kCounterY + 1.0f, 1.02f), 180.f}; }
Spot spotClothes() { return {v3(kShopX, kCounterY + 1.0f, 1.02f), 180.f}; }
// What a place is, in small letters above it, from a few steps away; gone when you stand there and the button is shown, or with the menu open.
void captions(const Vector3& r) {
    if (ui::hidden() || ui::isOpen()) return;
    static const struct { const char* text; Vector3 at; } k[] = {{"Storage Locker", {-11.7f, kLockerY, 2.25f}}, {"Ammo", {-11.7f, kAmmoY, 1.68f}}, {"Parachutes", {11.6f, kRackY, 1.95f}}};
    for (const auto& c : k) {
        const float d = std::hypot(r.x - c.at.x, r.y - c.at.y);
        float x, y;
        if (d < 1.9f || d > 9.f || !game::worldToScreen(toWorld(c.at), &x, &y) || x < 0.02f || x > 0.98f || y < 0.02f || y > 0.98f) continue;
        const float a = std::clamp((9.f - d) / 1.5f, 0.f, 1.f) * std::clamp((d - 1.9f) / 0.4f, 0.f, 1.f), k = big();
        const std::string s = i18n::tr(c.text);
        tell(1, s, x, y, 22.f * k, fade(0xF2F2F0FFu, a), 1);
    }
}
#endif
