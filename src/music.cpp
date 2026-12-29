// Kerosene - Radio (main menu): your own music while you play. The songs in Kerosene\music (mp3, m4a, aac, wav, flac,
// wma, mp4, in folders too) play through Windows' Media Foundation, in vehicles or everywhere, with the car's own radio kept
// quiet meanwhile. Play / pause, songs, volume and shuffle from the menu; Key Bindings can put any of them on a key.
// Taken from Kerosene PR #166 by akarakalp (849bdc3, MIT). Its Spotify / Browser source is left out: it needs the
// C++/WinRT headers, which MinGW doesn't have.
//
// How it works:
//   - a player thread of its own owns the Media Foundation media engine (audio only) and does every call on it; the UI
//     fiber only says what it wants (playing or not, the volume, a skip) and reads what plays, both under a mutex;
//   - the UI fiber decides whether to play: Radio on, a song in the folder, the game running and in front (its clock
//     moves, as vehicles.cpp reads it), and in a vehicle unless Play is Everywhere. Out of the car or in the pause menu
//     the song pauses and goes on from there;
//   - the car's radio: _SET_ENTITY_RADIO_VOLUME (0x3ABE57D595F9AD3F) on the vehicle you're in, 0 while your music plays
//     in it and back to 1 after (that vehicle, also once you've left it);
//   - the thread holds its own reference to Kerosene.asi (as pads.cpp's HID reader does) and stops with the Radio, when
//     the UI fiber hasn't asked for it for 5 seconds (a hot reload, a long loading screen: the song goes on from there
//     afterwards) or when another copy runs the game. It sleeps until something is wanted or half a second passed.
// With the Radio off there's no thread, no lock and no native call.
// Settings are rows of the page: Remember Options keeps them between sessions.
#include "kerosene.h"

#include <atomic>
#include <mutex>
#include <random>

#if defined(_WIN32) && defined(NOCAT_SEH)
#include <mfapi.h>
#include <audiosessiontypes.h>
#include <mfmediaengine.h>
#include <propkey.h>
#include <propsys.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <shlobj.h>
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "shell32.lib")
#define KEROSENE_RADIO_MF 1
#else
#define KEROSENE_RADIO_MF 0
#endif

namespace music {
namespace {

// ---- what the page holds ------------------------------------------------------------------------------------------
bool g_on = false;           // Radio
int g_volume = 60;           // 0..100
bool g_shuffle = true;
int g_where = 0;             // 0 in vehicles, 1 everywhere
bool g_quietCar = true;      // Silence the Car Radio
bool g_songNotes = true;     // Song Notifications
bool g_outside = true;       // Hear It Outside the Car
float g_range = 35.0f;       // metres until it is gone
bool g_userPaused = false;   // Play / Pause
int g_page = -1;

// ---- between the UI fiber and the player thread -------------------------------------------------------------------
struct Shared {
    std::mutex mu;
    // wanted (UI fiber)
    bool on = false;         // the Radio is on; off: everything is put back and the thread ends
    bool play = false;
    float volume = 0.6f;
    float gain = 1.0f;       // outside the car: by distance (0..1)
    float balance = 0.0f;    // outside the car: left -1 .. right 1, from where the car is on screen
    bool shuffle = true;
    int skip = 0;            // +1 next, -1 previous (added up until the thread takes them)
    bool rescan = false;
    // what plays (player thread)
    std::wstring folder;     // Kerosene\music
    int songs = 0;
    std::string title, artist;
    double pos = 0, len = 0;
    unsigned seq = 0;        // changes with every new song
    bool playing = false;
    std::string error;       // the last song that wouldn't play
    std::wstring resume;     // the song and place the thread left off at, for the next one
    double resumeAt = 0;
    std::vector<std::string> logs;  // the player thread's log lines, written by the UI fiber (util::log is the fiber's)
};
Shared g_sh;
std::atomic<bool> g_end{false};  // off(): this copy of Kerosene is done with the Radio (its setting stays)
std::atomic<bool> g_running{false}, g_failedStart{false};  // failedStart: no player on this Windows, until the Radio is switched on again
std::atomic<unsigned long long> g_wanted{0};  // GetTickCount64 of the UI fiber's last tick that wanted the thread

void logLater(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_sh.mu);
    if (g_sh.logs.size() < 50) g_sh.logs.push_back(line);
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

#if KEROSENE_RADIO_MF
// ---- the player thread ----------------------------------------------------------------------------------------------
HANDLE g_wake = nullptr;  // a change of what's wanted: the thread looks at once
std::atomic<int> g_event{0};  // the media engine's last event the thread cares about (1 ended, 2 error, 3 can play)

class Notify : public IMFMediaEngineNotify {
public:
    STDMETHODIMP QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMFMediaEngineNotify)) {
            *out = static_cast<IMFMediaEngineNotify*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++m_refs; }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG r = --m_refs;
        if (!r) delete this;
        return r;
    }
    STDMETHODIMP EventNotify(DWORD event, DWORD_PTR, DWORD) override {
        if (event == MF_MEDIA_ENGINE_EVENT_ENDED) g_event = 1;
        else if (event == MF_MEDIA_ENGINE_EVENT_ERROR) g_event = 2;
        else if (event == MF_MEDIA_ENGINE_EVENT_CANPLAY) g_event = 3;
        else return S_OK;
        if (g_wake) SetEvent(g_wake);
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
};

