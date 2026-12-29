// carview.cpp: see carview.h. Our own code (nocat.menu). Uses carbuild.h / ncar.h (render\parts\cpp, MIT parts noted
// there) and the renderer's CarRender (render\renderer\src). One worker thread; nothing here runs on the game's threads
// but show(), hide(), prepare() and shutdown(), which only set a few values and draw one image.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "carview.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>
#include "car_render.h"
#include "carbuild.h"
#include "carview_paint.h"

namespace carview {
namespace {
constexpr double kFrameMs = 1000.0 / 60;  // at most 60 pictures a second
constexpr double kTurnMs = 9000;          // a full turn
constexpr double kAliveMs = 500;          // show() not called for this long: the window is shut
constexpr double kLingerMs = 0;           // the thread and its device outlive the window by this (none: nothing runs while it is shut)
constexpr double kSettleMs = 120;         // a car passed over in the list isn't built or loaded
constexpr double kSettleCachedMs = 30;    // the same for a car whose file is made already (it loads in about 0.1 s)
constexpr double kResizeMs = 300;         // a new window size is taken once it holds this long
constexpr float kBudgetMs = 1.0f;         // graphics card time for one picture
constexpr double kMaxPixels = 1.6e6;      // the biggest picture, any shape (about 100 MB of targets: 150 MB of video memory with a car)
enum State { Closed = 0, Loading = 1, Turning = 2, Failed = 3 };

double clockMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// Shared between the menu's threads and the worker. Made once and never freed: a worker that is still ending when the
// menu's DLL is detached keeps using it (it holds its own reference to the DLL, so the code stays mapped too).
struct Shared {
    std::mutex lock;  // guards everything below that isn't atomic; held only for copies
    Setup setup;
    Host host;
    bool hostSet = false;
    std::string line;
    uint64_t rev = 0;
    std::deque<std::string> ahead;  // prepare()
    std::string text;
    Stats stats;
    std::atomic<bool> open{false}, stop{false}, running{false};
    std::atomic<double> seen{-1e12};
    std::atomic<int> wantW{0}, wantH{0}, state{Closed}, tex{-1};
    std::atomic<uint64_t> pictured{0};  // the rev whose picture the texture holds now
    std::atomic<bool> spin{false};
    std::atomic<bool> anyPicture{false};  // the texture holds some car's picture (the one before, while the next one loads)
    std::atomic<const char*> phase{"none"};  // what the worker does now (tests)
};
Shared& g() { static Shared* s = new Shared; return *s; }

void say(const std::string& s) {
    Shared& G = g();
    Host h; { std::lock_guard<std::mutex> l(G.lock); G.text = s; h = G.host; }
    if (h.logLine) h.logLine(("carview: " + s).c_str());
}

Host viceHook() {  // ViceHook's exports; any of them missing (an old ViceHook): the window keeps its stock picture
    Host h;
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        auto get = [&](auto& to, const char* n) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, n))); };
        get(h.createTextureFromPixels, "createTextureFromPixels"); get(h.setTexturePixels, "setTexturePixels"); get(h.drawImage, "drawImage"); get(h.logLine, "logLine");
    }
    return h;
}
Host host() {
    Shared& G = g(); std::lock_guard<std::mutex> l(G.lock);
    if (!G.hostSet) G.host = viceHook(), G.hostSet = true;
    return G.host;
}

std::string utf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}
std::wstring wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
bool isFile(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
std::wstring folderOf(const std::wstring& p) { const size_t s = p.find_last_of(L"\\/"); return s == std::wstring::npos ? std::wstring() : p.substr(0, s); }

// The game's folder: the one set, else the folder of the module that holds the game (or the process' own file).
std::wstring gameFolder(const Setup& s) {
    if (!s.gameFolder.empty()) return s.gameFolder;
    std::vector<std::wstring> tries;
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
        using Base = void* (*)();
        if (const Base base = reinterpret_cast<Base>(reinterpret_cast<void*>(GetProcAddress(vh, "getGameBase")))) {
            HMODULE m = nullptr; wchar_t p[MAX_PATH * 2] = {};
            if (void* b = base()) if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(b), &m) && GetModuleFileNameW(m, p, MAX_PATH * 2)) tries.push_back(folderOf(p));
        }
    }
    wchar_t p[MAX_PATH * 2] = {};
    if (GetModuleFileNameW(nullptr, p, MAX_PATH * 2)) { tries.push_back(folderOf(p)); tries.push_back(folderOf(p) + L"\\game"); }
    for (const auto& t : tries) if (isFile(t + L"\\game_scarlett_master.exe") && isFile(t + L"\\levels.rpf")) return t;
    return std::wstring();
}

