// Kerosene - Heat (Player > Wanted Level > Heat): Clear Heat, Clear Identification, and the icon switches.
//
// 0.11.0, from Gamen0ut's pull request #62 (the research and the record layout are his: research/heat/NOTES.md).
//
// After the stars are gone, GTA VI's police keep searching where the crime happened: the red "heat" stars under the
// minimap, which step down (3, 2, 1) until the game says "Heat cleared", and the profiling icons under them: what the
// police know about you (clothing, appearance, vehicle, weapon). No native ends it: the natives the scripts use for
// crimes and incidents didn't touch it, and none of them is called when the game clears it (traced in game). The heat
// lives in police records in the game's memory (16-byte aligned):
//
//   record +0x00   1, then a small count (1 / 1 in most heats, 2 / 1 in a heat set from 6 stars)
//   record +0x10   appearance: hair, face, hat, glasses (item hashes, to +0x2F)
//   record +0x30   clothing: shirt, trousers (to +0x3B); +0x3C the weapon group: erasing it didn't take the weapon icon
//                  away (a live check: a weapon in your hands in the area)
//   record +0x70   the vehicle model the police saw, and a hash after it (empty on foot)
//   record +0xC0   a count, then a second one up to it: 6 / 1 and 6 / 5 while the stars are still on, 6 / 6,
//                  7 / 7, 9 / 9 once only the heat is left (#113)
//   record +0xD0   the heat tier, one of six hashes (1 DCE6E966 ... 6 9326A70C, the criminal-status tiers worldsmith by
//                  worldsmithh lists), and 0x6B1418B5 after it
//
// Checked in game on 1.0.2.1 (larp, 2026-12-10, #62): the tier set to 0 in every record -> "Heat cleared" at once; each
// part of the description set to 0 -> its icon goes while the heat goes on, and comes back when the values are written
// back (clothing, appearance, vehicle). Setting the tier one up or down didn't move the red stars on the HUD (left out).
//
// The records have no fixed address, so the first option looks for them (heat_scan.h): writable private memory below
// 8 GB (where every record seen was). The records found are kept while they still hold a heat tier, so the switches
// after the first one act at once, with no search. A record is only taken when the head, the count, the tier and its
// tag match; it is checked again before every write, and each write is a compare-and-swap of the value read (under
// SEH), so memory the game has since reused is never written. Game build 1.0.2.1 only.
//
// 0.14.2 (#368, Vektor010's log): the search took 47-87 s for 5.1-5.5 GB, 4 ms a frame on the jobs fiber, and every
// spawn, loadout and wardrobe change waited behind it ("Still working on the last request"). Now:
//   - it runs on a thread of its own (below normal priority, no natives, it only reads), and nothing queues behind it.
//     It hands the records it finds to the UI fiber (tick, every frame), which checks them again and does every write,
//     as before, on the script thread.
//   - it reads only the memory in the game's working set (heatscan::Pages::Resident): the police records are memory the
//     game uses. The rest (paged out, or never touched: reading those makes Windows give them RAM, which grew the game
//     by gigabytes) is left out; the log says how much.
//   - the regions the last records were in are searched first, so the next heat's records turn up at once.
//   - a request while a search runs joins it (one more search after it) instead of "still looking".
// Clear Wanted Level (player.cpp) asks for the heat with clearAsync and goes on: it doesn't wait for the search either.
//
// ViceHook 0.29.0 has the heat as game fields (police.heat_tier, police.known_look.appearance / .clothing / .vehicle:
// its heatfields.cpp walks the game's own table, no memory scan). When they're there they are used instead of the
// search, and the search below stays as the fallback for an older ViceHook, another game build, or a field call that
// fails (fieldPass).
// nocat.menu: a look off is held off (holdOff) for as long as its switch is; the fields count the player's own record only, so a clear also goes
// through the memory for others that still have a tier. The fields need the script thread (they call the game's lookups): every caller here is on the UI
// fiber, which is a script fiber. heat_tier takes 0 only (the game's own clear), a look takes 0 (hidden, kept) or 1.
#include "kerosene.h"
#include "heat_scan.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace heat {
namespace {
using heatscan::isRecord;
using heatscan::kTierOff;
using heatscan::peek;
using heatscan::swap32;
using heatscan::tierOf;
constexpr size_t kFaceFrom = 0x10, kFaceTo = 0x30;      // hair, face, hat, glasses: the appearance icon
constexpr size_t kOutfitFrom = 0x30, kOutfitTo = 0x3C;  // shirt, trousers: the clothing icon
constexpr size_t kCarFrom = 0x70, kCarTo = 0x78;        // the vehicle model the police saw, and a hash after it
constexpr int kMaxRecords = 32;
constexpr size_t kMaxHot = 8;                           // regions remembered to search first
constexpr double kRetry = 1.5;                          // Clear Wanted: none found as the stars went, looked for again
constexpr double kDeepEvery = 3.0;                      // the memory is looked through once in this time at most, when the fields say there's nothing

int level(uintptr_t r) {
    uint32_t t = 0;
    return isRecord(r, &t) ? tierOf(t) : 0;
}

// ---- the search thread ---------------------------------------------------------------------------------------------
// Order: what one search goes through. Out: what it found, under g_mx (the thread adds, the UI fiber takes).
struct Order {
    int gen = 0;
    std::vector<heatscan::Range> hot;   // searched first
#if defined(_WIN32) && defined(NOCAT_SEH)
    HMODULE self = nullptr;             // the thread's own reference to Kerosene (FreeLibraryAndExitThread)
#endif
};
struct Out {
    int gen = 0;
    std::vector<uintptr_t> found;       // records not taken by the UI fiber yet
    bool done = false;
    heatscan::Stats mem;
    double secs = 0;
    int records = 0;
    bool viaFields = false;             // answered by fieldPass, not a search
};
std::mutex g_mx;
Out g_out;
std::atomic<bool> g_stop{false};        // Kerosene unloading: a search ends at its next chunk

// A plugin reload's new copy runs the game now: this one's search stops (its thread holds this copy loaded).
bool stopping() {
    if (!g_stop && instance::otherCopyOwns()) g_stop = true;
    return g_stop;
}

void searchMain(const Order& o) {
    const double t0 = util::now();
    uintptr_t seen[kMaxRecords];
    int n = 0;
    auto on = [&](uintptr_t r, uint32_t) {
        for (int i = 0; i < n; ++i) if (seen[i] == r) return true;
        seen[n++] = r;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            if (g_out.gen == o.gen) g_out.found.push_back(r);
        }
        return n < kMaxRecords;
    };
    heatscan::Stats mem;
    bool go = !stopping();
    for (const heatscan::Range& h : o.hot)  // where the last records were
        if (go) go = heatscan::search(h.from, h.to, heatscan::Pages::Resident, nullptr, 0, g_stop, mem, on) && !stopping();
    if (go) heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, o.hot.data(), o.hot.size(), g_stop, mem, on);
    std::lock_guard<std::mutex> lk(g_mx);
    if (g_out.gen != o.gen) return;
    g_out.mem = mem;
    g_out.secs = util::now() - t0;
    g_out.records = n;
    g_out.done = true;
}