bool isSong(const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = name.substr(dot + 1);
    for (auto& c : ext) c = wchar_t(towlower(c));
    return ext == L"mp3" || ext == L"m4a" || ext == L"aac" || ext == L"wav" || ext == L"flac" || ext == L"wma" ||
           ext == L"mp4";  // a video file: only its sound plays (the engine is audio only)
}

void scan(const std::wstring& dir, std::vector<std::wstring>& out, int depth) {
    if (depth > 4 || out.size() >= 5000) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) scan(dir + n + L"\\", out, depth + 1);
        else if (isSong(n)) out.push_back(dir + n);
    } while (FindNextFileW(h, &fd) && out.size() < 5000);
    FindClose(h);
}

// Title and artist from the file's tags (Windows' own property handlers), else the file name.
void tags(const std::wstring& path, std::string* title, std::string* artist) {
    title->clear();
    artist->clear();
    IPropertyStore* ps = nullptr;
    if (SUCCEEDED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&ps))) && ps) {
        PROPVARIANT v;
        PropVariantInit(&v);
        if (SUCCEEDED(ps->GetValue(PKEY_Title, &v)) && v.vt == VT_LPWSTR && v.pwszVal) *title = narrow(v.pwszVal);
        PropVariantClear(&v);
        if (SUCCEEDED(ps->GetValue(PKEY_Music_Artist, &v))) {
            PWSTR s = nullptr;
            if (SUCCEEDED(PropVariantToStringAlloc(v, &s)) && s) {
                *artist = narrow(s);
                CoTaskMemFree(s);
            }
        }
        PropVariantClear(&v);
        ps->Release();
    }
    if (title->empty()) {
        std::wstring n = path.substr(path.find_last_of(L'\\') + 1);
        const size_t dot = n.find_last_of(L'.');
        if (dot != std::wstring::npos) n.resize(dot);
        *title = narrow(n);
    }
}

struct Player {
    IMFMediaEngine* engine = nullptr;
    IMFMediaEngineEx* engineEx = nullptr;  // left / right balance (Windows 8 and later)
    std::vector<std::wstring> files;
    std::vector<int> order;   // play order: indexes into files
    int at = -1;              // place in order
    bool shuffle = true;
    bool loaded = false;      // a song is set on the engine
    int failsInRow = 0;
    bool stuck = false;       // no file here plays: wait for a new list, a skip or the Radio's Play
    unsigned seq = 0;
    std::wstring folder;
    std::mt19937 rng{std::random_device{}()};  // a new order each time (rand() starts the same in every new thread)
    std::wstring resume;      // to go on with: this song, from this place
    double resumeAt = 0;

