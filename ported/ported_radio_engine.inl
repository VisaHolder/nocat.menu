// The game side of the radio wheel: the radio you hear, its stations and songs, switching it, the podcasts.
// From gta6-radio-wheel src/plugin.cpp, ondemand.h and menusound.h (see ported_radio.cpp). In ported_radio's anonymous namespace.

// ======== reading the game's memory ========
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
bool poke(uintptr_t to, const void* from, size_t n) {
    NC_TRY { memcpy(reinterpret_cast<void*>(to), from, n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
template <class T> T look(uintptr_t at, T none = T{}) { T v{}; return at > 0x10000 && peek(at, &v, sizeof v) ? v : none; }
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        const uint32_t pe = g ? look<uint32_t>(g + 0x3C) : 0;
        return g && pe && pe < 0x1000 && look<uint32_t>(g + pe + 8) == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}
struct Site { uint32_t rva; std::vector<uint8_t> code; };
bool same(const char* what, const std::vector<Site>& sites) {
    if (!base()) { util::log("radio wheel: not the game build it knows: %s stays off", what); return false; }
    for (const Site& s : sites) {
        uint8_t is[64] = {};
        if (s.code.size() > sizeof is || !peek(base() + s.rva, is, s.code.size()) || memcmp(is, s.code.data(), s.code.size())) {
            util::log("radio wheel: the code at %X isn't what it knows: %s stays off", s.rva, what);
            return false;
        }
    }
    return true;
}

// ======== the radio you hear ========
constexpr uintptr_t kAudio = 0xAB5CDF8;  // where the first site's code reads it from
constexpr int kOff = -1;
bool radioOk() {
    static const bool ok = same("the wheel", {
        // the player's own radio on?: [audio] + 0xFA0 / + 0xFA8, the lookup, on flag + 0x3D7
        {0x4C083B0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x3D, 0x4A, 0xF5, 0x05, 0x8B, 0x88, 0xA0, 0x0F, 0x00, 0x00, 0x48, 0x8B, 0x90, 0xA8, 0x0F, 0x00, 0x00,
                     0xE8, 0xE3, 0xC1, 0x3C, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x08, 0x8A, 0x80, 0xD7, 0x03, 0x00, 0x00}},
        // the radio you hear: your own when it's on, else the vehicle's
        {0x4FD4560, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x8B, 0x89, 0xA0, 0x0F, 0x00, 0x00, 0x48, 0x8B, 0x96, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0x36, 0x00,
                     0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x80, 0xB8, 0xD7, 0x03, 0x00, 0x00, 0x00, 0x75, 0x11, 0x48, 0x8B, 0x8E, 0x90, 0x0F, 0x00, 0x00}},
        // a station by its index: count + 0x840, pointers + 0x40
        {0x5335960, {0x39, 0x91, 0x40, 0x08, 0x00, 0x00, 0x76, 0x08, 0x89, 0xD0, 0x48, 0x8B, 0x44, 0xC1, 0x40, 0xC3}},
        // the radio's update: station playing + 0x1C0 against the one asked for + 0x1D0
        {0x2432456, {0x48, 0x8B, 0x86, 0xC0, 0x01, 0x00, 0x00, 0x48, 0x8B, 0xBE, 0xD0, 0x01, 0x00, 0x00}},
        // who gets the station: count + 0x294, list + 0x298
        {0x5259E40, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0xB9, 0x94, 0x02, 0x00, 0x00, 0x00, 0x48, 0x89, 0xD0, 0x74, 0x70, 0x48, 0x8B, 0x91, 0x98, 0x02, 0x00, 0x00}},
        // on or off: count + 0x2B4, list + 0x2B8
        {0x5259D40, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0xB9, 0xB4, 0x02, 0x00, 0x00, 0x00, 0x48, 0x89, 0xD0, 0x74, 0x59, 0x48, 0x8B, 0x91, 0xB8, 0x02, 0x00, 0x00}},
        // + 0x200: 1 turns it on, 2 off
        {0x24323AF, {0x8B, 0x86, 0x00, 0x02, 0x00, 0x00, 0x83, 0xF8, 0x01, 0x74, 0x09, 0x83, 0xF8, 0x02, 0x75, 0x0C, 0x31, 0xC0, 0xEB, 0x02, 0xB0, 0x01, 0x88, 0x86, 0xD7, 0x03, 0x00, 0x00}},
    });
    return ok;
}
uintptr_t audio() { return radioOk() ? look<uintptr_t>(base() + kAudio) : 0; }
uintptr_t heardRadio() {  // the radio object you hear, or 0
    const uintptr_t g = audio();
    if (!g) return 0;
    uintptr_t r = 0;
    NC_TRY { r = reinterpret_cast<uintptr_t (*)(uintptr_t)>(base() + 0x4FD4560)(g); } NC_EXCEPT(0) { return 0; }
    uint8_t probe[8];
    return r > 0x10000 && peek(r + 0x3D0, probe, 8) ? r : 0;
}
int stationsAll() { const uintptr_t g = audio(); const uint32_t n = g ? look<uint32_t>(g + 0x840) : 0; return n > 0x100 ? 0 : int(n); }
uintptr_t stationAt(int i) { const uintptr_t g = audio(); return g && i >= 0 && i < stationsAll() ? look<uintptr_t>(g + 0x40 + 8 * uintptr_t(i)) : 0; }
bool isOn(uintptr_t radio) { return look<uint8_t>(radio + 0x3D7) != 0; }

