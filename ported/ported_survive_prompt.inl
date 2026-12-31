// The game's own prompt (ported_survive_prompt.h). Included by ported_survive.cpp. The natives and their order are those ViceHook (hudPromptFor, MIT, its
// src/spawn.cpp) makes one with; what the unnamed one takes was read from its own code in the game: 0x8790E747CED66069 (prompt, milliseconds) is held.
// ViceHook's own function refuses here, as the launcher puts its own lock in place of the game's: so the words go in by our call, which only wants the
// game's native that sets them to be the one we know. That native takes a text's key; the function behind it takes plain text as well.
// The button itself is kept from the game where you stand, and only the prompt is told of it: nothing else the button does can happen.
namespace nocat::gameprompt {
namespace {
constexpr uint64_t kBegin = 0xA5AE6BE6FB06821Bull, kType = 0x6406DC4E0B5A3BAFull, kControl = 0x6B5F7DA74ACAD48Bull, kEnd = 0x5DD527460855D969ull, kDelete = 0xB2EC30A6FF121772ull, kValid = 0x22EA7656CB8B9604ull,
    kHold = 0x8790E747CED66069ull, kHeld = 0xBF10F9E81F09A0F9ull;
constexpr uint32_t kTextNative = 0x450BFB0, kEnter = 0x4B40, kLeave = 0x4D9DAB0, kLock = 0xAAD44E0, kById = 0x29E8D30, kSetText = 0x508D30;
constexpr uint8_t kTextNativeIs[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x2A, 0x48, 0x8D, 0x3D, 0x1A, 0x85, 0x5C, 0x06, 0x48, 0x89, 0xF9, 0xE8, 0x72, 0x8B, 0xAF, 0xFB, 0x48, 0x8B, 0x06, 0x8B, 0x08, 0x8B, 0x50, 0x08, 0xE8, 0x35, 0x02, 0x00, 0x00, 0x48, 0x89, 0xF9, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xE9, 0xC7, 0x1A, 0x89, 0x00},  // it names the lock, its two functions, and what they are called with
    kByIdIs[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x36, 0x38, 0xED, 0xFD, 0x48, 0x85}, kSetTextIs[] = {0x48, 0x85, 0xC9, 0x74, 0x12, 0x4D, 0x85, 0xC0, 0x75, 0x05, 0xE9, 0x81};
struct Shown { int id = 0; uint32_t action = 0; std::string words; float seconds = 0; double asked = 0, downAt = 0; bool done = false; } g_shown;
bool g_broken = false;
int g_missed = 0, g_counted = 0;  // holds the game didn't count, and did

bool same(uintptr_t at, const uint8_t* want, size_t n) {
    NC_TRY { return memcmp(reinterpret_cast<const void*>(at), want, n) == 0; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        const bool ok = g && same(g + kTextNative, kTextNativeIs, sizeof kTextNativeIs) && same(g + kById, kByIdIs, sizeof kByIdIs) && same(g + kSetText, kSetTextIs, sizeof kSetTextIs);
        if (!ok) util::log("prompt: off, the game's code isn't what's expected");
        return ok ? g : uintptr_t(0);
    }();
    return b;
}
bool ready() {
    static const bool ok = [] {
        for (const uint64_t n : {kBegin, kType, kControl, kEnd, kDelete, kValid, kHold, kHeld}) if (!game::nativeOk(n)) return util::log("prompt: off, the game has no %llX", n), false;
        return base() != 0;
    }();
    return ok;
}
bool there(int id) { return id && modes::yes(vh::invoke<BOOL>(kValid, id)); }
bool write(int id, const char* words) {
    void* const lock = reinterpret_cast<void*>(base() + kLock);
    bool ok = false;
    reinterpret_cast<void (*)(void*)>(base() + kEnter)(lock);
    NC_TRY { if (void* const p = reinterpret_cast<void* (*)(int)>(base() + kById)(id)) reinterpret_cast<void (*)(void*, uint32_t, const char*)>(base() + kSetText)(p, 0, words), ok = true; } NC_EXCEPT(0) { ok = false; }
    reinterpret_cast<void (*)(void*)>(base() + kLeave)(lock);
    return ok;
}
int make(const std::string& words, uint32_t action, float seconds) {  // 0: there is none
    const int id = ready() ? vh::invoke<int>(kBegin) : 0;
    if (!there(id)) return 0;
    vh::invoke<void>(kType, id, 7), vh::invoke<void>(kType, id, 17);  // it hears the button as it is, and shows wherever you are
    const bool ok = vh::invoke<int>(kControl, id, action) < 4 && write(id, words.c_str());  // 4: it knows no such button
    vh::invoke<void>(kHold, id, int(seconds * 1000.f));
    vh::invoke<void>(kEnd, id);
    if (!ok) vh::invoke<void>(kDelete, id);
    return ok ? id : 0;
}
// The launcher makes a pad of the keyboard and draws the key it has on the button: [controls.bindings] in its lmb.toml, X = "Space, X" as it comes.
std::vector<int> keysOf(const std::string& line) {
    std::vector<int> keys;
    std::string word;
    for (const char c : line + ",") {
        if (std::isalnum(static_cast<unsigned char>(c))) { word += char(std::toupper(static_cast<unsigned char>(c))); continue; }
        static const std::pair<const char*, int> names[] = {{"SPACE", VK_SPACE}, {"ENTER", VK_RETURN}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU}, {"TAB", VK_TAB}, {"BACKSPACE", VK_BACK}, {"CAPSLOCK", VK_CAPITAL},
            {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}};
        if (word.size() == 1) keys.push_back(word[0]);
        else if (word.size() > 2 && word[0] == '0' && word[1] == 'X') { if (const long v = std::strtol(word.c_str(), nullptr, 16); v > 0 && v < 256) keys.push_back(int(v)); }
        else for (const auto& n : names) if (word == n.first) keys.push_back(n.second);
        word.clear();
    }
    return keys;
}
const std::vector<int>& keys() {
    static const std::vector<int> all = [] {
        wchar_t p[1024] = {};
        std::wstring file;
        if (const DWORD n = GetEnvironmentVariableW(L"LARP_CONFIG", p, 1024); n && n < 1024) file = p;
        else if (const DWORD m = GetModuleFileNameW(nullptr, p, 1024); m && m < 1024) {  // it runs from the bin folder beside the file
            file = p;
            for (int i = 0; i < 2; ++i) if (const size_t cut = file.find_last_of(L"\\/"); cut != std::wstring::npos) file.resize(cut);
            file += L"\\lmb.toml";
        }
        std::vector<int> found;
        std::ifstream in(std::filesystem::path(file), std::ios::binary);
        bool here = false;
        for (std::string line; std::getline(in, line);) {
            const size_t a = line.find_first_not_of(" \t\"");
            if (a == std::string::npos) continue;
            if (line[a] == '[') { here = line.compare(a, 19, "[controls.bindings]") == 0; continue; }
            const size_t eq = line.find('=');
            if (here && eq != std::string::npos && (line[a] == 'X' || line[a] == 'x') && line.find_first_not_of(" \t\"", a + 1) == eq) found = keysOf(line.substr(eq + 1));
        }
        return found.empty() ? std::vector<int>{VK_SPACE, 'X'} : found;
    }();
    return all;
}
uint32_t action() { return util::joaat("INPUT_CONTEXT_X"); }  // the left face button
bool filled(int id, uint32_t button) {  // every frame while it is held
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, button, 1.f);
    return modes::yes(vh::invoke<BOOL>(kHeld, id));
}
}  // namespace
void gone() {
    const int id = std::exchange(g_shown.id, 0);
    g_shown = {};
    if (there(id)) vh::invoke<void>(kDelete, id);
}
bool key() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    bool down = false;
    for (const int vk : keys()) pads::blockKey(vk), down = down || (GetAsyncKeyState(vk) & 0x8000);
    return down && pid == GetCurrentProcessId();
}
bool shown() { return there(g_shown.id); }
void tick(double now) { if (g_shown.id && (now - g_shown.asked > 0.15 || now < g_shown.asked)) gone(); }
Answer hold(double now, const std::string& words, bool down, float seconds) {
    static const bool friends = GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll");  // never in our multiplayer
    if (friends || g_broken || ui::hidden()) { gone(); return kOurs; }
    Shown& s = g_shown;
    if (s.done && !down) gone();  // a new one for the next time, or it would count as full already
    if (s.id && (s.words != words || s.seconds != seconds || !there(s.id))) gone();
    if (!s.id) {
        s.action = action(), s.id = make(words, s.action, seconds);
        if (!s.id) { g_broken = true; util::log("prompt: the game's own isn't there, the menu draws its own"); return kOurs; }
        s.words = words, s.seconds = seconds;
    }
    s.asked = now;
    if (!down) { s.downAt = 0; return kShown; }
    if (s.done) return kShown;
    if (s.downAt <= 0) s.downAt = now;
    if (filled(s.id, s.action)) { s.done = true, ++g_counted; return kDone; }
    if (now - s.downAt < seconds + 0.35) return kShown;
    s.done = true;  // a dropped frame started its ring again: you held it long enough
    if (++g_missed >= 4 && !g_counted) g_broken = true, util::log("prompt: the game didn't count one of 4 holds: the menu draws its own from now on");
    return kDone;
}
}  // namespace nocat::gameprompt
