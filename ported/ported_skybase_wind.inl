// The skybase: no wind inside. High up the game blows by height alone, whatever the weather, and it asks no wall about it; so hair and clothes flew in the
// room. Included by ported_skybase.cpp after inRoom(). Two hooks: windTick(now) in step(), windBack() in clean().
//
// One switch of the game (build 1.0.2.1) is on while you are inside: it reads it each frame and never sets it. On, base wind and height wind are 0; a gust takes
// its way from the base wind when it begins, so new ones are 0 too, and one that blew already ends by itself. Off again, all of it comes back by itself.
// Left over is the wind that belongs to a region of the map, which the switch does not reach: 0.2 m/s at your head inside, against 11 on the roof (measured in
// one weather). What the winds are multiplied by (0x9FEFFD0) can't be held: the weather writes it anew each frame. SET_WIND_SPEED can't do it either: the game takes the
// larger of its number and the weather's, so 0 changes nothing. Blasts still push.
// Inside is the hall and its shops; on the roof it blows. On another build, or when the game's code there reads differently, nothing is done.
constexpr uint64_t kWindStill = 0x9FEFFB3;
struct Calm { bool on = false, bad = false; };
Calm g_calm;
bool windKnown() {  // the place where the game reads it is what it was
    if (uint32_t(getGameVersion()) != 1794606036u) return false;
    const uint64_t base = uint64_t(getGameBase());
    static const uint8_t is[] = {0x80, 0x3D, 0x13, 0x1B, 0xB8, 0x04, 0x00};
    bool ok = false;
    NC_TRY { ok = base && !std::memcmp(reinterpret_cast<const void*>(base + 0x546E499), is, sizeof is); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}
bool windHold(bool calm) {
    bool ok = false;
    NC_TRY { *reinterpret_cast<volatile uint8_t*>(uint64_t(getGameBase()) + kWindStill) = calm ? 1 : 0; ok = true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}
void windBack() {
    if (!std::exchange(g_calm.on, false)) return;
    windHold(false);
    util::log("skybase: the wind is the game's again");
}
bool sheltered() {
    const Ped me = game::me();
    if (!g_on || g_fly.on || friends() || !game::exists(me) || !alive(me)) return false;
    const Vector3 at = game::coords(me);
    if (!nearBy(at)) return false;
    const Vector3 r = toRoom(at);
    return inHall(r) || inShops(r);
}
void windTick(double) {
    if (g_calm.bad || !sheltered()) return windBack();
    if (!g_calm.on && !windKnown()) { g_calm.bad = true; return util::log("skybase: the wind can't be stilled on this build of the game"); }
    const bool first = !std::exchange(g_calm.on, true);
    if (!windHold(true)) { g_calm.on = false, g_calm.bad = true; return util::log("skybase: the wind can't be reached"); }
    if (first) util::log("skybase: no wind inside");
}