    std::wstring current() const {
        return at >= 0 && at < int(order.size()) ? files[size_t(order[size_t(at)])] : std::wstring();
    }

    void makeOrder() {
        order.resize(files.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
        if (shuffle)
            std::shuffle(order.begin(), order.end(), rng);
    }

    // A new list from the folder: the song playing keeps going (its place moves with it).
    void rescan() {
        std::vector<std::wstring> now;
        scan(folder, now, 0);
        std::sort(now.begin(), now.end());
        if (now == files) return;
        const std::wstring cur = current();
        files = std::move(now);
        stuck = false;
        makeOrder();
        at = -1;
        for (size_t i = 0; i < order.size(); ++i)
            if (files[size_t(order[i])] == cur) at = int(i);
        if (at < 0) loaded = false;
        logLater(util::fmt("music: %d song(s) in the music folder", int(files.size())));
    }

    bool load(int place) {
        if (order.empty()) return false;
        at = (place % int(order.size()) + int(order.size())) % int(order.size());
        const std::wstring& path = files[size_t(order[size_t(at)])];
        g_event = 0;  // an event of the song before isn't this one's
        BSTR url = SysAllocString(path.c_str());
        const HRESULT hr = engine->SetSource(url);
        SysFreeString(url);
        loaded = SUCCEEDED(hr);
        stuck = false;
        if (!loaded) g_event = 2;  // counted and skipped like a file that fails later
        std::string t, a;
        tags(path, &t, &a);
        {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            g_sh.title = t;
            g_sh.artist = a;
            g_sh.pos = 0;
            g_sh.len = 0;
            g_sh.seq = ++seq;
        }
        return loaded;
    }
};

// mfplat.dll by name: Windows' N editions don't have it, and linked in it would keep all of Kerosene from loading there.
struct MediaFoundation {
    HRESULT(WINAPI* startup)(ULONG, DWORD) = nullptr;
    HRESULT(WINAPI* shutdown)() = nullptr;
    HRESULT(WINAPI* attributes)(IMFAttributes**, UINT32) = nullptr;
    bool start() {
        HMODULE m = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!m) return false;
        startup = reinterpret_cast<decltype(startup)>(reinterpret_cast<void*>(GetProcAddress(m, "MFStartup")));
        shutdown = reinterpret_cast<decltype(shutdown)>(reinterpret_cast<void*>(GetProcAddress(m, "MFShutdown")));
        attributes = reinterpret_cast<decltype(attributes)>(reinterpret_cast<void*>(GetProcAddress(m, "MFCreateAttributes")));
        return startup && shutdown && attributes && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE));
    }
};