constexpr uint32_t kPodStation = 0x48548C26;  // the one station all podcasts play through; the radio list doesn't show it
int podStation() {  // its index, or -1
    static int s_at = -1;
    static uint64_t s_next = 0;
    const auto is = [](int i) { const uintptr_t s = stationAt(i), def = s ? look<uintptr_t>(s + 0x360) : 0; return def && look<uint32_t>(def + 8) == kPodStation; };
    if (s_at >= 0 && is(s_at)) return s_at;
    s_at = -1;
    const uint64_t t = GetTickCount64();
    if (t < s_next) return -1;
    s_next = t + 2000;
    for (int i = 0, n = stationsAll(); i < n && s_at < 0; ++i) if (is(i)) s_at = i;
    return s_at;
}
int heard() {  // the station you hear, or kOff
    const uintptr_t r = heardRadio();
    if (!r || !isOn(r)) return kOff;
    const int pod = podStation();  // past the ones the native knows
    if (pod >= 0 && look<uintptr_t>(r + 0x1C0) == stationAt(pod)) return pod;
    return AUDIO::GET_PLAYER_RADIO_STATION_INDEX();
}

// ======== switching ========
// The game's own radio menu writes the first record of two lists on the radio you hear, and its next update takes them:
//   station: list + 0x298, {station, number, ...}; on or off: list + 0x2B8, {1 on / 2 off, number, ...}. A newer request has a higher number.
struct Asked {
    bool live = false, quiet = false;
    int target = kOff, from = kOff;
    uintptr_t radio = 0, st = 0, on = 0, oldStation = 0, newStation = 0;
    uint32_t oldStSeq = 0, oldOnSeq = 0;
    int32_t oldOn = 0;
    bool touchOn = false, touchSt = false;
    uint64_t until = 0;
} g_asked;
int g_settled = kOff, g_before = kOff;  // the station you're on, and the one before it
void settleOn(int s) {
    if (s == kOff || s == g_settled) return;
    g_before = g_settled;
    g_settled = s;
}
uintptr_t firstOf(uintptr_t radio, uint32_t count, uint32_t list) {
    const uint32_t n = look<uint32_t>(radio + count);
    const uintptr_t p = look<uintptr_t>(radio + list);
    return n && n <= 64 && p > 0x10000 ? p : 0;
}
template <class T> bool put(uintptr_t at, T v) { return poke(at, &v, sizeof v); }
bool ask(int target, bool quiet) {
    Asked a;
    a.radio = heardRadio();
    a.newStation = target == kOff ? 0 : stationAt(target);
    if (!a.radio || (target != kOff && !a.newStation)) return false;
    a.st = firstOf(a.radio, 0x294, 0x298);
    a.on = firstOf(a.radio, 0x2B4, 0x2B8);
    if (!a.st || !a.on || !peek(a.st, &a.oldStation, 8) || !peek(a.st + 8, &a.oldStSeq, 4) || !peek(a.on, &a.oldOn, 4) || !peek(a.on + 4, &a.oldOnSeq, 4)) {
        util::log("radio wheel: the radio has no request to change (%d %d)", a.st != 0, a.on != 0);
        return false;
    }
    a.live = true, a.quiet = quiet, a.target = target, a.from = heard();
    const bool turn = target == kOff || a.from == kOff || a.oldOn != 1;
    if (turn) a.touchOn = put<uint32_t>(a.on + 4, a.oldOnSeq + 1) && put<int32_t>(a.on, target == kOff ? 2 : 1);
    if (target != kOff) a.touchSt = put<uint32_t>(a.st + 8, a.oldStSeq + 1) && put<uintptr_t>(a.st, a.newStation);
    a.until = GetTickCount64() + (a.touchOn ? 3000 : 1500);
    g_asked = a;
    return true;
}
// Nothing took it: the requests as they were, but only while they're still ours and the radio is still there.
void takeBack() {
    const Asked a = g_asked;
    g_asked.live = false;
    if (!a.live || heardRadio() != a.radio || firstOf(a.radio, 0x294, 0x298) != a.st || firstOf(a.radio, 0x2B4, 0x2B8) != a.on) return;
    if (a.touchSt && look<uintptr_t>(a.st) == a.newStation && look<uint32_t>(a.st + 8) == a.oldStSeq + 1) put(a.st, a.oldStation), put(a.st + 8, a.oldStSeq);
    if (a.touchOn && look<uint32_t>(a.on + 4) == a.oldOnSeq + 1) put(a.on, a.oldOn), put(a.on + 4, a.oldOnSeq);
}
void askedTick(uint64_t t) {
    if (!g_asked.live) return;
    const int is = heard();
    if (is == g_asked.target) {
        g_asked.live = false;
        if (!g_asked.quiet) settleOn(g_asked.from), settleOn(is);
        return;
    }
    if (t < g_asked.until) return;
    util::log("radio wheel: asked for station %d, the radio says %d (was %d)", g_asked.target, is, g_asked.from);
    const bool tell = !g_asked.quiet;
    if (is == g_asked.from) takeBack();
    g_asked.live = false;
    if (tell) util::toast(g_asked.target == kOff ? "The radio didn't turn off" : "The station didn't change");
}
void heardTick(uint64_t t) {  // a station counts as yours after two seconds, however you got to it
    static uint64_t s_next = 0, s_since = 0;
    static int s_seen = kOff;
    if (t < s_next) return;
    s_next = t + 250;
    const int h = heard();
    if (h != s_seen) s_seen = h, s_since = t;
    else if (h != kOff && t - s_since >= 2000) settleOn(h);
}

