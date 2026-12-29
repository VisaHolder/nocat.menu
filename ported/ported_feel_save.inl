// Don't Save: sandbox-mode (plugin.cpp, owncopy.cpp), Mickstad, 35e9823 (MIT). The hold itself is in failsafe.cpp (in src/).
// Here: the switch, the sign on the screen, and a look at the save files. They are never opened, only their names, sizes and times are read.
bool g_dont = false;
bool g_wrote = false;             // a save was written all the same
std::wstring g_saves;             // the folder, "" when it isn't known
uint64_t g_print = 0;
double g_watchAt = 0, g_againUntil = 0, g_againAt = 0;
constexpr wchar_t kAgain[] = L"NOCAT_DONT_SAVE";  // lives as long as the game runs: the switch comes back after our menu is reloaded

std::wstring wide(const std::string& s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    if (!w.empty()) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], int(w.size()));
    return w;
}
bool folder(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
// Where the launcher keeps the saves: as ViceHook knows it, or its data folder by the usual names.
std::wstring findSaves() {
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
        if (const auto info = reinterpret_cast<int (*)(char*, int)>(reinterpret_cast<void*>(GetProcAddress(vh, "savesInfo")))) {
            char text[2048] = "";
            info(text, sizeof text);
            const std::string all = text;
            const std::wstring dir = wide(all.substr(0, all.find('\n')));
            if (!dir.empty() && folder(dir)) return dir;
        }
    std::vector<std::wstring> found;
    const auto add = [&found](const std::wstring& data) {
        const std::wstring p = data + L"\\7952987A\\saves";
        if (data.size() > 2 && folder(p) && std::find(found.begin(), found.end(), p) == found.end()) found.push_back(p);
    };
    wchar_t* const all = GetEnvironmentStringsW();
    for (const wchar_t* p = all; p && *p; p += wcslen(p) + 1) {
        const std::wstring line = p, end = L"_DATA_DIR";
        const size_t eq = line.find(L'=', 1);
        if (eq != std::wstring::npos && eq > end.size() && !_wcsnicmp(line.c_str() + eq - end.size(), end.c_str(), end.size())) add(line.substr(eq + 1));
    }
    if (all) FreeEnvironmentStringsW(all);
    if (!found.empty()) return found.size() == 1 ? found[0] : std::wstring();
    wchar_t exe[MAX_PATH * 4] = L"", local[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
    const std::wstring path = exe, beside = path.substr(0, path.find_last_of(L'\\'));
    std::wstring name = path.substr(beside.size() + 1);
    name = name.substr(0, name.find_last_of(L'.'));
    add(beside + L"\\data");
    if (!found.empty()) return found[0];
    add(beside.substr(0, beside.find_last_of(L'\\')) + L"\\data");
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, DWORD(std::size(local)))) add(std::wstring(local) + L"\\" + name + L"\\data"), add(std::wstring(local) + L"\\larp\\data");
    return found.size() == 1 ? found[0] : std::wstring();
}
uint64_t g_newest = 0;  // when the newest save file was written
// Names, sizes and times of every story save in one number. A story save is a folder named SARC and four digits; the small files
// the game writes on every load don't count.
void fingerprint(const std::wstring& dir, int depth, uint64_t* sum, int* files, bool story = false) {
    WIN32_FIND_DATAW f;
    const HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &f);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = f.cFileName;
        if (name == L"." || name == L".." || (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 8) fingerprint(dir + L"\\" + name, depth + 1, sum, files, story || !_wcsnicmp(name.c_str(), L"SARC", 4));
            continue;
        }
        if (!story) continue;
        uint64_t one = 1469598103934665603ull;
        const auto mix = [&one](uint64_t v) { one = (one ^ v) * 1099511628211ull; };
        for (const wchar_t c : dir + L"\\" + name) mix(c);
        mix(f.nFileSizeLow), mix(f.nFileSizeHigh), mix(f.ftLastWriteTime.dwLowDateTime), mix(f.ftLastWriteTime.dwHighDateTime);
        *sum += one;  // a sum: their order doesn't matter
        g_newest = std::max(g_newest, uint64_t(f.ftLastWriteTime.dwHighDateTime) << 32 | f.ftLastWriteTime.dwLowDateTime);
        ++*files;
    } while (FindNextFileW(find, &f));
    FindClose(find);
}
uint64_t savesNow(int* files) {
    uint64_t sum = 1;
    *files = 0;
    if (!g_saves.empty()) fingerprint(g_saves, 0, &sum, files);
    return sum;
}

const char* dontSet(bool on) {  // "": done
    const char* why = failsafe::nocatDontSave(on);
    if (*why) return why;
    g_dont = on;
    g_wrote = false;
    SetEnvironmentVariableW(kAgain, on ? L"1" : nullptr);
    if (on) {
        int files = 0;
        g_saves = findSaves();
        g_print = savesNow(&files);
        g_watchAt = util::now() + 3.0;
        util::log("feel: Don't Save on, watching %d save files%s", files, g_saves.empty() ? " (the save folder isn't known)" : "");
    }
    return why;
}
void dontPicked() {
    const bool on = g_dont;
    if (const char* why = dontSet(on); *why) { g_dont = !on; return util::notify("%s", why); }
    util::notify(on ? "Nothing is saved from now on. Load your save before you turn this off" : "The game saves again. Its next save keeps where you are now");
}
void dontTick(double now) {
    if (g_againUntil < 0) return;
    if (g_againUntil == 0) {  // our menu's first frame: was it on before a reload?
        wchar_t v[4] = L"";
        const bool again = GetEnvironmentVariableW(kAgain, v, DWORD(std::size(v))) == 1 && v[0] == L'1';
        g_againUntil = again ? now + 20.0 : -1;
        if (!again) return;
    }
    if (g_dont) { g_againUntil = -1; return; }
    if (now < g_againAt) return;
    g_againAt = now + 0.5;
    const char* why = dontSet(true);
    if (!*why) g_againUntil = -1;
    else if (now >= g_againUntil) {
        g_againUntil = -1;
        SetEnvironmentVariableW(kAgain, nullptr);
        util::notify("Don't Save is off: %s", why);
    }
}
void dontWatch(double now) {
    if (failsafe::nocatDontLost()) {
        g_dont = false;
        SetEnvironmentVariableW(kAgain, nullptr);
        util::notify("Don't Save can't hold the saves any more. The game saves again");
        return;
    }
    if (now >= g_watchAt || g_watchAt - now > 10.0) {
        g_watchAt = now + 3.0;
        int files = 0;
        if (const uint64_t p = savesNow(&files); p != g_print) {
            g_print = p;
            g_wrote = true;
            util::log("feel: the save files changed while Don't Save is on (%d files)", files);
            util::notify("A save was written while Don't Save is on");
        }
    }
    if (ui::hidden()) return;
    const std::string say = i18n::tr(g_wrote ? "A save was written" : "Not saving");
    const float size = 0.0165f, w = ui::textWidth(say, size) + ui::PX(46.f), h = ui::PY(30.f), x = 0.5f - w / 2, y = ui::PY(20.f);
    ui::rect(x, y, w, h, 0x101014C0u);
    ui::rect(x + ui::PX(13.f), y + h / 2 - ui::PY(5.f), ui::PX(10.f), ui::PY(10.f), g_wrote ? 0xFFB020FFu : 0xFF3B4EFFu);
    ui::text(say, x + ui::PX(33.f), y + h / 2, size, 0xFFFFFFF0u, 0);
}