#if defined(_WIN32) && defined(NOCAT_SEH)
DWORD WINAPI threadMain(LPVOID p) {
    Order* o = static_cast<Order*>(p);
    const HMODULE self = o->self;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);  // the game's threads first
    searchMain(*o);
    delete o;
    FreeLibraryAndExitThread(self, 0);
    return 0;
}
// False: no thread (the search is over, with nothing).
bool launch(Order* o) {
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &o->self)) {
        delete o;
        return false;
    }
    HANDLE t = CreateThread(nullptr, 256 * 1024, threadMain, o, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        FreeLibrary(o->self);
        delete o;
        return false;
    }
    CloseHandle(t);
    return true;
}
#else
bool launch(Order* o) {  // the simulator: the search runs at once, and the UI fiber takes its answer next frame
    searchMain(*o);
    delete o;
    return true;
}
#endif

void unloadNow() { g_stop = true; }  // ViceHook's unload handler: a search under way ends (its thread holds Kerosene)

// ---- the records found last, kept while they're still records with a heat tier ------------------------------------
// A part of the description hidden (an icon switched off) is saved per record, and written back when it's switched on.
struct Part {
    size_t from, to;
    uint32_t saved[8];
    bool hidden;
};
struct Rec {
    uintptr_t at;
    Part face{kFaceFrom, kFaceTo, {}, false}, outfit{kOutfitFrom, kOutfitTo, {}, false}, car{kCarFrom, kCarTo, {}, false};
};
std::vector<Rec> g_recs;
std::vector<heatscan::Range> g_hot;     // the regions records were found in, the latest first
// The switches, the player's own: nothing here ever changes them. Off is held for as long as it's off (holdOff).
bool g_outfitIcon = true, g_faceIcon = true, g_carIcon = true;
bool g_was[3] = {true, true, true};     // as they were applied last: face, outfit, car
double g_nextCheck = 0;