// ======== the game's own words: station names, song titles ========
bool textOk() {
    static const bool ok = [] {
        if (!same("names", {{0xC3F5D0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x35}}})) return false;
        static const uint8_t is[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53};
        uint8_t b[12] = {};  // another plugin's jump at its start is fine: the game goes through it too
        const bool good = peek(base() + 0x37580D0, b, 12) && (!memcmp(b, is, 12) || b[0] == 0xE9 || (b[0] == 0xFF && b[1] == 0x25));
        if (!good) util::log("radio wheel: the code at 37580D0 isn't what it knows: names stay off");
        return good;
    }();
    return ok;
}
bool textRaw(uint32_t hash, char* out, size_t n, bool anyTable) {  // anyTable: songs have a table of their own
    out[0] = 0;
    NC_TRY {
        uint64_t table = 0x000003C4DB982272ull, copy = anyTable ? 0xFFFFFFFF00000000ull : table;
        void* src = reinterpret_cast<void* (*)(uint64_t*, uint32_t, uint64_t*)>(base() + 0xC3F5D0)(&copy, hash, anyTable ? nullptr : &table);
        if (!src) return false;
        alignas(16) uint8_t result[0x20] = {};
        if (!reinterpret_cast<bool (*)(void*, uint8_t, void*)>((*reinterpret_cast<void***>(src))[1])(src, 0, result)) return false;
        const char* t = *reinterpret_cast<const char**>(result + 0x18);
        if (!t) return false;
        size_t i = 0;
        for (; i + 1 < n && t[i]; ++i) out[i] = t[i];
        out[i] = 0;
        return i > 0;
    } NC_EXCEPT(0) { out[0] = 0; return false; }
    return false;
}
std::string words(uint32_t hash, bool anyTable) {
    char b[256];
    if (!hash || !textOk() || !textRaw(hash, b, sizeof b, anyTable)) return {};
    for (char* q = b; *q; ++q) if (uint8_t(*q) < 0x20) *q = ' ';
    return strchr(b, '~') ? std::string() : std::string(b);  // with ~ it's a pattern, not a name
}
std::string stationName(int i, uint32_t hash) {
    static std::map<uint32_t, std::string> s_names;
    auto& n = s_names[hash];
    if (n.empty()) n = words(hash, false);
    return n.empty() ? util::fmt("Station %d", i + 1) : n;
}

