// Custom Horn: FunniMonki, CustomHorn, 0d5ded4, MIT (licenses/ported/tune.txt): src/CustomHorn.cpp. The game's horn is off on the car you drive while a sound is picked,
// and that sound loops from the car for as long as you hold the horn. Its addon page is left out: here it is a row that lists the files.
constexpr uint64_t kPedHonking = 0x379EC409C764E2E7ull, kHornEnabled = 0xF7A6B2F189297C3Eull;
using PlayAtFn = int (*)(const wchar_t*, Vector3, float, float, BOOL);
using PlayFn = int (*)(const wchar_t*, float, BOOL);
using MoveFn = BOOL (*)(int, Vector3);
using StopFn = BOOL (*)(int);
using ErrorFn = int (*)(char*, int);
PlayAtFn g_playAt = nullptr;
PlayFn g_play = nullptr;
MoveFn g_move = nullptr;
StopFn g_stopSound = nullptr;
ErrorFn g_soundError = nullptr;
int g_horn = 0, g_hornLoud = 100, g_hornSound = 0, g_sample = 0;  // g_horn 0: the car's own
double g_sampleEnd = 0, g_hornRetry = 0;
bool g_hornTold = false;
Vehicle g_quiet;  // the car whose own horn we switched off
struct HornFile { std::wstring path; std::string name; };
std::vector<HornFile> g_hornFiles;
constexpr float kHornRange = 120.f;
bool soundReady() { return g_playAt && g_move && g_stopSound; }
std::wstring hornFolder() { return util::dataDir() + L"horns\\"; }
bool soundFile(const std::wstring& name) {
    const size_t dot = name.rfind(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring e = name.substr(dot);
    for (wchar_t& c : e) if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
    return e == L".wav" || e == L".mp3" || e == L".flac" || e == L".wma" || e == L".m4a" || e == L".aac";
}
void hornSilent() {
    if (g_hornSound > 0 && g_stopSound) g_stopSound(g_hornSound);
    g_hornSound = 0;
}
void sampleStop() {
    if (g_sample > 0 && g_stopSound) g_stopSound(g_sample);
    g_sample = 0;
}
void ownHornBack() {
    if (g_quiet.valid() && game::exists(g_quiet)) vh::invoke<void>(kHornEnabled, g_quiet, TRUE);
    g_quiet = Vehicle{};
}
std::vector<std::string> hornNames() {
    std::vector<std::string> n{"None"};
    for (const HornFile& f : g_hornFiles) n.push_back(f.name);
    return n;
}
constexpr const char* kHornPages[] = {"Driving Extras", "Boost & Tricks"};
void hornScan() {  // the one picked stays picked if its file is still there
    const std::wstring was = g_horn > 0 && g_horn <= int(g_hornFiles.size()) ? g_hornFiles[size_t(g_horn) - 1].path : std::wstring();
    std::vector<HornFile> found;
    WIN32_FIND_DATAW fd = {};
    const HANDLE h = FindFirstFileW((hornFolder() + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !soundFile(fd.cFileName)) continue;
            HornFile f{hornFolder() + fd.cFileName, util::toUtf8(fd.cFileName)};
            f.name.resize(f.name.rfind('.'));
            found.push_back(f);
        } while (FindNextFileW(h, &fd) && found.size() < 200);
        FindClose(h);
    }
    std::sort(found.begin(), found.end(), [](const HornFile& a, const HornFile& b) { return util::lower(a.name) < util::lower(b.name); });
    g_hornFiles = found;
    g_horn = 0;
    for (size_t i = 0; i < g_hornFiles.size(); ++i) if (!was.empty() && g_hornFiles[i].path == was) g_horn = int(i) + 1;
    const std::vector<std::string> names = hornNames();
    for (const char* page : kHornPages)
        if (const int p = pageOf(page); p >= 0)
            for (ui::Item& it : ui::get(p).items) if (it.i == &g_horn) it.opts = names;
}
void hornPicked() { hornSilent(); sampleStop(); if (!g_horn) ownHornBack(); g_hornRetry = 0; g_hornTold = false; }
void hornSample() {  // select on the row: hear it once
    sampleStop();
    if (g_hornFiles.empty()) return util::notify("Put sound files in the nocat\\horns folder first");
    if (!g_horn || g_horn > int(g_hornFiles.size())) return;
    if (!g_play || !g_stopSound) return util::notify("Sounds don't work with this launcher");
    g_sample = g_play(g_hornFiles[size_t(g_horn) - 1].path.c_str(), float(g_hornLoud) / 100.f, FALSE);
    g_sampleEnd = util::now() + 4.0;
    if (g_sample <= 0) util::notify("That file can't be played");
}
bool hasSiren(const Vehicle& v) {  // there the horn is the siren's switch: left alone
    static Vehicle s_v;
    static double s_next = 0;
    static bool s_has = false;
    if (s_v == v && util::now() < s_next) return s_has;
    s_v = v;
    s_next = util::now() + 1.0;
    s_has = yes(VEHICLE::IS_VEHICLE_SIREN_ON(v));
    uint32_t parts[700];
    const int n = std::min(::getVehicleParts(v, parts, 700), 700);
    for (int i = 0; i < n; ++i) for (uint32_t p : {0x4FD248B1u, 0xE98F6CA0u, 0xECEABCD5u}) s_has = s_has || parts[i] == p;  // the siren parts (siren.cpp)
    return s_has;
}
bool hornCar(const Vehicle& v) {
    const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
    if (m) for (const char* no : {"Planes", "Helicopters", "Trains"}) if (m->category.find(no) != std::string::npos) return false;
    return !hasSiren(v);
}
bool honking(const Vehicle& v) {
    if (game::nativeOk(kPedHonking) && yes(vh::invoke<BOOL>(kPedHonking, game::me()))) return true;
    if (ui::textInputActive() || ui::capturingKey() || ui::isOpen()) return false;
    util::Pad pad;
    const bool have = util::padState(&pad);
    // with nitrous on the car the same button fires it while you accelerate
    const bool gas = (have && pad.rightTrigger > 30) || ui::keyDown('W');
    if (gas && vshop::readSlot(v, 0xCF237743u) > 0) return false;
    return ui::keyDown('E') || (have && (pad.buttons & 0x0040));
}
void hornTick(double now) {
    if (g_sample > 0 && now > g_sampleEnd) sampleStop();
    if (!g_horn && !g_quiet.valid() && !g_hornSound) return;
    const bool want = g_horn > 0 && g_horn <= int(g_hornFiles.size()) && soundReady() && game::nativeOk(kHornEnabled) && game::driverSeat() && !vautodrive::active() && !ENTITY::IS_ENTITY_DEAD(game::me());
    const Vehicle v = want ? game::vehicle() : Vehicle{};
    if (!want || !game::exists(v) || !hornCar(v) || now < g_hornRetry) { hornSilent(); ownHornBack(); return; }
    static double s_again = 0;
    if (!(g_quiet == v) || now >= s_again) {  // again now and then: Smart Traffic gives cars their horn back
        if (!(g_quiet == v)) hornSilent(), ownHornBack();
        vh::invoke<void>(kHornEnabled, v, FALSE);
        g_quiet = v;
        s_again = now + 1.0;
    }
    if (!honking(v) || !(MISC::GET_FRAME_TIME() > 0.f)) return hornSilent();
    const Vector3 at = game::coords(v);
    if (g_hornSound > 0) { g_move(g_hornSound, at); return; }
    g_hornSound = g_playAt(g_hornFiles[size_t(g_horn) - 1].path.c_str(), at, kHornRange, float(g_hornLoud) / 100.f, TRUE);
    if (g_hornSound > 0) return;
    g_hornSound = 0;
    g_hornRetry = now + 5.0;  // the car's own horn works meanwhile
    char why[160] = "";
    if (g_soundError) g_soundError(why, int(sizeof why));
    util::log("tune: the horn file can't be played: %s", why);
    if (!g_hornTold) util::notify("That horn file can't be played");
    g_hornTold = true;
}
void hornOff() { g_horn = 0; hornSilent(); sampleStop(); ownHornBack(); }
void hornRows() {
    CreateDirectoryW(hornFolder().c_str(), nullptr);
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
        get(g_playAt, "audioPlayAt"); get(g_play, "audioPlay"); get(g_move, "audioMove"); get(g_stopSound, "audioStop"); get(g_soundError, "audioError");
    }
    if (!soundReady()) return util::log("tune: this ViceHook plays no sounds at a place: no Custom Horn");
    hornScan();
    for (const char* page : kHornPages) {
        const int p = pageOf(page);
        if (p < 0) { util::log("tune: no page %s", page); continue; }
        const bool first = page == kHornPages[0];  // the one that is remembered
        addAfter(ui::get(p), "Boost Strength", [first](ui::Menu& m) {
            m.list("Custom Horn", &g_horn, hornNames(), "Your own horn: put WAV, MP3, FLAC, WMA, M4A or AAC files in the nocat\\horns folder. Select plays it.", [] { hornPicked(); }).onEnter([] { hornSample(); });
            if (!first) m.noSave();
            m.integer("Horn Volume", &g_hornLoud, 10, 100, 10, "%d%%", "How loud your own horn is.");
            if (!first) m.noSave();
        });
    }
}
void hornPageTick() {  // new files show up when you open the page
    static int s_was = -1;
    const int at = ui::isOpen() ? ui::currentMenu() : -1;
    if (at == s_was) return;
    s_was = at;
    if (at >= 0) for (const char* page : kHornPages) if (ui::get(at).title == page) return hornScan();
}