// The requests (UI fiber only).
bool g_searching = false;               // a search is out
int g_gen = 0;
bool g_again = false;                   // a request came while it ran: one more search after it
bool g_clearing = false;                // every record seen is cleared, until the requests are answered
int g_cleared = 0, g_top = 0;           // what the clearing did so far: records, highest heat level
int g_retries = 0;                      // searches left when none is found (Clear Wanted as the stars go)
double g_retryAt = 0;                   // when the next of them starts (0: none waiting)
bool g_iconsReq = false;                // the switches, applied when the search ends
bool g_forgetReq = false;               // Clear Identification, when the search ends
bool g_deep = false;                    // this search goes on where the fields found nothing (or cleared what they count)
double g_deepAt = -1e9;
double g_memAt = -1e9;                  // the last look through the memory
double g_event = -1e9;                  // a search began or ended, you got in or out, a switch was pressed: records come and go now
double g_shownAt = -1e9;                // Heat Level is on the screen
bool g_knew = false, g_refused = false; // Clear Identification: what the fields said
int g_fieldLeft = 0;                    // the tier the fields read when a clear went on to the search (0: it didn't)
std::vector<std::function<void(int, int, bool)>> g_waiting;  // clearAsync's callers

bool busy() { return g_searching || g_retryAt > 0 || g_clearing; }

// Drops the records that are gone or cleared.
void forgetGone() {
    g_recs.erase(std::remove_if(g_recs.begin(), g_recs.end(), [](const Rec& r) { return level(r.at) == 0; }), g_recs.end());
}

// Erased, and again when the police have seen it anew; what was there is kept. True: there was something.
bool hide(uintptr_t r, Part& p) {
    uint32_t cur[8] = {};
    const size_t n = (p.to - p.from) / 4;
    if (!peek(r + p.from, cur, n * 4)) return false;
    bool any = false;
    if (!p.hidden) memset(p.saved, 0, sizeof p.saved);
    for (size_t k = 0; k < n; ++k) if (cur[k] && swap32(r + p.from + 4 * k, cur[k], 0)) p.saved[k] = cur[k], any = true;
    p.hidden = true;
    return any;
}

void show(uintptr_t r, Part& p) {
    if (!p.hidden) return;
    for (size_t k = 0; k < (p.to - p.from) / 4; ++k)
        if (p.saved[k]) swap32(r + p.from + 4 * k, 0, p.saved[k]);  // only where it's still erased
    p.hidden = false;
}

// Makes every known record match the switches. Each record is checked again first: one whose heat ended is dropped,
// never written (the game may have reused its memory).
void applyIcons() {
    forgetGone();
    for (Rec& r : g_recs) {
        if (!isRecord(r.at)) continue;
        if (g_faceIcon) show(r.at, r.face); else hide(r.at, r.face);
        if (g_outfitIcon) show(r.at, r.outfit); else hide(r.at, r.outfit);
        if (g_carIcon) show(r.at, r.car); else hide(r.at, r.car);
    }
}

// Clear Identification: gone for good, whatever the switches say. What the police see from here on they remember again.
bool forgetRecs() {
    forgetGone();
    bool any = false;
    for (Rec& r : g_recs) {
        if (!isRecord(r.at)) continue;
        for (Part* p : {&r.face, &r.outfit, &r.car}) any = hide(r.at, *p) || any, p->hidden = false;
    }
    return any;
}

bool supported() {
    if (getGameVersion() == KEROSENE_GAME_BUILD) return true;
    util::notify("Heat: needs game build 1.0.2.1");
    return false;
}

