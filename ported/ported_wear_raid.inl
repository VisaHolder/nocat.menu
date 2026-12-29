// ======== No Police in Hideouts (pengvin-no-raid-cops, ShaneMain, 38653da, MIT) ========
// In a hideout: the game's own area check says so and one of its hideout scripts runs. Until 10 s after you left, the most stars you can have is 0 and
// crimes don't count. The cap found before comes back, unless somebody else set another one meanwhile.
// With this menu's own rows: Never Wanted, a game mode or a mission that already holds the cap at 0 is left alone, and Lock Wanted Level wins.
bool g_raid = false;
bool g_raidArmed = false;
int g_raidSaved = 5;
bool g_raidMax = false;  // the cap found was Max Wanted Level's own
bool g_raidIn = false;
double g_raidLast = -100, g_raidScan = 0, g_raidMaxAt = 0;

constexpr uint32_t kCompounds[] = {
#include "ported_wear_hideouts.inc"
};
constexpr uint64_t kInCompound = 0x9F09554B2B2A8CCDull, kNoCrime = 0xC6E004E4798B2EC7ull, kThreadsFirst = 0x232797B2C6C7D147ull, kThreadsNext = 0x817C8283C31C04E9ull, kThreadName = 0xCA4D7C2F8DB34762ull;
bool raidReady() {
    if (!base()) return false;
    for (const uint64_t id : {kInCompound, kNoCrime, kThreadsFirst, kThreadsNext, kThreadName}) if (!game::nativeOk(id)) return util::log("No Police in Hideouts: off, native 0x%016llX is missing", (unsigned long long)id), false;
    return true;
}
bool hideoutScript() {
    vh::invoke<void>(kThreadsFirst);
    int named = 0;
    for (int i = 0; i < 1024; ++i) {
        const int id = vh::invoke<int>(kThreadsNext);
        if (!id) break;
        const uint32_t name = uint32_t(vh::invoke<Hash>(kThreadName, id));
        named += name != 0;
        if (std::find(std::begin(kCompounds), std::end(kCompounds), name) != std::end(kCompounds)) return true;
    }
    return !named;  // no script has a name from here: the area check alone decides
}
bool inHideout() {
    return yes(vh::invoke<BOOL>(kInCompound)) && hideoutScript();
}
bool lockedStars() { return rowOn("Wanted Level", "Lock Wanted Level"); }
void raidBack(const char* why, bool keepCap = false) {
    if (!g_raidArmed) return;
    g_raidArmed = g_raidIn = false;
    g_raidLast = -100;
    const Ped me = game::me();
    const bool never = player::state().neverWanted;
    if (!keepCap && me.valid() && game::exists(me)) vh::invoke<void>(kNoCrime, me, never || *ported::quiet() ? TRUE : FALSE);
    // Only our own 0 is undone. Max Wanted Level lowers the game's 5 again by itself while it's on.
    if (!keepCap && !never && PLAYER::GET_MAX_WANTED_LEVEL() == 0) PLAYER::SET_MAX_WANTED_LEVEL(g_raidMax ? 5 : std::clamp(g_raidSaved, 1, 6));
    util::log("No Police in Hideouts: the police are back (%s), at most %d stars", why, int(PLAYER::GET_MAX_WANTED_LEVEL()));
}
void raidTick(double now, const Ped& me, bool there) {
    if (!g_raid) { if (g_raidArmed) raidBack("switched off"); return; }
    if (!there) return;  // a loading screen: nothing to hold, and the cap goes back when you're there again
    if (nocat::modes::current()) return raidBack("a game mode runs", true);  // it holds the cap itself and puts it back
    if (player::state().neverWanted) return raidBack("Never Wanted is on", true);
    if (lockedStars()) return raidBack("your stars are locked");
    const bool playing = yes(PLAYER::IS_PLAYER_PLAYING(PLAYER::GET_PLAYER_INDEX()));
    if (now >= g_raidScan || now < g_raidScan - 5) {
        g_raidScan = now + 0.25;
        g_raidIn = playing && inHideout();
        if (g_raidIn) {
            g_raidLast = now;
            const int cap = PLAYER::GET_MAX_WANTED_LEVEL();
            if (!g_raidArmed && cap > 0 && PLAYER::GET_PLAYER_WANTED_LEVEL(me) == 0) {
                const ui::Item* most = rowOf("Wanted Level", "Max Stars");
                g_raidArmed = true;
                g_raidSaved = cap;
                g_raidMax = rowOn("Wanted Level", "Max Wanted Level") && most && most->i && *most->i == cap;
                g_raidMaxAt = 0;
                util::log("No Police in Hideouts: in a hideout, no stars (at most %d before)", cap);
            }
        }
    }
    if (!g_raidArmed) return;
    if (!playing) return raidBack("wasted or busted");
    if (!g_raidIn && now - g_raidLast > 10) return raidBack("you left the hideout");
    vh::invoke<void>(kNoCrime, me, TRUE);
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
    if (now >= g_raidMaxAt) { g_raidMaxAt = now + 0.5; PLAYER::SET_MAX_WANTED_LEVEL(0); }
}
