// The skybase: the shells, shelves and signs of the two stores are only known to the game near a store of that kind. So while the screen is black the game
// is made to look at one of each for a moment, and that store's interior is held in memory as the story's scripts hold one; with it the game keeps knowing
// its parts. Let go when the room goes. Included by ported_skybase_room.inl.
struct StoreType { const char* prefix; const char* shell; Vector3 at; int held = 0; double took = -1; };
// The floating hall is made of the pieces of the real one, and those too are only known while that one is held.
constexpr int kTypes = kRealHall ? 2 : kOwn ? 7 : 3;
StoreType g_types[7] = {{"ds11_gun_1", "ds11_gun_1_gfa_retail_1_shl", {-1178.65f, -1194.70f, 3.07f}}, {"int_clt_3", "int_clt_3_gfa_retail_shl", {-761.65f, -284.62f, 3.12f}}, {"bk04_", "bk04_sky1b_garage_shell", {-5.09f, -937.01f, 165.0f}},
    {"int_grg_4", "int_grg_4_floor_high_end_01", {961.14f, 649.32f, 3.0f}}, {"int_hng_2", "int_hng_2_gfa_floor_01", {-1628.70f, 3502.10f, 31.5f}}, {"sn35_mod2b", "sn35_mod2b_main_ceiling", {-868.f, 975.f, 3.5f}}, {"bk04_apt1", "bk04_apt1b_stairs_02", {-2.52f, -936.5f, 191.5f}}};
int g_typeAt = kTypes;      // the one looked at; kTypes: done
double g_typeSince = 0;
bool g_typeLook = false;
int typeOf(const char* name) { if (kTypes > 6 && !strncmp(name, "bk04_apt1", 9)) return 6; if (!strcmp(name, "ds11_storefront")) return 0; if (kTypes > 2 && (!strncmp(name, "bk_04_", 6) || !strncmp(name, "visdev_bk04", 11))) return 2; for (int i = 0; i < kTypes; ++i) if (!strncmp(name, g_types[i].prefix, strlen(g_types[i].prefix))) return i; return -1; }
void typesLook(int i) {
    g_typeAt = i, g_typeSince = util::now();
    if (i < kTypes) STREAMING::SET_FOCUS_POS_AND_VEL(g_types[i].at, Vector3{}), g_typeLook = true;
    else if (std::exchange(g_typeLook, false)) STREAMING::CLEAR_FOCUS();
}
void typesPin() {  // all of them at once: they load beside each other while the game looks at one after the other
    if (kOwn) for (int i = 0; i < kTypes; ++i) if (StoreType& t = g_types[i]; !t.held) if (const int id = INTERIOR::GET_INTERIOR_AT_COORDS(t.at); id && yes(INTERIOR::IS_VALID_INTERIOR(id))) INTERIOR::PIN_INTERIOR_IN_MEMORY(id), t.held = id;
}
bool (*g_stayLamps)() = nullptr;  // ported_skybase_stays.inl: the lamps of the base you are not in
bool g_typesKeep = false;  // the skybase stays in the sky: what its outside is made of has to stay known (ported_skybase_stays.inl)
void typesGone() {
    typesLook(kTypes);
    for (StoreType& t : g_types) {
        if (g_typesKeep && kOwn && &t - g_types >= 4) { t.took = -1; continue; }  // int_hng_2, sn35_mod2b, bk04_apt1
        if (const int id = std::exchange(t.held, 0)) INTERIOR::UNPIN_INTERIOR(id); t.took = -1; }
}
void typesFree() { if (std::exchange(g_typesKeep, false)) typesGone(); }
bool typesDone() { return g_typeAt >= kTypes; }
void typesTick() {  // worker fiber, behind the black
    if (typesDone()) return;
    StoreType& t = g_types[g_typeAt];
    const double took = util::now() - g_typeSince;
    const bool known = game::modelValid(util::modelKey(t.shell));
    if (!t.held) if (const int id = INTERIOR::GET_INTERIOR_AT_COORDS(t.at); id && yes(INTERIOR::IS_VALID_INTERIOR(id))) INTERIOR::PIN_INTERIOR_IN_MEMORY(id), t.held = id;
    if (known && t.took < 0) t.took = took;
    if ((!t.held && took < (g_typeAt == 2 || g_typeAt == 6 ? 8.0 : 3.0)) || (!known && took < (kRealHall ? 0.35 : 6.0))) return;  // held it becomes known by itself, a moment later
    util::log("skybase: %s: its parts %s after %.2f s, its interior %d %s", t.prefix, known ? "known" : "NOT known", took, t.held, t.held ? "held" : "not there");
    typesLook(g_typeAt + 1);
}