// A record's heat level to 0 (checked again first; a compare-and-swap of the tier read).
void clear(uintptr_t r) {
    uint32_t tier = 0;
    if (isRecord(r, &tier) && swap32(r + kTierOff, tier, 0)) {
        ++g_cleared;
        g_top = std::max(g_top, tierOf(tier));
    }
}

void rememberRegion(uintptr_t r) {
    heatscan::Range rg{};
    if (!heatscan::regionOf(r, &rg)) return;
    g_hot.erase(std::remove_if(g_hot.begin(), g_hot.end(), [&](const heatscan::Range& h) { return h.from < rg.to && rg.from < h.to; }),
                g_hot.end());
    g_hot.insert(g_hot.begin(), rg);
    if (g_hot.size() > kMaxHot) g_hot.resize(kMaxHot);
}

// A record the search found: checked again, kept, and cleared if a clear is asked for.
void take(uintptr_t r) {
    if (!isRecord(r)) return;
    if (g_recs.size() < size_t(kMaxRecords) && std::none_of(g_recs.begin(), g_recs.end(), [r](const Rec& k) { return k.at == r; })) {
        g_recs.push_back(Rec{r});
        rememberRegion(r);
    }
    if (g_clearing) clear(r);  // kept or not
}

// ---- ViceHook 0.29.0's game fields: the heat without a memory search ------------------------------------------------
constexpr const char* kTierField = "police.heat_tier";
constexpr const char* kLookField[3] = {"police.known_look.appearance", "police.known_look.clothing", "police.known_look.vehicle"};

// Looked up with GetProcAddress, as the other calls newer than this SDK's oldest ViceHook are (input.cpp, hud.cpp):
// a ViceHook without them leaves the pointers null and every request goes to the memory search.
struct FieldFns {
    int (*info)(const char*, char*, int) = nullptr;
    BOOL (*get)(Entity, const char*, double*) = nullptr;
    BOOL (*set)(Entity, const char*, double) = nullptr;
};
const FieldFns& fieldFns() {
    static const FieldFns f = [] {
        FieldFns r;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            r.info = reinterpret_cast<decltype(r.info)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldInfo")));
            r.get = reinterpret_cast<decltype(r.get)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldGet")));
            r.set = reinterpret_cast<decltype(r.set)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldSet")));
        }
        if (!r.info || !r.get || !r.set) r = FieldFns{};
        return r;
    }();
    return f;
}
bool fieldGet(const char* name, double* v) { return fieldFns().get && fieldFns().get(Entity{}, name, v); }
bool fieldSet(const char* name, double v) { return fieldFns().set && fieldFns().set(Entity{}, name, v); }

// "" when the fields can be used; else why not (gameFieldInfo: -1 an older ViceHook, 0 this game build's code differs).
std::string fieldsWhy() {
    if (!fieldFns().info) return "this ViceHook has no game fields";
    char what[200] = "";
    return fieldFns().info(kTierField, what, sizeof what) == 1 ? std::string() : std::string(what[0] ? what : "gameFieldInfo gave nothing");
}

// Looked at every half second while a switch is off, so it isn't asked in full each time.
bool fieldsOk() {
    static double s_next = 0;
    static bool s_ok = false;
    const double now = util::now();
    if (now >= s_next || now + 6.0 < s_next) s_ok = fieldsWhy().empty(), s_next = now + 5.0;
    return s_ok;
}

// The switches that are off, held: the police see you again and again, and each time they'd remember. A look that reads 0 isn't touched.
void holdOff(double now) {
    const bool on[3] = {g_faceIcon, g_outfitIcon, g_carIcon};
    if (on[0] && on[1] && on[2]) return;
    static double s_wait[3] = {};
    static bool s_said[3] = {};
    if (fieldsOk())
        for (int i = 0; i < 3; ++i) {
            double v = 0;
            if (on[i] || (now < s_wait[i] && now + 11.0 > s_wait[i]) || !fieldGet(kLookField[i], &v) || v == 0) continue;
            const bool set = fieldSet(kLookField[i], 0.0);
            if (set && fieldGet(kLookField[i], &v) && v == 0) continue;
            s_wait[i] = now + 10.0;  // refused, or without effect: not twice a second
            if (!s_said[i]) util::log("heat: %s = 0: %s", kLookField[i], set ? "taken, and it still reads 1" : "refused");
            s_said[i] = true;
        }
    if (!g_recs.empty()) applyIcons();
}