// ======== the song a station plays, heard or not ========
struct Song { std::string title, artist; float at = 0, len = 0; };
bool songOk() {
    static const bool ok = same("songs", {
        {0x5103000, {0xE9, 0x2B, 0x00, 0x00, 0x00}},
        {0x5103080, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8D, 0xB1, 0x58, 0x01, 0x00, 0x00}},
        {0x2462C30, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x89, 0xCE, 0xFF, 0x90, 0x88, 0x00, 0x00, 0x00}},
    });
    return ok;
}
uintptr_t trackOf(uintptr_t station) {
    NC_TRY { return reinterpret_cast<uintptr_t (*)(uintptr_t)>(base() + 0x5103000)(station); } NC_EXCEPT(0) { return 0; }
    return 0;
}
uint32_t songNumber(uintptr_t track) {
    NC_TRY { return reinterpret_cast<uint32_t (*)(uintptr_t)>(base() + 0x2462C30)(track); } NC_EXCEPT(0) { return 0; }
    return 0;
}
// Some stations are one long mix with a list of its songs, {start in ms, number}: which part of it plays now.
bool mixSpan(uintptr_t track, uint32_t ms, uint32_t* from, uint32_t* to) {
    const uint32_t n = look<uint32_t>(track + 0xBC);
    const uintptr_t list = look<uintptr_t>(track + 0xC0);
    if (n < 2 || n > 1024 || !list) return false;
    const auto start = [&](uint32_t i) { return look<uint32_t>(list + 8 * uintptr_t(i), ~0u); };
    if (start(0) > ms) return false;
    uint32_t i = 0;
    while (i + 1 < n && start(i + 1) <= ms) ++i;
    *from = start(i);
    *to = i + 1 < n ? start(i + 1) : 0;
    return true;
}
const Song& songOn(int station, uint32_t id) {
    static Song s_song;
    static int s_last = -2;
    static uint32_t s_number = 0;
    static uint64_t s_next = 0;
    const uint64_t t = GetTickCount64();
    if (station == s_last && t < s_next) return s_song;
    s_next = t + 250;
    const uintptr_t st = station != kOff && songOk() ? stationAt(station) : 0, track = st ? trackOf(st) : 0;
    const uint32_t number = track ? songNumber(track) : 0;
    if (station != s_last || number != s_number) {
        s_song = Song{};
        if (number > 1) s_song.title = words(util::joaat((std::to_string(number) + "S").c_str()), true), s_song.artist = words(util::joaat((std::to_string(number) + "A").c_str()), true);
        s_last = station;
        s_number = number;
    }
    s_song.at = s_song.len = 0;
    if (id && (!s_song.title.empty() || !s_song.artist.empty())) {  // a song, not talk or an ad
        float len = vh::invoke<float>(0xBD161DCEA2827A85ull, int(id)), at = vh::invoke<float>(0x9F04FC8DDB7DC4CAull, int(id));
        uint32_t from = 0, to = 0;
        if (len > 1 && at >= 0 && at < 1e6f && mixSpan(track, uint32_t(at * 1000.0), &from, &to)) {
            const float end = to ? to / 1000.f : len;
            at -= from / 1000.f;
            len = end - from / 1000.f;
        }
        if (len > 1 && len < 21600 && at >= 0) s_song.at = std::min(at, len), s_song.len = len;
    }
    return s_song;
}