void run(Player& p) {
    MediaFoundation mf;
    if (!mf.start()) {
        logLater("music: Windows' Media Foundation isn't there or didn't start (an N edition needs the Media Feature Pack)");
        g_failedStart = true;
        return;
    }
    IMFMediaEngineClassFactory* factory = nullptr;
    IMFAttributes* attrs = nullptr;
    Notify* notify = new Notify();
    if (SUCCEEDED(CoCreateInstance(CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(mf.attributes(&attrs, 2))) {
        attrs->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, notify);
        attrs->SetUINT32(MF_MEDIA_ENGINE_AUDIO_CATEGORY, AudioCategory_GameMedia);
        factory->CreateInstance(MF_MEDIA_ENGINE_AUDIOONLY, attrs, &p.engine);
    }
    if (attrs) attrs->Release();
    if (factory) factory->Release();
    if (!p.engine) {
        logLater("music: Windows' media engine couldn't be made");
        notify->Release();
        mf.shutdown();
        g_failedStart = true;
        return;
    }
    p.engine->QueryInterface(IID_PPV_ARGS(&p.engineEx));
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        p.folder = g_sh.folder;
        p.shuffle = g_sh.shuffle;
        p.resume = g_sh.resume;
        p.resumeAt = g_sh.resumeAt;
    }
    CreateDirectoryW(p.folder.c_str(), nullptr);
    p.rescan();
    for (size_t i = 0; i < p.order.size() && !p.resume.empty(); ++i)
        if (p.files[size_t(p.order[i])] == p.resume) p.at = int(i);
    if (p.at < 0) p.resume.clear();
    unsigned long long nextScan = GetTickCount64() + 10000;
    float lastVolume = -1.0f, lastBalance = 0.0f;
    bool active = true, wasPlay = false;

    for (;;) {
        WaitForSingleObject(g_wake, active ? 100 : 500);
        const unsigned long long t = GetTickCount64();
        // The UI fiber stopped asking (a loading screen, the game gone): silent; for long, or another copy now: end.
        const unsigned long long quiet = t - g_wanted.load();
        if (g_end.load() || instance::otherCopyOwns() || quiet > 5000) break;
        bool play, rescan;
        float volume, balance;
        int skip;
        bool shuffle;
        {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            if (!g_sh.on) break;
            play = g_sh.play && quiet < 700;
            volume = g_sh.volume * g_sh.gain;
            balance = g_sh.balance;
            skip = g_sh.skip;
            g_sh.skip = 0;
            rescan = g_sh.rescan;
            g_sh.rescan = false;
            shuffle = g_sh.shuffle;
        }
        active = play;
        if (shuffle != p.shuffle) {
            p.shuffle = shuffle;
            const std::wstring cur = p.current();
            p.makeOrder();
            for (size_t i = 0; i < p.order.size(); ++i)
                if (p.files[size_t(p.order[i])] == cur) p.at = int(i);
        }
        if (rescan || t >= nextScan) {
            p.rescan();
            nextScan = t + 10000;
        }
        if (volume != lastVolume) p.engine->SetVolume(lastVolume = volume);
        if (p.engineEx && balance != lastBalance) p.engineEx->SetBalance(lastBalance = balance);

        // Song ended, failed, or a skip asked for.
        const int ev = g_event.exchange(0);
        if (ev == 3) {
            p.failsInRow = 0;
            if (!p.resume.empty() && p.current() == p.resume && p.resumeAt > 1.0) p.engine->SetCurrentTime(p.resumeAt);
            p.resume.clear();
        }
        if (ev == 2) {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            g_sh.error = g_sh.title;
        }
        if (ev == 2 && ++p.failsInRow >= std::max(3, int(p.files.size()))) {
            p.loaded = false;
            p.stuck = true;
            p.failsInRow = 0;
            p.at = -1;
        } else if (ev == 1 || ev == 2) {
            p.load(p.at + 1);
        }
        if (skip > 0) p.load(p.at + 1);
        if (skip < 0) {
            if (p.loaded && p.engine->GetCurrentTime() > 3.0) p.engine->SetCurrentTime(0.0);
            else p.load(p.at - 1);
        }
        if (play && !wasPlay) p.stuck = false;
        wasPlay = play;
        if (play && !p.loaded && !p.stuck && !p.files.empty()) p.load(p.at < 0 ? 0 : p.at);

        const bool paused = p.engine->IsPaused() != FALSE;
        if (play && p.loaded && paused) p.engine->Play();
        if ((!play || !p.loaded) && !paused) p.engine->Pause();

        {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            g_sh.songs = int(p.files.size());
            g_sh.playing = play && p.loaded;
            if (p.loaded) {
                const double pos = p.engine->GetCurrentTime(), len = p.engine->GetDuration();
                g_sh.pos = pos == pos ? pos : 0;
                g_sh.len = (len == len && len < 1e9) ? len : 0;
            }
            if (p.files.empty()) {
                g_sh.title.clear();
                g_sh.artist.clear();
            }
        }
    }
    {
        const double pos = p.loaded ? p.engine->GetCurrentTime() : 0;
        std::lock_guard<std::mutex> lk(g_sh.mu);
        g_sh.resume = p.current(), g_sh.resumeAt = pos == pos ? pos : 0;
    }
    p.engine->Pause();
    p.engine->Shutdown();
    if (p.engineEx) p.engineEx->Release();
    p.engine->Release();
    p.engine = nullptr;
    notify->Release();
    mf.shutdown();
}