// One request through the fields, standing in for one search: the clear (tier 0, the game's own) when one is asked for,
// the heat noted for the switches; the answer is queued like a search's, so pump and finish go on as before. False:
// the fields can't be used or a call failed, and this request goes to the memory search (the log line says which path).
bool fieldPass() {
    g_fieldLeft = 0;
    const std::string why = fieldsWhy();
    if (!why.empty()) {
        util::log("heat: path = memory search (ViceHook game fields not usable: %s)", why.c_str());
        return false;
    }
    double tier = 0;
    if (!fieldGet(kTierField, &tier)) {
        util::log("heat: path = memory search (gameFieldGet %s failed)", kTierField);
        return false;
    }
    bool cleared = false;
    if (g_clearing && tier > 0) {
        if (!fieldSet(kTierField, 0.0)) {
            util::log("heat: path = memory search (gameFieldSet %s = 0 failed)", kTierField);
            g_fieldLeft = int(tier);
            return false;
        }
        double left = 0;  // the set clears the player's record only: read back, so a clear that changed nothing isn't reported as one
        if (!fieldGet(kTierField, &left) || left > 0) {
            util::log("heat: path = memory search (game fields: tier %d after the game's own clear, was %d)", int(left), int(tier));
            g_fieldLeft = int(left > 0 ? left : tier);
            return false;
        }
        cleared = true;
        ++g_cleared;
        g_top = std::max(g_top, int(tier));
    }
    util::log("heat: path = ViceHook game fields: heat tier %d%s", int(tier), cleared ? " -> 0 (cleared by the game's own clear)" : g_clearing ? " (no heat to clear)" : "");
    std::lock_guard<std::mutex> lk(g_mx);
    g_out = Out{};
    g_out.gen = ++g_gen;
    g_out.done = g_out.viaFields = true;
    g_searching = true;  // pump answers it next frame
    return true;
}

void startSearch(bool deep = false) {
    if (g_stop) return;
    g_deep = deep;
    if (!deep && fieldPass()) return;
    g_memAt = util::now();
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    auto* o = new Order;
    o->hot = g_hot;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_out = Out{};
        g_out.gen = o->gen = ++g_gen;
    }
    g_searching = true;
    if (!launch(o)) {
        util::log("heat: the search thread didn't start");
        std::lock_guard<std::mutex> lk(g_mx);
        g_out.done = true;
    }
}

// Every request answered: the clear's callers, then the switches.
void finish() {
    if (g_clearing) {
        forgetGone();
        util::log("heat: %d record(s) cleared (highest heat level %d)", g_cleared, g_top);
        double tier = 0;  // the game may take a moment to end the heat after the search's writes, so this is said in the log only
        if (g_cleared > 0 && fieldsWhy().empty() && fieldGet(kTierField, &tier) && tier > 0)
            util::log("heat: the search cleared its records and police.heat_tier still reads %d", int(tier));
        auto waiting = std::move(g_waiting);
        g_waiting.clear();
        const int cleared = g_cleared, top = g_top;
        g_clearing = false;
        g_cleared = g_top = 0;
        g_retries = 0;
        for (auto& f : waiting) f(cleared, top, true);
    }
    if (g_forgetReq) {
        g_forgetReq = false;
        const bool knew = forgetRecs() || g_knew;
        util::notify(g_refused ? "The game refused to forget (see ViceHook.log)" : knew ? "The police forgot your clothes, looks and vehicle" : "The police know nothing about you");
    }
    if (g_iconsReq) {
        g_iconsReq = false;
        applyIcons();
    }
}