// ---- the car's file ---------------------------------------------------------------------------------------------------
struct Files {
    Setup setup;
    std::wstring game;
    std::unique_ptr<carbuild::Source> source;  // opened for the first build, let go when the builds are done
    double used = 0;

    bool gameStamp(uint64_t* size, uint64_t* stamp) const {  // what rpf9::File gives carbuild: the archive's size and time
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (game.empty() || !GetFileAttributesExW((game + L"\\levels.rpf").c_str(), GetFileExInfoStandard, &d)) return false;
        *size = uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow; *stamp = uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime;
        return true;
    }
    // The file for a saved line if it is made already, else empty (no building, no waiting: for the settle time).
    std::wstring madeFor(const std::string& line) const {
        if (!line.compare(0, 5, "file:")) return wide(line.substr(5));
        uint64_t size = 0, stamp = 0; if (!gameStamp(&size, &stamp)) return std::wstring();
        wchar_t name[40]; swprintf(name, 40, L"\\%016llx.ncar", (unsigned long long)ncar::mix(ncar::keyOf(line, size, stamp), paint::version()));
        const std::wstring path = setup.cacheFolder + name; return isFile(path) ? path : std::wstring();
    }
    // The files beside a car's file (<file>.json, <file>.shd) whose car's file is gone (ncar::trim takes only those)
    void sweep() const {
        WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((setup.cacheFolder + L"\\*.ncar.*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
        std::vector<std::wstring> gone;
        do { const std::wstring n = d.cFileName; const size_t k = n.find(L".ncar."); if (k != std::wstring::npos && !isFile(setup.cacheFolder + L"\\" + n.substr(0, k + 5))) gone.push_back(n); } while (FindNextFileW(h, &d));
        FindClose(h); for (const auto& n : gone) DeleteFileW((setup.cacheFolder + L"\\" + n).c_str());
    }
    // The file for a saved line, made when it isn't there. Empty, with WHY, when it can't be.
    std::wstring fileFor(const std::string& line, float* buildMs, std::string* why) {
        *buildMs = 0;
        if (!line.compare(0, 5, "file:")) return wide(line.substr(5));
        uint64_t size = 0, stamp = 0;
        if (!gameStamp(&size, &stamp)) { *why = "the game's files weren't found"; return std::wstring(); }
        const uint64_t key = ncar::mix(ncar::keyOf(line, size, stamp), paint::version());
        wchar_t name[40]; swprintf(name, 40, L"\\%016llx.ncar", (unsigned long long)key);
        const std::wstring path = setup.cacheFolder + name;
        { ncar::Model m; if (ncar::load(path, key, &m)) { ncar::touch(path); return path; } }
        // build it below normal priority (measured in game: no hitch; background mode took 3 s and gave 60 ms frames).
        // The archives are opened for it and closed after it (rpf9 reads them at low I/O priority).
        const double t0 = clockMs();
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        struct Back { Files* f; ~Back() { f->source.reset(); paint::close(); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); } } back{this};
        CreateDirectoryW(setup.cacheFolder.c_str(), nullptr);
        if (!source) {
            rpf9::Where kept; bool have = false;
            if (FILE* f = _wfopen((setup.cacheFolder + L"\\where.bin").c_str(), L"rb")) { have = fread(&kept, sizeof kept, 1, f) == 1; fclose(f); }
            auto s = std::make_unique<carbuild::Source>();
            if (!s->open(game, have ? &kept : nullptr, why)) return std::wstring();
            if (FILE* f = _wfopen((setup.cacheFolder + L"\\where.bin").c_str(), L"wb")) { fwrite(&s->where(), sizeof(rpf9::Where), 1, f); fclose(f); }
            source = std::move(s);
        }
        used = clockMs();
        ncar::Builder b; carbuild::Car car;
        if (!carbuild::build(*source, line, &b, &car, why)) return std::wstring();
        std::string side, paintWhy;  // paint's looks and the car's lights for the renderer, kept beside the file as <file>.json
        if (!paint::apply(*source, game, line, car, b, &side, &paintWhy) && paint::painted()) say("paint: " + paintWhy + " (plain materials)");
        DeleteFileW((path + L".json").c_str());
        if (!side.empty()) if (FILE* f = _wfopen((path + L".json.tmp").c_str(), L"wb")) { const bool ok = fwrite(side.data(), 1, side.size(), f) == side.size(); fclose(f); if (!ok || !MoveFileExW((path + L".json.tmp").c_str(), (path + L".json").c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW((path + L".json.tmp").c_str()); }
        if (!b.save(path, key)) { *why = "the car's file can't be written"; return std::wstring(); }
        ncar::trim(setup.cacheFolder, setup.cacheBytes, path.substr(path.find_last_of(L'\\') + 1)); sweep();
        *buildMs = float(clockMs() - t0);
        return path;
    }
};

// ---- the worker ------------------------------------------------------------------------------------------------------
float videoMbOf(int w, int h, uint64_t carBytes) {  // what our targets and the car hold, from their sizes in car_render.cpp
    const double px = double(w) * h;
    const double targets = px * (8 * 4 + 4 * 4 + 8 + 4 + 4);  // 4x RGBA16F samples, 4x depth, the sum, the picture, readback
    const double studio = 256.0 * 256 * 8 * 6 * 1.4 * 2 + 32.0 * 32 * 8 * 6;
    return float((targets + studio + double(carBytes)) / 1048576);
}
uint64_t carBytesOf(const std::string& info) {  // "N triangles, M vertices, ..." from CarRender::info()
    unsigned long long tris = 0, verts = 0;
    if (sscanf(info.c_str(), "%llu triangles, %llu vertices", &tris, &verts) != 2) return 0;
    return verts * (40 + 64) + tris * 12 + (16ull << 20);  // vertices and the shadowing per vertex, indices, textures (about)
}

struct Worker {
    Shared& G = g();
    Host h;
    Files files;
    std::unique_ptr<CarRender> render;
    bool targetsUp = false, loaded = false;
    int w = 0, h_ = 0, passes = 2;  // passes, frameMs and shrinkSteps follow `level`
    uint64_t shownRev = 0, failedRev = 0;
    std::string shownLine;
    double began = 0, due = 0, sizeSince = 0;
    int sizeW = 0, sizeH = 0;
    uint64_t carBytes = 0;
    std::vector<uint32_t> px;
    // Quality, best first: 4 passes (16 edge samples), 2, 1 (4 samples), then 15 pictures a second, and only then a smaller picture
    // (3/4, 9/16), which ViceHook stretches. Starts at 2 passes; a step down when the card's time over a game frame is over the
    // budget, a step up when the next better level would fit with room to spare (held 3 measurements, not within 5 s of a step down).
    struct Level { int passes; double frameMs; int shrink; };
    static constexpr int kLevels = 6;
    const Level levels[kLevels] = {{4, kFrameMs, 0}, {2, kFrameMs, 0}, {1, kFrameMs, 0}, {1, 2 * kFrameMs, 0}, {1, 2 * kFrameMs, 1}, {1, 2 * kFrameMs, 2}};
    int level = 1, roomFor = 0; double downAt = -1e9;
    int seen = 0; float sum = 0, drawSum = 0, handSum = 0; int shrinkSteps = 0; double frameMs = kFrameMs;
    int deviceFails = 0; double deviceRetry = 0;
    uint64_t pictures = 0; double fpsSince = 0; int fpsCount = 0, fps = 0;

    void publish(float buildMs = -1, float loadMs = -1) {
        std::lock_guard<std::mutex> l(G.lock);
        Stats& s = G.stats;
        s.state = G.state; s.width = w; s.height = h_; s.passes = passes; s.fps = fps; s.pictures = pictures; s.threadAlive = true;
        if (buildMs >= 0) s.buildMs = buildMs;
        if (loadMs >= 0) s.loadMs = loadMs;
        s.ownVideoMb = targetsUp ? videoMbOf(w, h_, loaded ? carBytes : 0) : (render ? 4.f : 0.f);
    }
    void clearTexture() {  // ViceHook's copy of the picture goes too
        const uint32_t none = 0;
        for (int t : {int(G.tex), back}) if (t >= 0 && h.setTexturePixels) h.setTexturePixels(t, &none, 1, 1);
        G.pictured = 0; G.anyPicture = false;
    }
    void rest() {
        if (render && (targetsUp || loaded)) render->rest();
        targetsUp = loaded = false; shownRev = 0; still = false;
        px.clear(); px.shrink_to_fit();
        clearTexture();
    }
    void pickSize(int* outW, int* outH) const {
        int ww = std::max(64, G.wantW.load()), hh = std::max(36, G.wantH.load());
        const float k = std::min(1.f, float(std::sqrt(kMaxPixels / (double(ww) * hh))));  // the window's own pixels, up to kMaxPixels
        ww = int(std::lround(ww * k)); hh = int(std::lround(hh * k));
        for (int s = 0; s < shrinkSteps; ++s) ww = ww * 3 / 4, hh = hh * 3 / 4;  // over budget: smaller, ViceHook stretches it
        *outW = std::max(64, (ww + 1) & ~1); *outH = std::max(36, (hh + 1) & ~1);
    }
    bool startDevice() {
        if (render) return true;
        if (deviceFails >= 3 || clockMs() < deviceRetry) return false;
        render = std::make_unique<CarRender>();
        CarRenderOptions o; pickSize(&o.width, &o.height); o.passes = passes;
        if (!render->start(o)) { say("no device: " + render->error()); render.reset(); ++deviceFails; deviceRetry = clockMs() + 5000; return false; }
        w = o.width; h_ = o.height; targetsUp = true; logQuality();
        return true;
    }
    void lost(const std::string& what) {  // the device is gone (a driver reset): start again a little later, three times at most
        say(what + ": " + (render ? render->error() : std::string()));
        render.reset(); targetsUp = loaded = still = false; shownRev = 0; ++deviceFails; deviceRetry = clockMs() + 2000;
        clearTexture();
        G.state = deviceFails >= 3 ? Failed : Loading;
    }
    float quickest = 1e9f;
    bool still = false; int stillW = 0, stillH = 0;  // a still picture of this car, at this size, is on screen
    int skip = 0;  // pictures right after a load or a resize aren't measured (the card is still busy with the upload)
    void adapt() {
        if (skip > 0) { --skip; drawSum = handSum = 0; return; }
        // the quickest of 24: the card's clock runs on while the game (or another program) has it, so a busy card makes a cheap
        // picture look dear. What it takes when nothing is in the way is its real cost, on a slow card too.
        const float took = render->gpuMs(); if (took > 0) quickest = std::min(quickest, took); ++seen;
        if (seen < 24) return;
        const float mean = quickest < 1e8f ? quickest : 0.f; quickest = 1e9f;
        char s[200]; snprintf(s, sizeof s, "%dx%d, %d passes, %.0f fps: card %.2f ms, worker %.2f ms draw + %.2f ms hand-over a picture", w, h_, passes, 1000.0 / frameMs, mean, drawSum / seen, handSum / seen);
        { std::lock_guard<std::mutex> l(G.lock); G.text = render->info() + "; " + s; G.stats.gpuMs = mean; G.stats.drawMs = drawSum / seen; G.stats.handMs = handSum / seen; }
        seen = 0; sum = drawSum = handSum = 0;
        // the card's time over one of the game's frames (60 a second): a picture every other frame at 30, every fourth at 15
        const float cost = mean * float(1000.0 / 60 / frameMs);
        const double now = clockMs();
        if (cost > kBudgetMs && level < kLevels - 1) { setLevel(level + 1, mean); downAt = now; roomFor = 0; }
        else if (level > 0) {
            const Level& a = levels[level], &b = levels[level - 1];
            const float next = cost * float(b.passes) / float(a.passes) * float(a.frameMs / b.frameMs) * (a.shrink > b.shrink ? 16.f / 9.f : 1.f);  // the better level's cost
            roomFor = next * 1.3f < kBudgetMs ? roomFor + 1 : 0;
            if (roomFor >= 3 && now - downAt > 5000) { setLevel(level - 1, mean); roomFor = 0; }
        }
    }
    void setLevel(int to, float mean) {
        level = to; const Level& l = levels[level];
        if (l.passes != passes) render->setPasses(passes = l.passes);
        frameMs = l.frameMs;
        if (l.shrink != shrinkSteps) { shrinkSteps = l.shrink; int a, b; pickSize(&a, &b); if (render->resize(a, b)) w = a, h_ = b, skip = 6; else lost("resize"); }
        logQuality(mean);
    }
    void logQuality(float mean = -1) {  // one line in ViceHook.log a change of level or size
        char s[200]; snprintf(s, sizeof s, "quality %d: %dx%d for a %dx%d window, %d passes (%d edge samples), %.0f pictures a second%s", level, w, h_, G.wantW.load(), G.wantH.load(), passes, passes * 4, 1000.0 / frameMs, mean >= 0 ? "" : "");
        std::string t = s; if (mean >= 0) { char c[48]; snprintf(c, sizeof c, " (card %.2f ms a picture)", mean); t += c; }
        if (t != lastQuality) lastQuality = t, say(t);
    }
    std::string lastQuality;
    int back = -1;  // the texture not on screen
    // Two textures in turn: ViceHook repaints only what changed in its list of things to draw, and new pixels in the same
    // texture are no change to it (the car stood still). The other texture's number is one.
    void handOver() {
        const double t0 = clockMs();
        for (uint32_t& c : px) if ((c >> 24) > 7 && !(c & 0x00FCFCFC)) c = (c & 0xFF000000) | 0x00040404;  // the overlay shows the game through pure black
        int t = back;
        if (t >= 0 && !(h.setTexturePixels && h.setTexturePixels(t, px.data(), w, h_))) t = -1;
        if (t < 0) t = h.createTextureFromPixels ? h.createTextureFromPixels(px.data(), w, h_) : -1;
        if (t >= 0) { back = G.tex; G.tex = t; }
        if (t >= 0) G.pictured = shownRev, G.anyPicture = true;
        handSum += float(clockMs() - t0);
    }

    void run() {
        h = host();
        { std::lock_guard<std::mutex> l(G.lock); files.setup = G.setup; }
        paint::setDataFolder(files.setup.dataFolder);
        files.game = gameFolder(files.setup);
        double closedSince = -1;
        while (!G.stop) {
            const double t = clockMs();
            if (!G.open || t - G.seen > kAliveMs) {
                if (G.open) G.open = false;
                if (targetsUp || loaded) { G.phase = "rest"; rest(); }
                G.phase = "closed";
                G.state = Closed;
                if (closedSince < 0) closedSince = t;
                std::string next; { std::lock_guard<std::mutex> l(G.lock); if (!G.ahead.empty()) next = G.ahead.front(), G.ahead.pop_front(); }
                if (!next.empty()) { float ms; std::string why; if (files.fileFor(next, &ms, &why).empty()) say("prepare: " + why); closedSince = clockMs(); continue; }
                if (t - closedSince > kLingerMs) break;
                publish();
                carPause(20);
                continue;
            }
            closedSince = -1;
            std::string line; uint64_t rev;
            { std::lock_guard<std::mutex> l(G.lock); line = G.line; rev = G.rev; }
            if (rev != shownRev || !loaded) {
                if (rev == failedRev) { G.state = Failed; publish(); carPause(20); continue; }
                G.state = Loading; G.pictured = 0;  // show() keeps the last picture (anyPicture) meanwhile: no flash of the stock one
                carPause(files.madeFor(line).empty() ? kSettleMs : kSettleCachedMs);
                { std::lock_guard<std::mutex> l(G.lock); if (G.rev != rev) continue; }
                float buildMs = 0; std::string why;
                G.phase = "file"; const std::wstring file = files.fileFor(line, &buildMs, &why);
                if (G.stop) break;
                if (file.empty()) { say("can't build: " + why); failedRev = rev; continue; }
                G.phase = "device"; if (!startDevice()) { if (deviceFails >= 3) { G.state = Failed; failedRev = rev; } carPause(50); continue; }
                int a, b; pickSize(&a, &b);
                G.phase = "resize"; if (!targetsUp || a != w || b != h_) { if (!render->resize(a, b)) { lost("resize"); continue; } w = a; h_ = b; targetsUp = true; logQuality(); }
                const double l0 = clockMs();
                std::string materials; { std::lock_guard<std::mutex> l(G.lock); materials = G.setup.materials; }
                // the baked shadowing kept beside the car's file (<file>.shd): only the first load ever bakes it
                const std::wstring shd = file + L".shd"; bool haveShadow = false;
                const bool ours = !files.setup.cacheFolder.empty() && !file.compare(0, files.setup.cacheFolder.size(), files.setup.cacheFolder);  // only beside our own files
                if (FILE* f = ours ? _wfopen(shd.c_str(), L"rb") : nullptr) {
                    std::vector<uint8_t> bytes; fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
                    if (n > 32 && n < (256l << 20)) { bytes.resize(size_t(n)); haveShadow = fread(bytes.data(), 1, bytes.size(), f) == bytes.size(); }
                    fclose(f); if (haveShadow) render->useShadowing(std::move(bytes));
                }
                G.phase = "load"; if (!render->load(utf8(file), materials)) { say("can't draw: " + render->error()); failedRev = rev; loaded = false; continue; }
                if (!haveShadow && ours) {  // kept for next time (written aside, then put in place)
                    std::vector<uint8_t> bytes;
                    if (render->shadowing(&bytes)) if (FILE* f = _wfopen((shd + L".tmp").c_str(), L"wb")) {
                        const bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size(); fclose(f);
                        if (!ok || !MoveFileExW((shd + L".tmp").c_str(), shd.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW((shd + L".tmp").c_str());
                    }
                }
                if (G.stop) break;
                loaded = true; shownRev = rev; shownLine = line; carBytes = carBytesOf(render->info());
                still = false; began = due = clockMs(); sizeW = w; sizeH = h_; sizeSince = 0; skip = 6; seen = 0; sum = drawSum = handSum = 0;
                deviceFails = 0;
                publish(buildMs, float(clockMs() - l0));
                say(render->info() + (haveShadow ? " (shadowing from the car's file)" : ""));
            }
            // the window's size changed: a new picture size once it holds
            int a, b; pickSize(&a, &b);
            if (a != w || b != h_) {
                if (a != sizeW || b != sizeH) sizeW = a, sizeH = b, sizeSince = t;
                else if (t - sizeSince > kResizeMs) { G.phase = "resize"; if (!render->resize(a, b)) { lost("resize"); continue; } w = a; h_ = b; skip = 6; seen = 0; sum = drawSum = handSum = 0; logQuality(); }
            }
            const bool spin = G.spin;
            if (!spin) {
                if (still && stillW == w && stillH == h_) { G.state = Turning; publish(); carPause(30); continue; }  // nothing new to draw
                if (level) setLevel(0, -1);  // one picture: always the best one
            } else if (still) still = false, began = due = clockMs();  // from the still picture's side on
            px.resize(size_t(w) * size_t(h_));
            const double turns = spin ? (clockMs() - began) / kTurnMs : 0.0;
            const double d0 = clockMs();
            G.phase = "draw"; if (!render->draw(float(turns - std::floor(turns)), px.data())) { lost("draw"); continue; }
            drawSum += float(clockMs() - d0);
            if (G.stop) break;
            handOver();
            G.state = Turning;
            ++pictures; ++fpsCount;
            if (!spin) { still = true; stillW = w; stillH = h_; publish(); continue; }
            if (t - fpsSince > 1000) fps = fpsCount, fpsCount = 0, fpsSince = t;
            adapt();
            publish();
            due += frameMs;
            const double left = due - clockMs();
            G.phase = "wait"; if (left > 0) carPause(left); else due = clockMs();  // late: no hurry to catch up
        }
        render.reset();  // the device and all it holds
        clearTexture();
        files.source.reset();
        G.state = Closed;
        { std::lock_guard<std::mutex> l(G.lock); G.stats = Stats{}; G.stats.threadAlive = false; }
    }
};

DWORD WINAPI threadMain(LPVOID self) {
    try { Worker w; w.run(); } catch (...) { g().state = Failed; }
    g().running = false;
    if (self) FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
void ensureThread() {
    Shared& G = g();
    if (G.running || G.stop) return;
    bool expect = false;
    if (!G.running.compare_exchange_strong(expect, true)) return;
    HMODULE self = nullptr;  // a reference to this DLL for the thread: it is never waited on, and never unmapped under it
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &self);
    const HANDLE t = CreateThread(nullptr, 512 * 1024, threadMain, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) { G.running = false; if (self) FreeLibrary(self); return; }
    CloseHandle(t);
}
}  // namespace

void setup(const Setup& s) { Shared& G = g(); std::lock_guard<std::mutex> l(G.lock); G.setup = s; }
void setHost(const Host& hh) { Shared& G = g(); std::lock_guard<std::mutex> l(G.lock); G.host = hh; G.hostSet = true; }

bool show(const std::string& line, float x, float y, float w, float h, double, float winW, float winH, float opacity) {
    Shared& G = g();
    if (G.stop || line.empty() || !(w > 0) || !(h > 0)) return false;
    static std::string s_line;  // the caller's thread only: the lock is taken when the car changes, not every frame
    static uint64_t s_rev = 0;
    static Host s_vh; static bool s_haveVh = false;
    if (!s_haveVh) s_vh = host(), s_haveVh = true;
    if (!s_vh.drawImage || !s_vh.createTextureFromPixels || !s_vh.setTexturePixels) return false;
    if (line != s_line) { std::lock_guard<std::mutex> l(G.lock); s_line = line; s_rev = ++G.rev; G.line = line; }
    G.wantW = int(std::lround(w * winW)); G.wantH = int(std::lround(h * winH));
    G.seen = clockMs(); G.open = true;
    ensureThread();
    if (G.state == Failed) return false;
    const int t = G.tex;
    if (t < 0 || G.state != Turning || G.pictured != s_rev) return true;  // on its way: the empty stage, never another car's picture
    s_vh.drawImage(t, x, y, w, h, opacity);
    return true;
}
void prepare(const std::string& line) {
    Shared& G = g();
    if (G.stop || line.empty()) return;
    { std::lock_guard<std::mutex> l(G.lock); if (std::find(G.ahead.begin(), G.ahead.end(), line) == G.ahead.end() && G.ahead.size() < 64) G.ahead.push_back(line); }
    ensureThread();
}
void hide() { g().open = false; }
void setSpin(bool on) { g().spin = on; }
void shutdown(int waitMs) {
    Shared& G = g(); G.stop = true; G.open = false;
    for (const double t0 = clockMs(); waitMs > 0 && G.running && clockMs() - t0 < waitMs;) Sleep(1);
}
std::string status() {
    Shared& G = g(); std::lock_guard<std::mutex> l(G.lock);
    static const char* const kState[] = {"closed", "loading", "turning", "failed"};
    return std::string(kState[std::clamp(G.state.load(), 0, 3)]) + (G.text.empty() ? "" : ": " + G.text);
}
Stats stats() { Shared& G = g(); std::lock_guard<std::mutex> l(G.lock); Stats s = G.stats; s.state = G.state; s.threadAlive = G.running; s.phase = G.phase; return s; }
}  // namespace carview