DWORD guardedRun(Player& p) {
    NC_TRY {
        run(p);
        return 0;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        return seh::lastCode();
    }
}

DWORD WINAPI threadMain(void* self) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    DWORD code = 0;
    // After a plugin reload the old copy's thread may still be playing: this one starts after it.
    HANDLE turn = CreateMutexW(nullptr, FALSE, (L"Local\\nocat.menu.Music-" + std::to_wstring(GetCurrentProcessId())).c_str());
    const DWORD got = turn ? WaitForSingleObject(turn, 5000) : WAIT_FAILED;
    {
        Player p;
        code = guardedRun(p);
    }
    if (got == WAIT_OBJECT_0 || got == WAIT_ABANDONED) ReleaseMutex(turn);
    if (turn) CloseHandle(turn);
    if (code) logLater(util::fmt("music: the player stopped (exception 0x%08lX)", static_cast<unsigned long>(code)));
    if (com) CoUninitialize();
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        g_sh.playing = false;
    }
    g_running.store(false);
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);  // Kerosene.asi unloads now if it was unloaded meanwhile
    return 0;
}

void ensureThread() {
    g_wanted.store(GetTickCount64());
    if (g_running.load() || g_failedStart.load() || instance::otherCopyOwns()) return;
    if (!g_wake) g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);  // kept: one for this copy's life
    HMODULE self = nullptr;  // the thread's own reference to Kerosene.asi
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &self)) {
        g_failedStart = true;
        return;
    }
    g_running.store(true);
    HANDLE t = CreateThread(nullptr, 0, threadMain, self, 0, nullptr);
    if (!t) {
        g_running.store(false);
        g_failedStart = true;
        FreeLibrary(self);
        logLater("music: the player thread couldn't start");
        return;
    }
    CloseHandle(t);
}
void wakeThread() { if (g_wake) SetEvent(g_wake); }

void openFolder() {
    std::wstring dir;
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        dir = g_sh.folder;
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    const auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    util::notify(r > 32 ? "The music folder is open on the desktop (Alt+Tab)" : "Windows couldn't open the music folder");
}
#else  // tests/sim: no sound
void ensureThread() {}
void wakeThread() {}
void openFolder() {}
#endif

// ---- the game side (UI fiber) ---------------------------------------------------------------------------------------
constexpr uint64_t kSetEntityRadioVolume = 0x3ABE57D595F9AD3Full;  // _SET_ENTITY_RADIO_VOLUME(entity, volume, bool)
Vehicle g_lastCar{};        // the car your music last played in (heard from outside)
Vehicle g_quietVeh{};       // the vehicle whose radio we turned down
double g_quietAgain = 0.0;  // the game can set it back: again now and then
int g_lastTimer = 0;
int g_stillFrames = 0;      // frames the game's clock hasn't moved: the pause menu
unsigned g_seenSeq = 0;
double g_errorShown = 0.0;

void setCarRadio(const Vehicle& v, float volume) {
    if (game::exists(v)) vh::invoke<void>(kSetEntityRadioVolume, v, volume, FALSE);
}

bool gameFront() {
#if !KEROSENE_RADIO_MF
    return true;
#endif
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

std::string songText() {
    std::lock_guard<std::mutex> lk(g_sh.mu);
    if (g_sh.title.empty()) return "-";
    return g_sh.artist.empty() ? g_sh.title : g_sh.title + " - " + g_sh.artist;
}

std::string mmss(double s) {
    const int t = int(s + 0.5);
    return util::fmt("%d:%02d", t / 60, t % 60);
}

std::string stateText() {
    std::lock_guard<std::mutex> lk(g_sh.mu);
    if (!g_on) return i18n::tr("Off");
    if (g_failedStart.load()) return i18n::tr("Windows' media player isn't available");
    if (!g_sh.songs) return i18n::tr("No songs");
    if (g_userPaused) return i18n::tr("Paused");
    if (!g_sh.playing) return i18n::tr(g_where == 0 ? "Waiting for a vehicle" : "Waiting");
    return g_sh.len > 0 ? i18n::tr("Playing") + " " + mmss(g_sh.pos) + " / " + mmss(g_sh.len) : i18n::tr("Playing");
}

void skip(int dir) {
    if (!g_on) return (void)util::notify("Turn My Music on first");
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        g_sh.skip += dir;
    }
    wakeThread();
}