// ======== the radio menu's own sounds ========
constexpr uint32_t kSoundOpen = 0xE5B65C75, kSoundClose = 0x6D86E990, kSoundNext = 0x4C3FE1E7, kSoundPrev = 0x4D99BF9C, kSoundPower = 0xC7627989, kSoundPageOn = 0xABA68430,
                   kSoundPageBack = 0xDCC558BB;
bool soundOk() {
    static const bool ok = same("sounds", {{0x1D28D60, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48, 0x04, 0x00, 0x00}}});
    return ok;
}
void sound(uint32_t name) {
    if (!g_sounds || !soundOk()) return;
    NC_TRY {  // the menus' audio object, the sound, the radio menu's set, no restart, its own volume
        reinterpret_cast<void (*)(uintptr_t, uint32_t, uint32_t, uint8_t, uint8_t, float)>(base() + 0x1D28D60)(base() + 0xAB43450, name, 0xB9BA4C60, 0, 0, -100.f);
    } NC_EXCEPT(0) { util::log("radio wheel: a sound failed: off now"); g_sounds = false; }
}

// ======== podcasts ========
// Each episode is a track list of one track; the game starts one by giving its list to the podcast station. Switching the radio
// off pauses it. Titles are texts, "<number>S" the episode and "<number>A" the show.
constexpr uint64_t kPodQueue = 0xB48309D0B2155BB0ull, kPodSeekTo = 0xB5F36A8274590B89ull, kPodTrack = 0x82C12348BE8EF532ull, kPodLocked = 0xF1FD815062F68265ull;
struct Episode { int number; uint32_t sound, list; };  // number / 1000 is the show
constexpr int kShows = 6, kShowNumber[kShows] = {10, 12, 24, 14, 13, 11}, kAlbum = 24000;  // 24 is an album: one track with many songs
const Episode kEpisode[] = {
    {10004, 0xE7EEAFB7, 0x6478A208}, {10001, 0x035291C5, 0x8B857015}, {10002, 0x2C428095, 0x41C6DC99}, {10003, 0x62A17747, 0x2F13B733}, {10005, 0xBC344565, 0x634E9FB4},
    {12001, 0x07A2E422, 0x89B9A10B}, {12002, 0xFCC8CE6E, 0x5C7CC68E}, {12003, 0xAC15AD09, 0xF647FA26}, {12004, 0xD136F74B, 0xC90E1FB3},
    {kAlbum, 0xE38A820B, 0xF86C6B86},
    {14001, 0x97AD8B4C, 0x4AB68B88}, {14002, 0xA8982D21, 0x5824A664}, {14003, 0xFAF6D1E5, 0x666E42F7}, {14004, 0x61D79FA5, 0xB1E9D9ED}, {14005, 0x70583CA6, 0xA2203A5A}, {14006, 0xC587E704, 0x4CF79006},
    {13001, 0x3DE641DB, 0x10162C39}, {13002, 0xDBFC7E05, 0xE1D74FBC}, {13003, 0x6AA41B56, 0xF34F72AC},
    {11001, 0x13EE0A98, 0xEDBD5CF7}, {11002, 0x428467BC, 0xA36C4852},
};
constexpr int kEpisodes = int(sizeof kEpisode / sizeof *kEpisode);
bool podCode() {
    static const bool ok = same("podcasts", {
        {0x4C10370, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xD5, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x73, 0xCA, 0xF4, 0x05, 0x44, 0x89, 0xCB}},
        {0x2460D90, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0xBC, 0x24, 0xB0, 0x00, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0xB4}},
        {0x4C02A60, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x85, 0xA3, 0xF5, 0x05, 0xC5, 0xF8, 0x28, 0xF1, 0xE8}},
        {0x2460B30, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0xC5, 0xF9, 0x28, 0xF1, 0x48, 0x89, 0xCE, 0xE8, 0xE8, 0x3A, 0xC1, 0xFD}},
        {0x243D2D0, {0x8A, 0x81, 0x50, 0x06, 0x00, 0x00, 0x84, 0xC0, 0x75, 0x10, 0xC5, 0xF3, 0x58, 0x81, 0xA8, 0x03, 0x00, 0x00, 0xC5, 0xFB, 0x11, 0x81, 0xA8, 0x03, 0x00, 0x00}},
        {0x4C06480, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xD6, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x68, 0x69, 0xF5, 0x05}},
        {0x51C3BB0, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x81, 0x79, 0x08, 0x26, 0x8C, 0x54, 0x48, 0x0F, 0x94, 0xC0, 0xC3}},
        {0x4C08F20, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x0D, 0xC8, 0x3E, 0xF5, 0x05}},
        {0x4C08F70, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x75}},
        {0x4C08E80, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x65}},
    }) && ::game::nativeOk(kPodQueue) && ::game::nativeOk(kPodSeekTo) && ::game::nativeOk(kPodTrack) && ::game::nativeOk(kPodLocked);
    return ok;
}
bool podsOk() { return g_pods && podCode() && podStation() >= 0; }
struct PodMem { float at = 0, len = 0; bool live = false; };  // where you left it, its length (0: never loaded), played since the game started
PodMem g_podMem[kEpisodes];
int g_podPick[kShows] = {-1, -1, -1, -1, -1, -1};  // the episode picked of each show
struct { int ep = -1; float to = 0; uint64_t sent = 0, asked = 0; } g_podSeek;  // sent 0: waits for that episode to play
int g_podAsked = -1;  // the one just started here: taken as playing until the game has loaded it
uint64_t g_podAskedAt = 0;
bool g_podDirty = false;
struct PodNow { int ep = -1; bool playing = false; float at = 0, len = 0; };
PodNow podNow() {
    PodNow p;
    if (!podsOk()) return p;
    const uint32_t is = uint32_t(vh::invoke<int>(kPodTrack, int(kPodStation)));
    for (int i = 0; is && i < kEpisodes; ++i) if (kEpisode[i].sound == is) p.ep = i;
    p.playing = heard() == podStation();
    if (p.ep >= 0) {
        p.at = vh::invoke<float>(0x9F04FC8DDB7DC4CAull, int(kPodStation));
        p.len = vh::invoke<float>(0xBD161DCEA2827A85ull, int(kPodStation));
        if (!(p.at >= 0 && p.at < 1e6f)) p.at = 0;
        if (!(p.len >= 0 && p.len < 1e6f)) p.len = 0;
        if (!p.playing && !g_podMem[p.ep].live && g_podMem[p.ep].at > 0) p.at = g_podMem[p.ep].at;  // loaded, not heard yet
    }
    if (g_podAsked >= 0 && (p.ep == g_podAsked || GetTickCount64() - g_podAskedAt > 4000)) g_podAsked = -1;
    if (g_podAsked >= 0) { p.ep = g_podAsked; p.playing = true; p.at = g_podMem[g_podAsked].at; p.len = g_podMem[g_podAsked].len; }
    return p;
}
void podTick(uint64_t t) {  // keeps each episode's place, and hands a skip to the game
    static uint64_t s_next = 0;
    if (t < s_next) return;
    s_next = t + 100;
    const PodNow p = podNow();
    if (p.ep < 0 || g_podAsked >= 0) return;
    PodMem& m = g_podMem[p.ep];
    if (p.len > 0) m.len = p.len;
    if (p.playing && !m.live && g_podSeek.ep != p.ep && p.at < 5 && m.at > 30) g_podSeek = {p.ep, m.at, 0, t};  // on from where you left it
    if (g_podSeek.ep == p.ep) {
        const uintptr_t st = stationAt(podStation());
        if (g_podSeek.sent) {
            if (std::fabs(p.at - g_podSeek.to) < 3 || t - g_podSeek.sent > 2000) g_podSeek.ep = -1;
        } else if (p.playing && p.len > 0 && st && look<double>(st + 0x3A8, 1.0) == 0.0) {  // the last skip has been taken
            const float to = std::min(g_podSeek.to, std::max(p.len - 2, 0.f));
            if (yes(vh::invoke<BOOL>(kPodSeekTo, int(kPodStation), to))) g_podSeek.to = to, g_podSeek.sent = t;
        }
        return;
    }
    if (g_podSeek.ep >= 0 && p.playing && t - g_podSeek.asked > 8000) g_podSeek.ep = -1;
    if (p.playing) m.live = g_podDirty = true;
    m.at = p.len > 0 && p.at > p.len - 5 ? 0 : p.at;  // heard to the end: from the start next time
}
float podAt(int ep, const PodNow& p) { return g_podSeek.ep == ep ? g_podSeek.to : p.ep == ep ? p.at : g_podMem[ep].at; }
void podSkip(int ep, float seconds) {
    const PodNow p = podNow();
    const float len = p.ep == ep ? p.len : g_podMem[ep].len;
    if (len <= 0) return;  // never loaded: nothing to skip in yet
    const float to = std::clamp(podAt(ep, p) + seconds, 0.f, std::max(len - 2, 0.f));
    if (p.ep == ep) g_podSeek = {ep, to, 0, GetTickCount64()};
    else g_podMem[ep].at = to;
    g_podDirty = true;
}
void podLoad(int ep) {  // the station plays it next; the radio still has to be tuned there
    const uint64_t t = GetTickCount64();
    const PodMem& m = g_podMem[ep];
    if (podNow().ep == ep) {
        if (!m.live && m.at > 5 && g_podSeek.ep != ep) g_podSeek = {ep, m.at, 0, t};
        return;
    }
    vh::invoke<void>(kPodQueue, int(kPodStation), int(kEpisode[ep].list), TRUE, TRUE);
    g_podAsked = ep;
    g_podAskedAt = t;
    g_podSeek = {m.at > 5 ? ep : -1, m.at, 0, t};
}
std::vector<int> podEpisodes(int show) {  // only what the game has given you so far
    std::vector<int> v;
    for (int i = 0; i < kEpisodes; ++i)
        if (kEpisode[i].number / 1000 == kShowNumber[show] && !yes(vh::invoke<BOOL>(kPodLocked, int(kPodStation), int(kEpisode[i].list)))) v.push_back(i);
    return v;
}
std::string podText(int ep, char kind) {  // 'S' the episode, 'A' the show
    if (kEpisode[ep].number == kAlbum) return kind == 'S' ? "" : "Album";
    const std::string s = words(util::joaat((std::to_string(kEpisode[ep].number) + kind).c_str()), true);
    return !s.empty() ? s : kind == 'S' ? util::fmt("Episode %d", kEpisode[ep].number % 1000) : std::string("Podcast");
}
