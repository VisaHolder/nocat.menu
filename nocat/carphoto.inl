// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat.menu: the saved car's window beside My Garage. The car is rendered, turning, from the player's own game files
// (carview): no photos, no camera, no loading screen.
// Included at the end of vehsaved.cpp, after mygarage.inl (read(), slots(), path() and decode() are that file's).
#include "carview.h"
namespace vshop { std::string partName(uint32_t item); }
namespace vsaved {
// What other files still ask of the old photo code: nothing is ever taken now.
bool nocatCover(int*, int*, float*) { return false; }
void nocatLoadTick(double) {}
bool nocatShooting() { return false; }
int nocatPhotoProgress() { return -1; }
int nocatPhoto(const std::string&, double) { return -1; }

// The window's facts about a saved car: model, stance, wheels, paint, parts
std::vector<std::string> factsOf(const std::string& name) {
    for (int i = 1, most = slots(); i <= most; ++i) {
        const Saved whole = read(i);
        if (whole.empty() || whole.name != name) continue;
        const Saved s = asGarage(whole, true);  // the camber and tires you see, not the ones under them
        auto in = [&](uint32_t slot) {  // a part's name, without the game's ~case_lower~ style tags
            for (const auto& [sl, part] : s.slots) if (sl == slot && part) { std::string n = vshop::partName(part), out; bool tag = false; for (char c : n) { if (c == '~') { tag = !tag; continue; } if (!tag) out += c; } while (out.find("  ") != std::string::npos) out.erase(out.find("  "), 1); return util::trim(out); }
            return std::string(); };
        std::string model = s.model; if (!model.empty()) model[0] = char(toupper(static_cast<unsigned char>(model[0])));
        std::string paint = in(0x45080836u); if (paint.empty()) for (const auto& [sl, part] : s.slots) if (sl == 0xFDB508CBu && part) paint = vshop::nocatColourName(part); if (paint.empty()) paint = "Stock";
        if (const std::string fin = in(0x1B060A0Cu); !fin.empty() && fin.find("Paint Type") == std::string::npos) paint += " " + fin;
        std::string stance = in(0x8A4A3454u); if (stance.empty()) { const std::string h = in(0x5DABD1FEu), cam = in(0x22102152u); stance = h; if (!cam.empty()) stance += h.empty() ? cam : ", cam" + (cam.rfind(' ') == std::string::npos ? " " + cam : cam.substr(cam.rfind(' '))); if (stance.empty()) stance = "Stock"; }
        std::string wheels = in(0x5FBD8E4Du); if (wheels.empty()) wheels = "Stock";
        return {model, stance, wheels, paint, util::fmt("%zu", whole.parts.size())};
    }
    return {};
}
std::vector<std::string> nocatFacts(const std::string& name) {  // read once a second, not every frame
    static std::string s_name;
    static double s_at = -100;
    static std::vector<std::string> s_facts;
    if (name != s_name || util::now() - s_at > 1.0) s_name = name, s_at = util::now(), s_facts = factsOf(name);
    return s_facts;
}
// The saved line of the car called NAME, as vehicles_saved.ini holds it ("" for none); read once a second, not every frame
std::string nocatLine(const std::string& name) {
    static std::string s_name, s_line;
    static double s_at = -100;
    if (name != s_name || util::now() - s_at > 1.0) {
        s_name = name, s_at = util::now(), s_line.clear();
        util::Ini ini;
        ini.load(path());
        for (int i = 1, most = slots(); i <= most && s_line.empty(); ++i) { const std::string v = ini.get(util::fmt("slot.%d", i)); if (!v.empty() && decode(v).name == name) s_line = v; }
    }
    return s_line;
}
// Where the game is: the folder of the levels.rpf the running game has open (any install, any launcher), else settings.ini's
// game_folder=, else Vodka's launcher-config.json gameDir. Asked once; empty: not found (the window shows the stock picture).
std::wstring carviewGameFolder() {
    auto has = [](const std::wstring& d) { return !d.empty() && GetFileAttributesW((d + L"\\levels.rpf").c_str()) != INVALID_FILE_ATTRIBUTES; };
    auto trim = [](std::wstring d) { while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back(); return d; };
    {   // the game's own open files (Windows 8 and up: the process's handle list), as vpreview.cpp finds its picture store
        struct Entry { HANDLE value; ULONG_PTR handleCount, pointerCount; ULONG access, typeIndex, attributes, reserved; };
        struct Snap { ULONG_PTR count, reserved; Entry handles[1]; };
        using Q = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
        if (auto q = reinterpret_cast<Q>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")))) {
            std::vector<unsigned char> buf(1 << 20);
            for (int i = 0; i < 4; ++i) {
                ULONG need = 0;
                const LONG st = q(GetCurrentProcess(), 51, buf.data(), ULONG(buf.size()), &need);
                if (st >= 0) {
                    const auto* sn = reinterpret_cast<const Snap*>(buf.data());
                    wchar_t path[2048];
                    for (ULONG_PTR k = 0; k < sn->count; ++k) {
                        const HANDLE h = sn->handles[k].value;
                        if (GetFileType(h) != FILE_TYPE_DISK) continue;
                        const DWORD n = GetFinalPathNameByHandleW(h, path, 2047, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
                        if (!n || n >= 2047) continue;
                        std::wstring f(path, n);
                        if (f.rfind(L"\\\\?\\", 0) == 0) f = f.substr(4);
                        if (f.size() > 11 && _wcsicmp(f.c_str() + f.size() - 11, L"\\levels.rpf") == 0) { const std::wstring d = f.substr(0, f.size() - 11); if (has(d)) return d; }
                    }
                    break;
                }
                if (st != LONG(0xC0000004)) break;
                buf.resize(std::max<size_t>(need + 65536, buf.size() * 2));
            }
        }
    }
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    if (const std::wstring d = trim(util::toWide(ini.get("game_folder", ""))); has(d)) return d;
    wchar_t b[2048] = {};
    if (GetEnvironmentVariableW(L"APPDATA", b, 2047)) if (FILE* f = _wfopen((std::wstring(b) + L"\\app.skuza.vodka\\launcher-config.json").c_str(), L"rb")) {
        std::string j; char t[4096]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0 && j.size() < (1u << 20)) j.append(t, n); fclose(f);
        size_t at = j.find("\"gameDir\""); if (at != std::string::npos) at = j.find('"', j.find(':', at));
        if (at != std::string::npos) { std::string g; for (size_t i = at + 1; i < j.size() && j[i] != '"'; ++i) { if (j[i] == '\\' && i + 1 < j.size()) ++i; g += j[i]; } if (const std::wstring d = trim(util::toWide(g)); has(d)) return d; }
    }
    return {};
}
void carviewUnload() { carview::shutdown(2000); }  // ViceHook's Insert reload: the worker ends before the DLL goes
// The car called NAME turning in the window at X, Y, W, H (0..1 of the game window, as drawImage). True: drawn this
// frame. False: not (yet): draw the stock picture. WINW, WINH: the game window in pixels.
void carviewReady() {  // told once where everything is
    static const bool s_set = [] {
        carview::Setup s; s.cacheFolder = util::dataDir() + L"garage_cars";
        s.dataFolder = util::dataDir();  // sticker_layouts.bin there: the cars' window stickers
        s.gameFolder = carviewGameFolder();
        util::log("carview: the game's files: %s", s.gameFolder.empty() ? "not found (the stock pictures show)" : util::toUtf8(s.gameFolder).c_str());
        carview::setup(s);
        util::onPluginUnload(&carviewUnload);
        return true;
    }();
    (void)s_set;
}
// The saved cars made ready one after another once you're in the game, on carview's own slow thread: the first look at a car takes a few
// seconds to build, and My Garage shouldn't show an empty stage. Again when a car was saved or changed. The first 24 of them.
void nocatReadyTick(double now) {
    static double s_at = 0, s_in = 0; static std::set<std::string> s_done;
    if (now < s_at) return;
    s_at = now + 10.0;
    if (!game::exists(game::me())) { s_in = 0; return; }
    if (!s_in) s_in = now;
    if (now - s_in < 20.0) return;
    util::Ini ini; ini.load(path());
    for (int i = 1, most = std::min(24, slots()); i <= most; ++i) {
        const std::string v = ini.get(util::fmt("slot.%d", i));
        if (v.empty() || decode(v).empty() || !s_done.insert(v).second) continue;
        carviewReady();
        carview::prepare(v);
    }
}
bool nocatCarView(const std::string& name, float x, float y, float w, float h, float winW, float winH, float opacity) {
    carviewReady();
    const std::string line = nocatLine(name);
    if (line.empty()) { carview::hide(); return false; }
    carview::setSpin(::nocat::g_spinCars);
    return carview::show(line, x, y, w, h, util::now(), winW, winH, opacity);
}
void nocatCarViewHide() { carview::hide(); }
}  // namespace vsaved
