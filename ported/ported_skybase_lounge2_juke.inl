// The skybase: the jukebox. It plays the game's own radio stations through your character's own radio (radio.cpp tells how that works), quieter the further you
// go from it, and only in the room. The prompt says which station. Radio Anywhere pauses meanwhile and goes on afterwards.
// How a station's name is read is from gta6-radio-wheel, qub3d2, 4e69d6d (MIT): licenses/ported/radio.txt.
constexpr uint64_t kRadioAsk = 0x334FA1E99A0A0520ull, kRadioIsOn = 0x2D6C7D8A73506B74ull, kRadioStation = 0x383462BD52AD0E50ull, kRadioVolume = 0x3ABE57D595F9AD3Full, kRadioCount = 0xAF1FE2180E9DF134ull, kRadioAt = 0xFB9357464D7135EAull;
constexpr uint32_t kRadioOff = 0x077E9145u, kRadioPods = 0x48548C26u;
struct Juke { bool on = false, paused = false; Ped p{}; uint32_t station = 0; double next = 0, since = 0; float volume = -1; int asks = 0; bool said = false; } g_juke;
uint32_t g_jukeLast = 0;  // the one it had, for the next time
struct RadioAsk {
    uint64_t unused = 0;
    int32_t rank = 0;
    uint32_t station = 0, mix = 0, genre = 0, list = 0;
    int32_t on = 1, on2 = 1, fadeIn = -1, fadeOut = -1;
    uint8_t flags[6] = {1, 0, 0, 1, 1, 1}, rest[14] = {};
};
static_assert(sizeof(RadioAsk) == 0x40 && offsetof(RadioAsk, on) == 0x1C && offsetof(RadioAsk, flags) == 0x2C);
bool radioAsk(const Ped& p, int rank, uint32_t station, bool on) {
    if (!game::exists(p) || !game::nativeOk(kRadioAsk)) return false;
    alignas(16) RadioAsk a;
    a.rank = rank, a.station = station, a.on = a.on2 = on ? 1 : 2;
    return yes(vh::invoke<BOOL>(kRadioAsk, p, &a));
}
std::vector<uint32_t> radioStations() {
    std::vector<uint32_t> s;
    if (!game::nativeOk(kRadioCount) || !game::nativeOk(kRadioAt)) return s;
    const int n = std::clamp(vh::invoke<int>(kRadioCount), 0, 100);
    for (int i = 0; i < n; ++i) if (const uint32_t h = vh::invoke<uint32_t>(kRadioAt, i); h && h != kRadioOff && h != kRadioPods) s.push_back(h);
    return s;
}
bool jukeRead(uint32_t hash, char* out, size_t n) {
    out[0] = 0;
    if (uint32_t(getGameVersion()) != KEROSENE_GAME_BUILD) return false;
    const uintptr_t base = uintptr_t(getGameBase());
    static const uint8_t is[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x35};
    NC_TRY {
        if (!base || memcmp(reinterpret_cast<const void*>(base + 0xC3F5D0), is, sizeof is)) return false;
        uint64_t table = 0x000003C4DB982272ull, copy = table;
        void* src = reinterpret_cast<void* (*)(uint64_t*, uint32_t, uint64_t*)>(base + 0xC3F5D0)(&copy, hash, &table);
        if (!src) return false;
        alignas(16) uint8_t result[0x20] = {};
        if (!reinterpret_cast<bool (*)(void*, uint8_t, void*)>((*reinterpret_cast<void***>(src))[1])(src, 0, result)) return false;
        const char* t = *reinterpret_cast<const char**>(result + 0x18);
        if (!t) return false;
        size_t i = 0;
        for (; i + 1 < n && t[i]; ++i) out[i] = uint8_t(t[i]) < 0x20 ? ' ' : t[i];
        out[i] = 0;
        return i > 0;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
    return false;
}
std::string radioName(uint32_t hash) {
    static std::map<uint32_t, std::string> s_names;
    std::string& n = s_names[hash];
    char b[128];
    if (n.empty() && jukeRead(hash, b, sizeof b) && !strchr(b, '~')) n = b;
    if (!n.empty()) return n;
    const std::vector<uint32_t> all = radioStations();
    return util::fmt("%s %d", i18n::tr("Station").c_str(), int(std::find(all.begin(), all.end(), hash) - all.begin()) + 1);
}
bool anywhereOn() {  // Radio Anywhere's own switch
    const int m = page("Radio, Plate & Magnet");
    if (m >= 0) for (const ui::Item& i : ui::get(m).items) if (i.b && (i.key == "Radio Anywhere" || i.label == "Radio Anywhere")) return *i.b;
    return false;
}
void jukeOn() {
    const std::vector<uint32_t> all = radioStations();
    if (all.empty() || !game::nativeOk(kRadioAsk)) return util::notify("The radio isn't there right now");
    if (anywhereOn()) nocat::radio::set(false), g_juke.paused = true;
    g_juke.p = game::me(), g_juke.on = true, g_juke.since = util::now(), g_juke.next = 0, g_juke.volume = -1, g_juke.asks = 0, g_juke.said = false;
    g_juke.station = std::find(all.begin(), all.end(), g_jukeLast) != all.end() ? g_jukeLast : all[size_t(GetTickCount64() / 16) % all.size()];
}
void jukeOff() {
    if (!g_juke.on) return;
    if (game::exists(g_juke.p)) {
        radioAsk(g_juke.p, 0, g_juke.station, false);  // off, at the lowest rank: what the game wants counts again
        if (game::nativeOk(kRadioVolume)) vh::invoke<BOOL>(kRadioVolume, g_juke.p, 1.f, TRUE);
    }
    const bool back = g_juke.paused;
    g_jukeLast = g_juke.station;
    g_juke = Juke{};
    if (back && !g_unloaded && anywhereOn()) nocat::radio::set(true);
}
void jukeStep(int way) {
    const std::vector<uint32_t> all = radioStations();
    if (all.empty()) return;
    const int n = int(all.size()), at = int(std::find(all.begin(), all.end(), g_juke.station) - all.begin());
    g_juke.station = all[size_t(at >= n ? 0 : (at + way + n) % n)];
    g_juke.next = 0, g_juke.asks = 0, g_juke.since = util::now(), g_juke.said = false;
}
void jukeTick(double now, const Vector3& you) {
    Juke& j = g_juke;
    if (!j.on) return;
    if (!(j.p == game::me())) return jukeOff();
    const float to = std::clamp(1.08f - 0.055f * std::hypot(you.x - kPlaces[kAtJuke].x, you.y - kPlaces[kAtJuke].y, 2.f * (you.z - 1.f - kPlaces[kAtJuke].z)), 0.30f, 1.f);
    if (std::fabs(to - j.volume) > 0.03f && game::nativeOk(kRadioVolume)) vh::invoke<BOOL>(kRadioVolume, j.p, to, TRUE), j.volume = to;
    if (now < j.next) return;
    j.next = now + 0.6;
    if (yes(vh::invoke<BOOL>(kRadioIsOn, j.p, TRUE)) && vh::invoke<uint32_t>(kRadioStation, j.p) == j.station) {
        if (!std::exchange(j.said, true)) util::log("skybase: the jukebox plays %08X after %.1f s, asked %d times", j.station, now - j.since, j.asks);
        return;
    }
    if (++j.asks < 40) radioAsk(j.p, 20, j.station, true), j.volume = -1;
    else if (j.asks == 40) util::log("skybase: the jukebox got no sound"), util::notify("The game doesn't play the radio right now"), jukeOff();
}
std::string jukeLine() { return g_juke.on ? radioName(g_juke.station) + ": " + i18n::tr("turn it off") : i18n::tr("Turn on the jukebox"); }
void jukeHere() {  // you stand at it: left and right go through the stations. After spotTick(), which has the button
    if (!g_juke.on || ui::isOpen()) return;
    pads::nocatWorldPad(0x4000u | 0x000Cu), pads::blockKey(VK_LEFT), pads::blockKey(VK_RIGHT);
    const int went = ui::padBitsNow() & ~ui::padBitsPrev();
    const int by = int((went & 8) || ui::keyPressed(VK_RIGHT)) - int((went & 4) || ui::keyPressed(VK_LEFT));
    if (by && !ui::textInputActive()) jukeStep(by);
    if (!ui::hidden()) hints({{4, "Left", "Station before"}, {8, "Right", "Next station"}}, 0.955f, 20.f * big());
}
bool jukeOnNow() { return g_juke.on; }