void copySettingsLocked() {
    g_sh.volume = std::clamp(g_volume, 0, 100) / 100.0f;
    g_sh.shuffle = g_shuffle;
}

void pushSettings() {
    std::lock_guard<std::mutex> lk(g_sh.mu);
    copySettingsLocked();
}

void build(ui::Menu& m) {
    m.toggle("My Music", &g_on, "Plays the songs in your music folder (mp3, m4a, aac, wav, flac, wma, mp4; folders too). "
             "Press Open Music Folder below to put songs in.", [] {
         if (g_on) g_userPaused = false;
     });
    m.info("Status", "Plays in vehicles (or everywhere, see Play); out of the car and in the pause menu it waits and goes "
           "on from there.", [] { return stateText(); });
    m.info("Now Playing", "From the song's tags, else its file name.", [] { return songText(); });
    m.action("Play / Pause", "Pauses your music, or plays it again.", [] {
         if (!g_on) { g_on = true; g_userPaused = false; return; }
         g_userPaused = !g_userPaused;
     }).val([] { return g_on ? i18n::tr(g_userPaused ? "Paused" : "Playing") : std::string(); });
    m.action("Next Song", "Skips to the next song.", [] { skip(1); });
    m.action("Previous Song", "Back to the previous song (or the start of this one, after 3 seconds).", [] { skip(-1); });
    m.integer("Volume", &g_volume, 0, 100, 5, "%d", "Your music's volume (Windows' own volume for the game counts too).",
              [] { pushSettings(); });
    m.toggle("Shuffle", &g_shuffle, "The songs in a random order; off, by name (folder by folder).", [] { pushSettings(); });
    m.list("Play", &g_where, {i18n::tr("In Vehicles"), i18n::tr("Everywhere")},
           "In Vehicles: your music is the car radio. Everywhere: on foot too.");
    m.toggle("Mute the Car Radio", &g_quietCar, "While your music plays in a vehicle, its own radio is turned down "
             "(back up once your music stops or you get out).");
    m.toggle("Hear It Outside the Car", &g_outside, "Get out and your music goes on from the car, like a car radio: "
             "quieter as you walk away (gone at the range), from its side. With Play: In Vehicles.");
    m.real("Outside Range", &g_range, 10.0f, 100.0f, 5.0f, "%.0f m", "How far from the car you still hear it.");
    m.toggle("Song Notifications", &g_songNotes, "A notification with each new song.");
    m.info("Songs", "Songs found in the music folder (looked at again every 10 seconds).", [] {
         std::lock_guard<std::mutex> lk(g_sh.mu);
         return std::to_string(g_sh.songs);
     });
    m.action("Open Music Folder", "Opens the folder on the desktop: put your songs there, they show up in a few seconds.", [] { openFolder(); });
}

}  // namespace

int buildMenu() {
    util::onPluginUnload(&off);  // the vehicle's own radio back before a reload
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        g_sh.folder = util::dataDir() + L"music\\";
    }
    g_page = ui::create("My Music", nullptr);
    ui::get(g_page).rebuild = build;
    return g_page;
}

void vehicleRadioBack() {
    if (g_quietVeh.valid()) setCarRadio(g_quietVeh, 1.0f);
    g_quietVeh = g_lastCar = Vehicle{};
    g_stillFrames = 0;
}
// Also ViceHook's unload handler, which may not wait: no lock here, the player thread sees g_end.
void off() {
    g_end = true;
    wakeThread();
    vehicleRadioBack();
}
void reset() { g_on = false; }  // the next tick puts everything back