// UI fiber, every frame: the records the search found so far, and what follows when it ends.
void pump(double now) {
    if (!g_searching) {
        if (g_retryAt > 0 && now >= g_retryAt) {
            g_retryAt = 0;
            startSearch();
        }
        return;
    }
    std::vector<uintptr_t> got;
    Out end;
    bool done = false;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        got.swap(g_out.found);
        done = g_out.done;
        if (done) end = g_out;
    }
    for (uintptr_t r : got) take(r);
    if (!done) return;
    g_searching = false;
    static int s_records = -1;
    const bool tell = g_clearing || end.records != s_records;  // not a line every few seconds while a switch is off
    if (!end.viaFields) s_records = end.records;
    if (!end.viaFields && tell)
        util::log("heat: path = memory search: searched %llu MB in memory in %.2f s (%llu MB not in memory left out): %d candidate(s), %d police record(s)",
                  (unsigned long long)(end.mem.searched >> 20), end.secs, (unsigned long long)(end.mem.left >> 20), end.mem.candidates,
                  end.records);
    if (g_stop) return;
    if (g_again) {  // a request came during it: its records may be where this one had already been
        g_again = false;
        startSearch(!g_clearing);  // a clear asks the fields first
        return;
    }
    // The fields count the player's own record, and the HUD may still show a search: any other record with a tier is looked for in memory. What
    // the fields did clear is said now, and the rest goes on by itself.
    if (g_clearing && end.viaFields && now - g_deepAt > kDeepEvery) {
        g_deepAt = now;
        const auto waiting = g_waiting;  // a copy: a caller may ask again from its callback
        if (g_cleared) {
            finish();
            if (g_searching) return;  // a caller did
            g_clearing = true;
        } else {
            for (auto& f : waiting) f(0, 0, false);
            if (g_searching) return;
        }
        startSearch(true);
        return;
    }
    if (g_deep && g_cleared) util::log("heat: %d record(s) with a heat level the game's own field didn't count (highest %d)", g_cleared, g_top);
    g_deep = false;
    if (g_clearing && g_cleared == 0 && g_retries > 0) {  // none yet: the heat may start a moment after the stars go
        --g_retries;
        g_retryAt = now + kRetry;
        const auto waiting = g_waiting;  // a copy: a caller may ask again from its callback
        for (auto& f : waiting) f(0, 0, false);
        return;
    }
    finish();
}

// A switch was pressed (or came back with the remembered options). Off: held from now on, now if there's something. On: what was hidden of this search
// is given back. Without a search there's nothing to do and nothing to say.
void icons() {
    const bool on[3] = {g_faceIcon, g_outfitIcon, g_carIcon};
    if (fieldsOk())
        for (int i = 0; i < 3; ++i) {
            double tier = 0;
            if (on[i] && !g_was[i] && fieldGet(kTierField, &tier) && tier > 0 && !fieldSet(kLookField[i], 1.0)) util::log("heat: %s = 1 refused", kLookField[i]);
        }
    for (int i = 0; i < 3; ++i) g_was[i] = on[i];
    g_event = util::now();
    if (!g_recs.empty()) applyIcons();
    holdOff(util::now());
}
}  // namespace

// Every record's heat level to 0: the known ones at once (the game ends the heat as soon as they're 0), then any others
// a search finds. done(cleared, top, final) on the UI fiber: final once every search is over; before that (final false)
// when a search found none and another follows (retries: Clear Wanted, whose heat may start as the stars go). cleared -1:
// not game build 1.0.2.1 (done is called at once). Clear Wanted Level (0.12.1, from Syarx's #85) asks for it after the
// stars; Clear Heat too.
void clearAsync(std::function<void(int, int, bool)> done, int retries) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        if (done) done(-1, 0, true);
        return;
    }
    g_clearing = true;
    g_retries = std::max(g_retries, retries);
    for (const Rec& r : g_recs) clear(r.at);
    if (done) g_waiting.push_back(std::move(done));
    if (g_searching) {
        g_again = true;
    } else {
        g_retryAt = 0;
        startSearch();
    }
}

void clearHeat() {
    if (!supported()) return;
    clearAsync([](int cleared, int top, bool final) {
        if (!final) return;
        static double s_said = -1e9;
        const double now = util::now();
        double tier = 0;  // the game's own clear didn't end it and the search took over: say what the game reads now, not "cleared"
        if (g_fieldLeft > 0 && fieldGet(kTierField, &tier) && tier > 0) return util::notify("Heat: the game still reports heat level %d after the clear (see ViceHook.log)", int(tier));
        if (cleared > 0) util::notify(cleared == 1 ? "Heat cleared (%d police record, heat level %d)" : "Heat cleared (%d police records, heat level %d)", cleared, top);
        else if (now - s_said > 60.0 || now < s_said) s_said = now, util::notify("No heat to clear");  // once, not at every press
    }, 0);
}

