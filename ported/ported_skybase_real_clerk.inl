// The skybase: whoever works in the two stores, as in the city: the store's own place and scenario behind the counter (with its idles), eyes on you when you
// are near, a word when you come up to them. Included by ported_skybase_shop.inl after calm(). The two calls take the script's own structs, laid out as its setup has them.
constexpr uint32_t kCounterScenario = 0x42F05C9Bu, kClerkGreets = 1963075637u;  // "Stand Counter Shopkeeper"; what the story's people say to you first
void clerkWorks(const Ped& p) {  // back to the counter
    if (!game::nativeOk(0xEDD6EAB0ADB4ABC9ull)) { TASK::TASK_STAND_STILL(p, -1); return; }
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, kCounterScenario, -1, TRUE, 0, facing(kClerkYaw), FALSE);
}
void clerkLooks(const Ped& p, int ms) {  // head and eyes to you; the body goes on with what it does
    constexpr uint64_t k = 0xCBD44B3A990614BBull;
    if (!game::nativeOk(k)) return;
    struct alignas(16) Look { Vector3 off{}; Entity who{}; int32_t v[21]; } l;
    static_assert(offsetof(Look, v) == 0x20);
    const int32_t v[21] = {21030, 4096 | 32, 0, ms, 2, 1, 1, 1, 0, 3, 2, 2, 3, 0, 0, 3, 2, 3, 3, 0, 0};
    memcpy(l.v, v, sizeof(v));
    l.who = game::me();
    vh::invoke<void>(k, p, &l);
}
bool clerkSays(const Ped& p, uint32_t line) {
    constexpr uint64_t k = 0xD72BDB9D71FB0122ull;
    if (!game::nativeOk(k) || yes(AUDIO::IS_ANY_SPEECH_PLAYING(p)) || yes(AUDIO::IS_ANY_SPEECH_PLAYING(game::me()))) return false;
    alignas(16) static uint8_t s_say[0x60];  // it stays: nobody says when the game is done with it
    memset(s_say, 0, sizeof(s_say));
    const auto put = [](int at, auto v) { memcpy(s_say + at, &v, sizeof(v)); };
    put(0x10, line), put(0x18, int32_t(-1)), put(0x1C, int32_t(-1478936411)), put(0x24, int32_t(4)), put(0x28, int32_t(2));  // the request begins 8 bytes into it
    put(0x40, int32_t(2)), put(0x44, uint8_t(1)), put(0x45, uint8_t(1)), put(0x46, uint8_t(1));
    return yes(vh::invoke<BOOL>(k, p, s_say));
}
bool clerkGreets(const Ped& p, int store, int at) {  // what was heard in the real stores as somebody walked in; not every voice has every line: the next one, until one is heard
    constexpr uint32_t kHeard[2][4] = {{0x816ACEDFu, 0x0965E33Eu, 0x51D73141u, kClerkGreets}, {0x816ACEDFu, kClerkGreets, 0x51D73141u, 0x0965E33Eu}};
    if (at < 4) clerkSays(p, kHeard[store == 1][at]);
    return at < 4;
}