void tick(double now) {
    if (g_page < 0 || g_end.load()) return;
    // No per-frame game queries or shared locks while disabled. Stop once on the falling edge.
    static bool wasOn = false;
    if (!g_on) {
        if (!wasOn) return;
        wasOn = false;
        {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            g_sh.on = g_sh.play = false;
            g_sh.skip = 0;
        }
        wakeThread();
        return vehicleRadioBack();
    }
    if (!wasOn) g_failedStart = false;  // switched on: try again
    wasOn = true;
    // The pause menu: the game's clock stands.
    const int timer = MISC::GET_GAME_TIMER();
    g_stillFrames = timer == g_lastTimer ? g_stillFrames + 1 : 0;
    g_lastTimer = timer;
    const bool paused = g_stillFrames >= 3;
    const Vehicle v = game::vehicle();
    const bool inVeh = v.valid() && game::exists(v);
    // Out of the car: your music goes on from it, quieter with the distance and from its side of the screen, as the
    // game's own car radios sound (In Vehicles only; Everywhere plays on foot as in the car).
    if (inVeh) g_lastCar = v;
    float gain = 1.0f, balance = 0.0f;
    bool fromCar = false;
    if (!inVeh && g_where == 0 && g_outside && g_lastCar.valid() && game::exists(g_lastCar)) {
        const Vector3 car = game::coords(g_lastCar), me = game::coords(game::me());
        const float d = game::dist(car, me);
        if (d < g_range) {
            fromCar = true;
            const float k = 1.0f - d / g_range;
            gain = 0.75f * k * k;  // a step outside is quieter than inside, then it fades away
            const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), f = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
            const float dx = car.x - cam.x, dy = car.y - cam.y, len = std::sqrt(dx * dx + dy * dy);
            const float rl = std::sqrt(f.x * f.x + f.y * f.y);
            if (len > 0.5f && rl > 0.01f) balance = std::clamp((dx * f.y - dy * f.x) / (len * rl), -1.0f, 1.0f) * 0.8f;
        }
    } else if (!inVeh && g_lastCar.valid() && !game::exists(g_lastCar)) {
        g_lastCar = Vehicle{};
    }
    const bool want = !g_userPaused && !paused && (g_where == 1 || inVeh || fromCar) && gameFront();
    std::vector<std::string> lines;
    bool playing, change;
    unsigned seq;
    {
        std::lock_guard<std::mutex> lk(g_sh.mu);
        lines.swap(g_sh.logs);
        copySettingsLocked();
        change = g_sh.play != want;
        g_sh.on = true;
        g_sh.gain = gain;
        g_sh.balance = balance;
        g_sh.play = want;
        playing = g_sh.playing;
        seq = g_sh.seq;
    }
    ensureThread();
    if (change) wakeThread();
    for (const auto& l : lines) util::log("%s", l.c_str());
    // The car's own radio.
    const Vehicle car = inVeh ? v : g_lastCar;
    const bool quiet = g_quietCar && want && playing && (inVeh || fromCar);
    if (quiet && (car != g_quietVeh || now >= g_quietAgain)) {
        if (g_quietVeh.valid() && car != g_quietVeh) setCarRadio(g_quietVeh, 1.0f);
        setCarRadio(car, 0.0f);
        g_quietVeh = car;
        g_quietAgain = now + 1.0;
    } else if (!quiet && g_quietVeh.valid()) {
        setCarRadio(g_quietVeh, 1.0f);
        g_quietVeh = Vehicle{};
    }
    // A new song.
    if (seq != g_seenSeq) {
        g_seenSeq = seq;
        if (g_songNotes && playing) util::toast("%s: %s", i18n::tr("Now Playing").c_str(), songText().c_str());
    }
    if (g_page >= 0 && ui::isOpen() && ui::currentMenu() == g_page && now > g_errorShown) {
        std::string err;
        {
            std::lock_guard<std::mutex> lk(g_sh.mu);
            err.swap(g_sh.error);
        }
        if (!err.empty()) {
            util::notify(i18n::tr("Windows can't play %s, skipped").c_str(), err.c_str());
            g_errorShown = now + 3.0;
        }
    }
}

}  // namespace music