void clearIdentification() {
    if (!supported()) return;
    g_knew = g_refused = false;
    if (fieldsOk())
        for (const char* look : kLookField) {
            double v = 0;
            if (!fieldGet(look, &v) || v == 0) continue;
            g_knew = true;
            g_refused = !fieldSet(look, 0.0) || g_refused;
        }
    g_forgetReq = true;  // the rest, and the answer, once the memory was looked through: a car has records of its own
    if (g_searching) g_again = true;
    else if (!busy()) startSearch(true);
}

// Is this record about the car you're in? Then the HUD shows it too, though the fields don't count it.
bool ofMyCar(const Rec& r) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return false;
    uint32_t known = 0;
    if (!peek(r.at + kCarFrom, &known, 4)) return false;
    if (!known && r.car.hidden) known = r.car.saved[0];
    const uint64_t model = uint64_t(game::modelOf(v));
    return known && (known == uint32_t(model) || known == uint32_t(model >> 32));
}

// What it is this moment, a search or not.
std::string levelText() {
    double tier = 0;
    const bool read = fieldsOk() && fieldGet(kTierField, &tier);
    int h = read ? int(tier) : 0;
    g_shownAt = util::now();
    for (const Rec& r : g_recs) if (!read || ofMyCar(r)) h = std::max(h, level(r.at));
    if (h > 0) return util::fmt("%d", h);
    return !read && busy() ? std::string("...") : i18n::tr("none");
}

bool* outfitIcon() { return &g_outfitIcon; }
bool* faceIcon() { return &g_faceIcon; }
bool* carIcon() { return &g_carIcon; }
void iconsChanged() { icons(); }

void tick(double now) {  // UI fiber: the search's answers every frame; twice a second, the switches that are off, and the records the game has ended
    pump(now);
    if (now < g_nextCheck && now + 1.0 > g_nextCheck) return;
    g_nextCheck = now + 0.5;
    if (!g_recs.empty() && !busy()) forgetGone();
    // A car has police records of its own, with what they know about you in them, and the fields leave those out: the vehicle icon stayed on because of
    // them, and the red stars after a clear. They are looked for in memory (0.2 s, on a thread) while a switch is off: often for a while after
    // something changed, then now and then. In a car also while Heat Level is on the screen.
    static Vehicle s_car;
    static bool s_heat = false, s_stars = false;
    const Vehicle car = game::vehicle();
    double tier = 0;
    const bool heat = fieldsOk() && fieldGet(kTierField, &tier) && tier > 0, stars = PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0;
    if (!(car == s_car) || heat != s_heat || stars != s_stars) g_event = now;
    s_car = car, s_heat = heat, s_stars = stars;
    const bool off = !g_outfitIcon || !g_faceIcon || !g_carIcon, fresh = now - g_event < 20.0;
    if (off) holdOff(now);
    if (busy() || getGameVersion() != KEROSENE_GAME_BUILD) return;
    const bool look = off && (heat || stars || !g_recs.empty() || now - g_event < 6.0) && (g_event > g_memAt || now - g_memAt > (fresh ? 3.0 : 15.0));
    const bool show = now - g_shownAt < 1.0 && game::exists(car) && now - g_memAt > 10.0;
    if (look || show) g_iconsReq = true, startSearch(true);
}

// Turn Everything Off, Unload: the police remember as the game has it.
void nocatOff() {
    g_outfitIcon = g_faceIcon = g_carIcon = true;
    icons();
}


#if !(defined(_WIN32) && defined(NOCAT_SEH))
void setTestMemory(const void* p, size_t n) {  // simulator only: the memory the search goes through
    heatscan::testMemory().clear();
    if (p && n) heatscan::testMemory().push_back({reinterpret_cast<uintptr_t>(p), reinterpret_cast<uintptr_t>(p) + n});
}
#endif

}  // namespace heat
