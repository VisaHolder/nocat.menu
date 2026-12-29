// Mute When Tabbed Out. leaverets-qol by leaveret, 682802b (MIT), src/background_eco.cpp, only its mute. A thread of its own looks
// which window is in front, because the game's scripts may stand still then. Windows keeps a program's mute for its next start, so a
// small file says that it's ours: after a game that ended while muted, the next one unmutes.
bool g_muteOn = false, g_muteRuns = false;
HANDLE g_muteThread = nullptr, g_muteStop = nullptr;
std::atomic<int> g_muted{0};         // how many of the game's sounds are muted by us
std::atomic<bool> g_muteLeft{false}; // the last game ended while muted and its mute isn't undone yet
std::atomic<bool> g_muteAsIf{false}; // a test: as if another window were in front
std::wstring muteFile() { return util::dataDir() + L"muted"; }

template <class T> struct Com {  // lets go of what it holds
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T* operator->() const { return p; }
    void** out() { return reinterpret_cast<void**>(&p); }
};
struct Muted { ISimpleAudioVolume* vol; IUnknown* who; };
template <class F> void eachSound(F&& f) {  // the game's own sounds in Windows' volume mixer
    Com<IMMDeviceEnumerator> all;
    Com<IMMDevice> out;
    Com<IAudioSessionManager2> mixer;
    Com<IAudioSessionEnumerator> list;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), all.out())) || !all.p) return;
    if (FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, &out.p)) || !out.p) return;
    if (FAILED(out->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, mixer.out())) || !mixer.p) return;
    if (FAILED(mixer->GetSessionEnumerator(&list.p)) || !list.p) return;
    int n = 0;
    if (FAILED(list->GetCount(&n))) return;
    for (int i = 0; i < n; ++i) {
        Com<IAudioSessionControl> one;
        Com<IAudioSessionControl2> more;
        DWORD pid = 0;
        if (FAILED(list->GetSession(i, &one.p)) || !one.p || FAILED(one->QueryInterface(__uuidof(IAudioSessionControl2), more.out())) || !more.p) continue;
        if (FAILED(more->GetProcessId(&pid)) || pid != GetCurrentProcessId()) continue;
        Com<ISimpleAudioVolume> vol;
        if (SUCCEEDED(one->QueryInterface(__uuidof(ISimpleAudioVolume), vol.out())) && vol.p) f(vol);
    }
}
void muteAll(std::vector<Muted>* mine) {  // those that aren't muted already; new ones too when it's called again
    eachSound([mine](Com<ISimpleAudioVolume>& vol) {
        BOOL was = TRUE;
        IUnknown* who = nullptr;
        if (FAILED(vol->GetMute(&was)) || was || FAILED(vol->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(&who)))) return;
        for (const Muted& m : *mine) if (m.who == who) return void(who->Release());  // you turned it on again yourself
        if (mine->empty()) if (FILE* f = _wfopen(muteFile().c_str(), L"wb")) fclose(f);
        if (FAILED(vol->SetMute(TRUE, nullptr))) return void(who->Release());
        mine->push_back({vol.p, who});
        vol.p = nullptr;
    });
    g_muted = int(mine->size());
}
void unmuteAll(std::vector<Muted>* mine) {
    if (mine->empty()) return;
    for (const Muted& m : *mine) { m.vol->SetMute(FALSE, nullptr); m.vol->Release(); m.who->Release(); }
    mine->clear();
    g_muted = 0;
    DeleteFileW(muteFile().c_str());
}
bool inFront() {
    if (g_muteAsIf) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
DWORD WINAPI muteMain(void*) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::vector<Muted> mine;
    const auto undo = [] {  // the game may have no sound yet this early: again until it has
        bool any = false;
        eachSound([&any](Com<ISimpleAudioVolume>& vol) { any = SUCCEEDED(vol->SetMute(FALSE, nullptr)) || any; });
        if (any) { DeleteFileW(muteFile().c_str()); g_muteLeft = false; }
    };
    if (g_muteLeft) undo();
    int away = 0, turn = 0;
    while (WaitForSingleObject(g_muteStop, 200) == WAIT_TIMEOUT) {
        if (!g_muteOn || inFront()) { away = 0; unmuteAll(&mine); if (g_muteLeft && ++turn % 5 == 0) undo(); continue; }
        if (++away == 2 || away % 10 == 0) muteAll(&mine);  // not for the moment a window takes to change
    }
    unmuteAll(&mine);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
void muteOff() {
    if (!g_muteRuns) return;
    SetEvent(g_muteStop);
    if (WaitForSingleObject(g_muteThread, 3000) == WAIT_OBJECT_0) { CloseHandle(g_muteThread); CloseHandle(g_muteStop); }
    else util::log("screen: the mute thread takes long to end");
    g_muteThread = g_muteStop = nullptr;
    g_muteRuns = false;
}
void muteStart() {
    g_muteLeft = GetFileAttributesW(muteFile().c_str()) != INVALID_FILE_ATTRIBUTES;
    g_muteStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_muteThread = g_muteStop ? CreateThread(nullptr, 0, &muteMain, nullptr, 0, nullptr) : nullptr;
    if (g_muteThread) { g_muteRuns = true; return; }
    if (g_muteStop) CloseHandle(g_muteStop);
    g_muteStop = nullptr;
    g_muteOn = false;
}
void muteLoad() {  // Settings isn't a page Remember Options looks at
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_muteOn = ini.geti("mute_tabbed_out", 0) != 0;
    if (!g_muteOn && GetFileAttributesW(muteFile().c_str()) != INVALID_FILE_ATTRIBUTES) muteStart();  // only to undo the last game's; tick() ends it
}
void muteSave() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    ini.seti("mute_tabbed_out", g_muteOn);
    ini.save(util::dataDir() + L"settings.ini", nullptr);
}
