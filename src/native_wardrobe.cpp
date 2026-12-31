// Kerosene - Wardrobe Anywhere (0.14.1, EXP; Solilord's pull request #206, written with Codex's help as its author says).
// Wardrobe > Wardrobe Anywhere opens the game's own wardrobe where you stand, as Jason or Lucia: its outfits and its
// vehicle trunk storage, the same screen a safehouse wardrobe opens, with nothing of Kerosene's own in between. It finds
// the story script's wardrobe controller in the script heap (the one story000 creates when the game loads, so it isn't
// only near a safehouse: D-E-N-U's report on the PR), prepares its provider once if needed, and calls the game's script
// function that starts a wardrobe session, on the story script's thread, with your position and your character.
// Build-specific: Xbox Series 1.0.2.1 only (the script-call entry's bytes checked first); the offsets agree with
// ViceHook's own patterns (script_call game+0x3DE1F10, young_space +0xABCE178, old_space +0xABCE1E8). Refused in a
// vehicle, as a non-story ped, while a switch, death or loading screen blocks you, or with a session already open;
// after an uncertain script call it stays off until the game restarts. No mission check is known: free roam only.
// Windows (MSVC) only: it reads the TLS slots and guards the call with SEH, which the Linux simulator can't build.
#include "kerosene.h"

#include <map>
#include <string>
#include <set>

#if defined(_WIN32) && defined(NOCAT_SEH)
#include "shop_exit.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <cstring>
#include <intrin.h>
#include <vector>

namespace nativeWardrobe {
namespace {
// Verified against Xbox Series 1.0.2.1 / build 1794606036 under Vodka.
// These internal VM offsets are build-specific, not public SDK entry points.
constexpr uint32_t kBuild = 1794606036;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint32_t kShared = 0x08D17348;
constexpr uint32_t kSharedStory = 0xC3607FD5;
constexpr uint64_t kObjectTypeMask = 0x00FFFFFFFFFFFFFFull;
constexpr uintptr_t kScriptCall = 0x3DE1F10;
constexpr uint32_t kStart = 0x167C57;
constexpr uint32_t kPrepareProvider = 0x65CCB5;
constexpr uintptr_t kProvider = 0x128;

template <typename T> T read(uintptr_t address) {
    T value{};
    if (address && !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                      &value, sizeof(value), nullptr)) return {};
    return value;
}

uintptr_t importProgram(uintptr_t root, uint32_t name) {
    if (read<uint32_t>(root + 0x10) == name) return root;
    const auto table = read<uintptr_t>(root + 0x148);
    const auto count = read<uint32_t>(root + 0x144);
    if (!table || count > 512) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        const auto entry = table + 24ull * i;
        if (read<uint32_t>(entry + 8) != name) continue;
        const auto program = read<uintptr_t>(entry);
        if (read<uint32_t>(program + 0x10) == name) return program;
    }
    return 0;
}

struct ScriptContext { uintptr_t thread = 0, shared = 0, root = 0; };

ScriptContext currentStoryScript() {
    const auto slots = __readgsqword(0x58);
    if (!slots) return {};
    for (unsigned i = 0; i < 128; ++i) {
        const auto block = read<uintptr_t>(slots + i * sizeof(uintptr_t));
        if (!block) continue;
        const auto thread = read<uintptr_t>(block + 0x1478);
        if (!thread) continue;
        const auto root = read<uintptr_t>(thread + 0x20);
        const auto shared = importProgram(root, kShared);
        if (!shared || read<uint32_t>(shared + 0x24) != 0x07AF8090 ||
            read<uint32_t>(shared + 0xF8) != 0x009D2547) continue;
        if (importProgram(root, 0x17CA1D94) && importProgram(root, 0x0E8E47D1)) return {thread, shared, root};
    }
    return {};
}

uintptr_t allocation(uintptr_t ptr) {
    MEMORY_BASIC_INFORMATION region{};
    return ptr && VirtualQuery(reinterpret_cast<const void*>(ptr), &region, sizeof(region))
           ? reinterpret_cast<uintptr_t>(region.AllocationBase) : 0;
}

uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash) {
    if (!program) return 0;
    const auto table = read<uintptr_t>(program + 0x30);
    if (!table || read<uint32_t>(program + 0x28) <= index) return 0;
    const auto type = table + 0x88ull * index;
    return read<uint64_t>(type + 0x10) == hash && read<uint32_t>(type + 0x1C) == index &&
           read<uintptr_t>(type + 0x50) == program ? type : 0;
}

struct ControllerSearch {
    uintptr_t controller = 0;
    bool storyOwned = false;
};

ControllerSearch findController(uintptr_t image, ScriptContext script) {
    const auto type = typeRecord(script.shared, 0x1BFF, 0x3EDA3A7ABD0045D0ull);
    if (!type) return {};
    // story000:04F44D creates the controller and :050969 stores it in the story services object.
    const auto ownerType = typeRecord(importProgram(script.root, kSharedStory), 0x41A, 0xE9B5D96A49B84556ull);
    const auto oldHeap = allocation(read<uintptr_t>(image + 0xABCE1E8));
    const auto youngHeap = allocation(read<uintptr_t>(image + 0xABCE178));
    std::vector<uint64_t> block(32768);
    uintptr_t controller = 0;
    uintptr_t storyController = 0;
    unsigned controllers = 0;
    unsigned storyOwners = 0;
    unsigned readFailures = 0;
    size_t budget = 32 * 1024 * 1024;
    for (const auto heap : {oldHeap, youngHeap == oldHeap ? uintptr_t(0) : youngHeap}) {
        if (!heap) continue;
        MEMORY_BASIC_INFORMATION region{};
        auto cursor = heap;
        while (budget && VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) &&
               reinterpret_cast<uintptr_t>(region.AllocationBase) == heap) {
            const auto end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
            if (end <= cursor) break;
            if (region.State == MEM_COMMIT && region.Protect == PAGE_READWRITE) {
                while (cursor < end && budget) {
                    const auto amount = (std::min)({end - cursor, budget, block.size() * sizeof(uint64_t)});
                    SIZE_T copied = 0;
                    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cursor),
                                          block.data(), amount, &copied)) {
                        for (size_t i = 0; i < copied / sizeof(uint64_t); ++i) {
                            const auto objectType = block[i] & kObjectTypeMask;
                            const auto object = cursor + i * sizeof(uint64_t);
                            if (objectType == type) {
                                ++controllers;
                                controller = object;
                            } else if (ownerType && objectType == ownerType) {
                                const auto owned = read<uintptr_t>(object + 0x88);
                                if (owned && (read<uint64_t>(owned) & kObjectTypeMask) == type) {
                                    ++storyOwners;
                                    storyController = owned;
                                }
                            }
                        }
                    } else ++readFailures;
                    cursor += amount;
                    budget -= amount;
                }
            }
            cursor = end;
        }
    }
    const auto selected = storyOwners == 1 ? storyController : controllers == 1 ? controller : 0;
    util::log("Wardrobe Anywhere: controllers=%u storyOwners=%u provider=%d budgetExhausted=%d readFailures=%u",
              controllers, storyOwners, selected && read<uintptr_t>(selected + kProvider) ? 1 : 0,
              budget ? 0 : 1, readFailures);
    if (!budget || readFailures || storyOwners > 1) return {};
    return {selected, storyOwners == 1};
}

struct FunctionRef { uint32_t offset, padding; uintptr_t program; };
using ScriptCall = void (*)(void*, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
bool vmUncertain = false;

bool callOnStoryScript(uintptr_t entry, ScriptContext context, FunctionRef* function,
                       uint32_t count, const uint64_t* arguments, uint32_t returns, uint64_t* result) {
    auto* state = reinterpret_cast<uint8_t*>(context.thread + 0x10);
    volatile uint8_t previous = 0;
    volatile bool saved = false;
    NC_TRY {
        previous = *state;
        saved = true;
        *state = 1;
        reinterpret_cast<ScriptCall>(entry)(reinterpret_cast<void*>(context.thread), function, count,
                                            arguments, result, returns);
        const bool returned = *state == 2;
        *state = previous;
        vmUncertain = !returned;
        return returned;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        if (saved) *state = previous;
        vmUncertain = true;
        logLine("[Kerosene] Wardrobe Anywhere: script VM call faulted");
        return false;
    }
}

bool compatibleEntry(uintptr_t address) {
    constexpr std::array<uint8_t, 21> prefix{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
                                            0x48,0x83,0xEC,0x30,0x48,0x8B,0x41,0x08,0x48,0x89,0xCE};
    return read<std::array<uint8_t, 21>>(address) == prefix;
}
}  // namespace

namespace {
// The operand bytes are encoded: e[k] = (value byte * 0x65) ^ key[k] (0x65 = 1 / 0x6D mod 256).
uint32_t vmOperand(uint32_t v) {
    static const uint8_t key[4] = {0x85, 0x94, 0xA7, 0xB6};
    uint32_t e = 0;
    for (int k = 0; k < 4; ++k) e |= uint32_t(uint8_t(uint8_t(v >> (8 * k)) * 0x65) ^ key[k]) << (8 * k);
    return e;
}
bool codeWrite(uintptr_t at, uint32_t v) {
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 4, PAGE_READWRITE, &old)) return false;
    memcpy(reinterpret_cast<void*>(at), &v, 4);
    VirtualProtect(reinterpret_cast<void*>(at), 4, old, &tmp);
    return true;
}
// The game gives an interaction 7 s to load (shared 5A872 returns 7000). The wardrobe asks about each of its ~2,575
// pieces first, a few a frame: with a full wardrobe that alone takes 6.7 to 7.4 s, and past 7 s the game drops the session
// (the camera has moved, no menu comes). With every piece owned (12,000 for Lucia) it takes 18 s. So the limit is 60 s while our wardrobe loads, then the game's own again.
// And why a few a frame: the loop that makes the list (6B1B9B, and its sister 5E9D90) hands over to the next frame once it
// has 400 points of work (5 and more a piece), which is 1 to 2 ms of a 32 ms frame. With more points it waits for far fewer frames.
struct CodeValue { uint32_t at, theirs, ours; };
CodeValue g_loadCode[] = {{0x5A877, 7000, 60000}, {0x6B1BE9, 400, 4000}, {0x5E9E75, 400, 4000}};
uintptr_t g_limitCode = 0;  // the shared script's code while the values are ours
double g_limitUntil = 0;
}  // namespace
void loadLimitOff() {
    if (!g_limitCode) return;
    bool ok = true;
    for (const auto& c : g_loadCode)
        if (read<uint32_t>(g_limitCode + c.at) == vmOperand(c.ours)) ok &= codeWrite(g_limitCode + c.at, vmOperand(c.theirs));
    g_limitCode = 0;
    util::log("Wardrobe Anywhere: the game's own load limits back (%d)", ok);
}
void loadLimitOn(uintptr_t shared) {
    loadLimitOff();
    const auto code = shared ? read<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return;
    for (const auto& c : g_loadCode)
        if (read<uint32_t>(code + c.at) != vmOperand(c.theirs)) return util::log("Wardrobe Anywhere: load limit %X isn't where 1.0.2.1 has it, all left alone", c.at);
    static const bool s_unload = util::onPluginUnload(&loadLimitOff);
    (void)s_unload;
    g_limitCode = code;
    g_limitUntil = util::now() + g_loadCode[0].ours / 1000.0 + 2;
    bool ok = true;
    for (const auto& c : g_loadCode) ok &= codeWrite(code + c.at, vmOperand(c.ours));
    util::log("Wardrobe Anywhere: %u s to load, %u points a frame (%d)", g_loadCode[0].ours / 1000, g_loadCode[1].ours, ok);
}
// Whether this is the only copy of the plugin in the game: the one before a reload holds the event until its DLL is gone.
HANDLE g_here = nullptr;
bool alone() {
    if (g_here) return true;
    wchar_t name[64];
    swprintf_s(name, L"Local\\nocat.menu.Shops.%lu", GetCurrentProcessId());
    if (const HANDLE last = OpenEventW(SYNCHRONIZE, FALSE, name)) return CloseHandle(last), false;
    g_here = CreateEventW(nullptr, TRUE, FALSE, name);
    return g_here != nullptr;
}
void shutdown(bool processExit) {
    if (!processExit) barberSync::shutdown();
    if (g_here) CloseHandle(g_here);
    g_here = nullptr;
}
uintptr_t g_openCtl = 0;  // the wardrobe being opened, and since when
double g_openAt = 0;
uintptr_t g_shopCtl = 0;  // the wardrobe on screen, until it's closed (wardCam)
bool g_shopSeen = false;
double g_shopSince = 0;
void shopTick(double now) {
    if (!g_shopCtl) return;
    const bool on = read<uintptr_t>(g_shopCtl + 0x68) || read<uintptr_t>(g_shopCtl + 0x130);
    if (on && !g_shopSeen && read<uintptr_t>(g_shopCtl + 0x68)) g_shopSeen = true, g_shopSince = now;
    if (on || (!g_shopSeen && now - g_openAt < 62.0)) return;
    g_shopCtl = 0;
    g_shopSeen = false;
}
void loadLimitTick(double now) {
    shopTick(now);
    if (g_limitCode && now > g_limitUntil) loadLimitOff();
    if (!g_openCtl) return;
    if (read<uintptr_t>(g_openCtl + 0x68)) util::log("Wardrobe Anywhere: the menu is there after %.1f s", now - g_openAt);
    else if (now - g_openAt < 62.0) return;
    g_openCtl = 0;
}
void wardSpot(Ped me);
// How far the floor is below the middle of the body: 1.03 m standing (both leads)
float floorBelow(Ped me) {
    const Vector3 at = game::coords(me);
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(at, game::vec(at.x, at.y, at.z - 2.f), 1 | 16, me, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    float down = 1.027f;
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF)) {
        Vector3 e;
        memcpy(&e, end, sizeof e);
        if (at.z - e.z > 0.8f && at.z - e.z < 1.3f) down = at.z - e.z;
    }
    return down;
}
// Sitting (the sofa at home) the shop menus never open, and the wardrobe took the seat for the floor: up first, then on
void (*g_standThen)() = nullptr;
double g_standSince = 0, g_standOk = 0;
int g_standTry = 0;
bool sitting(Ped me) {
    const Vector3 at = game::coords(me);
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(at, game::vec(at.x, at.y, at.z - 2.f), 1 | 16, me, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;
    Vector3 e;
    memcpy(&e, end, sizeof e);
    return at.z - e.z < 0.8f;
}
bool standFirst(Ped me, void (*then)()) {  // true: not yet, `then` runs once you stand
    if (g_standThen) return true;
    if (!sitting(me)) return false;
    g_standThen = then;
    g_standSince = util::now();
    g_standOk = 0;
    g_standTry = 0;
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    util::log("%s", "Here: you sit: standing up first");
    ui::close();
    return true;
}
void standTick(double now) {
    if (!g_standThen) return;
    const Ped me = game::me();
    const double t = now - g_standSince;
    if (!sitting(me)) {
        if (g_standOk == 0) g_standOk = now;
        if (now - g_standOk < 0.4) return;
        util::log("Here: standing after %.1f s", t);
        const auto then = g_standThen;
        if (jobs::post("Here", then)) g_standThen = nullptr;  // (the queue can be full: again next frame)
        return;
    }
    g_standOk = 0;
    if (t > 2.5 && g_standTry == 0) {
        g_standTry = 1;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        util::log("%s", "Here: still sitting: up at once");
    }
    if (t > 5.0) {
        g_standThen = nullptr;
        util::notify("Please stand up first");
    }
}
void open() {
    const auto me = game::me();
    if (vmUncertain) return util::notify("Wardrobe Anywhere: restart the game before retrying");
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!image || getGameVersion() != kBuild || !compatibleEntry(image + kScriptCall))
        return util::notify("Wardrobe Anywhere: unsupported game build");
    if (!game::exists(me) || game::basePed() != me || game::exists(game::vehicle()))
        return util::notify("Wardrobe Anywhere: use Jason or Lucia on foot in free roam");
    // Reuse the existing, known-native guard for death, character switching, fading and vehicles.
    // No reliable mission-state check is known here; use this experimental action in free roam only.
    // 0.14.1: says why (a loading screen, a switch...), as the Model Changer does, not only "wait"
    if (const char* why = game::npcSwitchBlocked())
        return util::notify("Wardrobe Anywhere: %s", i18n::tr(why).c_str());
    const auto character = uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0));
    if (character != kJason && character != kLucia)
        return util::notify("Wardrobe Anywhere: use Jason or Lucia on foot in free roam");
    const auto storyPed = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(character));
    if (!game::exists(storyPed) || storyPed != me)
        return util::notify("Wardrobe Anywhere: the story character is not ready");
    const auto script = currentStoryScript();
    if (!script.shared) return util::notify("Wardrobe Anywhere: the story script is not ready");
    const auto search = findController(image, script);
    auto controller = search.controller;
    if (!controller)
        return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
    if (read<uintptr_t>(controller + 0x68) || read<uintptr_t>(controller + 0x130))
        return util::notify("Wardrobe Anywhere: a wardrobe session is already active");

    if (standFirst(me, open)) return;
    wardSpot(me);
    auto position = game::coords(me);
    const auto heading = game::heading(me);
    // The wardrobe wants the floor, not the middle of the body: its figure (and camera) stood a metre in the air
    position.z -= floorBelow(me);
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) || !std::isfinite(heading))
        return util::notify("Wardrobe Anywhere: player position unavailable");

    if (!read<uintptr_t>(controller + kProvider)) {
        if (!search.storyOwned) return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        // shared:85514E calls this initializer with true before a wardrobe interaction.
        FunctionRef prepare{kPrepareProvider, 0, script.shared};
        const uint64_t prepareArgs[]{controller, 1};
        uint64_t ready = 0;
        if (!callOnStoryScript(image + kScriptCall, script, &prepare, 2, prepareArgs, 1, &ready))
            return util::notify("Wardrobe Anywhere: the script call failed; restart the game");
        util::log("Wardrobe Anywhere: story provider initialized, ready=%d", ready ? 1 : 0);
        // Preparing may allocate in the moving VM heap. Resolve the owner again before using the controller.
        if (!ready) return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        const auto refreshed = findController(image, script);
        if (!refreshed.storyOwned || !read<uintptr_t>(refreshed.controller + kProvider))
            return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        controller = refreshed.controller;
    }
    // The controller copies six VM cells and sets bit 0x80 in the second word of cell 2.
    // Stock wardrobe traces on this build agree on the non-spatial words except word 6,
    // which is the persistent-character hash of the active lead (Jason or Lucia).
    const std::array<float, 5> location{position.x, position.y, position.z, position.x, heading};
    std::array<uint32_t, 12> payload{0, 0, 0, 0, 0, 0x52, character, 0xA5B6815E,
                                     0x2E2FE61D, 0x402D9168, 0xBEB3B646, 0};
    std::memcpy(payload.data(), location.data(), sizeof(location));
    uint64_t args[9]{controller, 2};
    std::memcpy(args + 2, payload.data(), sizeof(payload));  // argument 8 stays null, selecting the game's task creation path
    uint64_t result{};
    FunctionRef function{kStart, 0, script.shared};
    loadLimitOn(script.shared);
    if (!callOnStoryScript(image + kScriptCall, script, &function, 9, args, 1, &result))
        return loadLimitOff(), util::notify("Wardrobe Anywhere: the script call failed; restart the game");
    logLine("[Kerosene] Wardrobe Anywhere: wardrobe initialization returned");
    g_openCtl = g_shopCtl = controller;
    g_shopSeen = false;
    g_openAt = util::now();
    ui::close();
}
}  // namespace nativeWardrobe

// Barber Here, Nails Here, Tattoo Here: the game's own shop menus where you stand, as Jason or Lucia (free: barberfree.cpp). The barber controller
// (shared type 0x2B93) is started the way the game starts a barber visit: slot 2 (0x8C1E2A, makes the shop record and the
// session), prepare (0x697C01), start (0x8C1CD9, 14 cells with the player's place). An in-place session has no mirror
// script to hold a camera: our own script camera looks at the face (J / L turn, I / K distance). On the way out the game
// would put the player at the salon chair its shop record names; barberSync leaves that placement out, so you stay where
// you are.
namespace ui { void hudPrompt(const std::string& keys, const std::string& what); }  // interface.inl
namespace nativeWardrobe {
bool typeOk(uintptr_t rec);
namespace {
uintptr_t findOfType(uintptr_t image, ScriptContext script, uint32_t index, uint64_t hash, unsigned* count,
                     std::vector<uintptr_t>* all = nullptr, uintptr_t program = 0) {
    const auto type = typeRecord(program ? program : script.shared, index, hash);
    *count = 0;
    if (!type) return 0;
    const auto oldHeap = allocation(read<uintptr_t>(image + 0xABCE1E8));
    const auto youngHeap = allocation(read<uintptr_t>(image + 0xABCE178));
    std::vector<uint64_t> block(32768);
    uintptr_t found = 0;
    size_t budget = 64 * 1024 * 1024;
    for (const auto heap : {oldHeap, youngHeap == oldHeap ? uintptr_t(0) : youngHeap}) {
        if (!heap) continue;
        MEMORY_BASIC_INFORMATION region{};
        auto cursor = heap;
        while (budget && VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) &&
               reinterpret_cast<uintptr_t>(region.AllocationBase) == heap) {
            const auto end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
            if (end <= cursor) break;
            if (region.State == MEM_COMMIT && region.Protect == PAGE_READWRITE) {
                while (cursor < end && budget) {
                    const auto amount = (std::min)({end - cursor, budget, block.size() * sizeof(uint64_t)});
                    SIZE_T copied = 0;
                    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cursor), block.data(), amount, &copied))
                        for (size_t i = 0; i < copied / sizeof(uint64_t); ++i)
                            if ((block[i] & kObjectTypeMask) == type) {
                                ++*count;
                                found = cursor + i * sizeof(uint64_t);
                                if (all && all->size() < 64) all->push_back(found);
                            }
                    cursor += amount;
                    budget -= amount;
                }
            }
            cursor = end;
        }
    }
    return found;
}

// A function of the shared script, with the story's thread. False: it couldn't be called.
bool callShared(uint32_t at, std::initializer_list<uint64_t> with, uint32_t returns = 0, uint64_t* result = nullptr) {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    const auto script = currentStoryScript();
    if (!image || !script.shared || vmUncertain || with.size() > 16) return false;
    uint64_t a[16] = {}, r = 0;
    std::copy(with.begin(), with.end(), a);
    FunctionRef f{at, 0, script.shared};
    return callOnStoryScript(image + kScriptCall, script, &f, uint32_t(with.size()), a, returns, result ? result : &r);
}
void write64(uintptr_t at, uint64_t v) { WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, sizeof v, nullptr); }
constexpr uint32_t kBarberIndex = 0x2B93;
constexpr uint64_t kBarberHash = 0x621F871517D46182ull;
constexpr uint64_t kBarberKind = 8;  // the barber's store, not the mirror's (0x32)
// +0x178 is a bit mask in slot 2 (8C1E2A): bit 1 = the nail salon's store (817A7937), 0x32 = the mirror, else the barber
uint64_t g_hereKind = kBarberKind;  // the next start's service (Nails Here: 1)
uintptr_t g_bCtl = 0;  // the controller of the running in-place session
// Barber, nail salon, mirror and tattoo parlour share one menu; what it sells is the store id the controller's methods
// push (shared 8C1E2A, 8C2143, 8C223D: the barber's 1546FB62 for Lucia, 50D3744E for Jason). For Tattoo Here those constants are
// the tattoo parlour's while the session runs (its own controller exists only inside a parlour: script worldshops makes it there).
struct StoreSpot { uint32_t at; uint32_t was; };  // the operand's offset in the shared script, the id it holds
const StoreSpot kStoreSpots[] = {{0x8C2072, 0x1546FB62u}, {0x8C21FD, 0x1546FB62u}, {0x8C239B, 0x1546FB62u},
                                 {0x8C208C, 0x50D3744Eu}, {0x8C2216, 0x50D3744Eu}, {0x8C23B4, 0x50D3744Eu}};
constexpr uint32_t kTattooLucia = 0x3C360116u, kTattooJason = 0x5552F91Cu;
uintptr_t g_storeCode = 0;  // the shared script's code while the ids are changed
// The barber's menu leaves its make-up page (114C7BD5) out unless a flag of the salon's is set (shared 0A69A1). While a session of
// ours runs, that comparison is for a page there isn't, so the page shows.
constexpr uint32_t kMakeupAt = 0xA69DC, kMakeupPage = 0x114C7BD5u;
uintptr_t g_makeupCode = 0;
void makeupPageOff() {
    if (g_makeupCode && !codeWrite(g_makeupCode + kMakeupAt, vmOperand(kMakeupPage))) util::log("Barber Here: the make-up page's check isn't back");
    g_makeupCode = 0;
}
void makeupPageOn(uintptr_t shared) {
    makeupPageOff();
    const auto code = shared ? read<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return;
    if (read<uint32_t>(code + kMakeupAt) != vmOperand(kMakeupPage)) return util::log("Barber Here: the make-up page's check isn't where 1.0.2.1 has it, left alone");
    if (codeWrite(code + kMakeupAt, vmOperand(1))) g_makeupCode = code;
}
void tattooStoreOff() {
    makeupPageOff();
    if (!g_storeCode) return;
    int n = 0;
    for (const StoreSpot& p : kStoreSpots) n += codeWrite(g_storeCode + p.at, vmOperand(p.was)) ? 1 : 0;
    g_storeCode = 0;
    util::log("Tattoo Here: the barber's store ids back (%d)", n);
}
bool tattooStoreOn(uintptr_t shared) {
    tattooStoreOff();
    const auto code = shared ? read<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return false;
    for (const StoreSpot& p : kStoreSpots)
        if (read<uint32_t>(code + p.at) != vmOperand(p.was)) {  // every byte as 1.0.2.1 has it, or nothing is touched
            util::log("Tattoo Here: the script isn't what 1.0.2.1 has at %X (%08X)", p.at, read<uint32_t>(code + p.at));
            return false;
        }
    g_storeCode = code;
    for (const StoreSpot& p : kStoreSpots)
        if (!codeWrite(code + p.at, vmOperand(p.was == 0x1546FB62u ? kTattooLucia : kTattooJason))) { tattooStoreOff(); return false; }
    util::log("Tattoo Here: the menu sells the tattoo parlour's goods");
    return true;
}
constexpr uint64_t kTattooKind = 0x100;  // ours: the barber's service with the store ids changed
Vector3 g_bPos{};
float g_bHead = 0.f;
bool g_bSeen = false;
bool g_bEnded = false;  // the early end (89FC5C) was run for this session
bool g_bJason = false;  // the session runs as Jason
double g_bGroundUntil = 0;  // after a kept exit: put the player back on his start spot if set down off it
bool g_bAborted = false;  // the never-ready abort was posted for this session
double g_bAfterUntil = 0;  // after a session: our camera stays on until the game camera is back near you
bool g_bShown = false;  // the show step (session method 17C225) was run: the game runs it for Jason, never for Lucia
double g_bSince = -1, g_bNext = 0;
int g_bCam = -1;
float g_bYaw = 0.f, g_bPitch = -4.f, g_bDist = 1.3f, g_bFov = 40.f;
// Framed as the shops' own cameras, measured in the real shops: the barber (Crosstown Cutz) looks at the
// face from the front, ~1 m, 6 degrees down, FOV 28, the same for every category; the nail salon (Onyx) looks down at the
// hands on its table (85 degrees, FOV 14), the fingers pointing up in the picture. Nails Here holds the hands the same way (nailPose).
bool hereNails() { return g_hereKind == 1; }
bool hereTattoo() { return g_hereKind == kTattooKind; }
// The customer's hands at the nail table: a clip of the salon's own dictionary, held still.
// PLAY_ENTITY_SCRIPTED_ANIM takes a block: +8 dictionary, +C clip, +10 start phase, +14 rate, +18 weight, +20/+24 blend in/out,
// +28 time (-1), +50 -1. Rate 0 at phase 0.85 = the left hand curled with the nails in view, the right one flat.
// The shop menu shows a copy of you (the preview) and hides you: the clip and the camera belong to the copy.
Ped g_double{};
double g_doubleNext = 0;
bool g_meShown = false;  // you are shown yourself, between you and the menu's copy
Ped g_fetched{};  // the far one that was taken for the copy, and where it stood
Vector3 g_fetchedFrom{};
uint32_t hereFlags() {  // the running session's: 8 ready, 0x10 shown, 0x20 leaving
    const auto s = g_bCtl ? read<uintptr_t>(g_bCtl + 0x108) : 0;
    return s ? read<uint32_t>(s + 0x80) : 0;
}
Ped hereShown(double now) {
    const Ped me = game::me();
    if (now >= g_doubleNext) {
        g_doubleNext = now + 0.25;
        if (!(g_double == Ped{}) && !(g_double == g_fetched) && ENTITY::DOES_ENTITY_EXIST(g_double) && ENTITY::IS_ENTITY_VISIBLE(g_double) && game::dist(game::coords(g_double), game::coords(me)) < 5.f) return g_double;
        static Entity all[512];
        const Hash model = ENTITY::GET_ENTITY_MODEL(me);
        const Vector3 at = game::coords(me);
        static double s_wide = 0;
        int n = nocatNearAll(0, &at, 8.f, all, 64);
        const bool few = n >= 0;
        if (few && now >= s_wide && (hereFlags() & 8) != 0 && g_fetched == Ped{}) {
            bool one = false;
            for (int i = 0; i < n && !one; ++i) one = !(all[i] == me) && ENTITY::DOES_ENTITY_EXIST(all[i]) && ENTITY::GET_ENTITY_MODEL(all[i]) == model;
            if (!one) n = (std::min)(512, worldGetAll(0, all, 512)), s_wide = now + 2.0;
        }
        if (!few) n = (std::min)(512, worldGetAll(0, all, 512));
        Ped best{};
        float bestD = 5.f;
        Ped away{};
        float awayD = 0.f;
        for (int i = 0; i < n; ++i) {
            if (all[i] == me || !ENTITY::DOES_ENTITY_EXIST(all[i]) || !(ENTITY::GET_ENTITY_MODEL(all[i]) == model)) continue;
            const float d = game::dist(game::coords(all[i]), at);
            if (all[i] == g_fetched && d < 5.f) continue;  // only if no other stands here
            const bool vis = ENTITY::IS_ENTITY_VISIBLE(all[i]) != 0;
            if (vis && d < bestD) { bestD = d; best = all[i]; }
            if (vis && d > 50.f) { awayD = d; away = all[i]; }
        }
        // Seldom the menu sets the copy down at the real shop's chair, 5 km off, and the picture here stays empty: fetched
        // The far one was somebody else, and the copy came by itself: two of you in the picture (first menu after a load). Back with it
        if (!(g_fetched == Ped{})) {
            const bool there = ENTITY::DOES_ENTITY_EXIST(g_fetched) && game::dist(game::coords(g_fetched), at) < 5.f;
            if (best == Ped{} && there && ENTITY::IS_ENTITY_VISIBLE(g_fetched)) { best = g_fetched; bestD = 0.f; }
            else {
                if (there) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_fetched, g_fetchedFrom, FALSE, FALSE, FALSE, -1.0f), util::log("%s", "Barber Here: the menu's own copy came: the fetched one goes back");
                g_fetched = Ped{};
            }
        }
        static double s_ready = 0;  // (the menu has its copy from "ready" on: before that the far one is somebody else)
        if ((hereFlags() & 8) == 0) s_ready = 0;
        else if (s_ready == 0) s_ready = now;
        if (best == Ped{} && !(away == Ped{}) && s_ready > 0 && now - s_ready > 0.4 && (g_meShown || !ENTITY::IS_ENTITY_VISIBLE(me))) {
            g_fetched = away;
            g_fetchedFrom = game::coords(away);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(away, at, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(away, ENTITY::GET_ENTITY_HEADING(me));
            util::log("Barber Here: the menu's copy of you stood %.0f m away: fetched (now %.2f m)", awayD, game::dist(game::coords(away), at));
            best = away;
            bestD = 0.f;
        }
        if (!(best == g_double)) {
            util::log("Barber Here: %d peds, copy %s at %.2f m, you visible %d", n, bestD < 5.f ? "found" : "none", bestD, ENTITY::IS_ENTITY_VISIBLE(me) ? 1 : 0);
            g_double = best;
        }
    }
    return g_double == Ped{} ? me : g_double;
}
constexpr uint32_t kNailDict = 0x9F316A49u;  // scripted@businesses@store@generic@nail
constexpr uint32_t kNailClip = 0xD914EEF1u;
bool g_nailOn = false;
// She stands and only holds her hands out (crouching at a table that isn't there looks odd): the clip from the waist up.
struct NailClip { uint32_t dict, clip; float phase; bool upper; };
// The salon's own customer from the waist up, held still: the right hand flat, the left one curled, all nails in view.
const NailClip g_nailClip{kNailDict, kNailClip, 0.85f, true};
Ped g_nailOnPed{}, g_nailBase{};
constexpr uint32_t kStandDict = 0xD2C33EB4u;  // a held standing pose, below the hands' clip
struct NailView { float yaw, pitch, dist, fov, right, up; };
const NailView g_nailView{163.f, -85.f, 0.95f, 12.6f, -0.027f, 0.043f};
// The lens of the nail camera, numbers of the kind the game's own shop script sets: the hand sharp, what is behind it soft (without them
// the shirt was sharp and the hand blurred). [6] = the four switches as bits, [7] = how far before the camera's target the
// nails are: the focus distance follows the zoom (left to itself the focus went to the shirt in dim rooms).
const float g_camDof[8] = {64.f, 64.f, 64.f, 25.f, 6.f, 120.f, 11.f, 0.05f};  // [0..2] the aperture: 22 was sharp for one hand only, they aren't at one height
double g_nailNext = 0, g_nailShown = 0;  // shown: when the pose was last put on
bool clipReady(uint32_t dict);
void clipPlay(Ped p, uint32_t dict, uint32_t clip, float phase, float rate, float blend, bool upper);
void nailPose(double now) {  // every frame while Nails Here runs: (again) when the clip isn't on, e.g. after a change of nails
    if (now < g_nailNext) return;
    const Ped me = hereShown(now);
    if (me == game::me() || !clipReady(g_nailClip.dict)) return;
    // The menu has its copy look at something: the game's look-at turned her upper back a hair's breadth anew each frame, up to a pixel or
    // two at her hands. Without it nothing moves.
    static double s_look = 0;
    if (now >= s_look && (IK::_INVERSE_KINEMATICS_IS_ACTIVE(me, 6) & 0xFF)) {
        TASK::TASK_CLEAR_LOOK_AT(me);
        s_look = now + 1.5;  // it lets go within a second
    }
    g_nailOn = true;
    g_nailNext = now + 0.1;
    if (!(me == g_nailOnPed)) {  // first the rest of her: the idle made the whole picture sway
        if (!clipReady(kStandDict)) return;
        if (!(g_nailBase == me)) {
            clipPlay(me, kStandDict, 0x847DC46Cu, 0.5f, 0.f, 0.2f, false);
            g_nailBase = me;
            g_nailNext = now + 0.15;
            return;
        }
    }
    if (me == g_nailOnPed && ENTITY::IS_ENTITY_PLAYING_ANIM(me, int(g_nailClip.dict), int(g_nailClip.clip), 3)) return;
    clipPlay(me, g_nailClip.dict, g_nailClip.clip, g_nailClip.phase, 0.f, 0.25f, g_nailClip.upper);
    g_nailOnPed = me;
    g_nailShown = now;
    g_nailNext = now + 0.5;
    util::log("Nails Here: pose %08X", g_nailClip.clip);
}
// The same for any clip: played on the menu's copy while asked for, the dictionaries given back at the session's end.
std::set<uint32_t> g_clipDicts;
void clipPlay(Ped p, uint32_t dict, uint32_t clip, float phase, float rate, float blend, bool upper);
bool clipReady(uint32_t dict) {
    if (STREAMING::HAS_ANIM_DICT_LOADED(int(dict))) return true;
    STREAMING::REQUEST_ANIM_DICT(int(dict));
    g_clipDicts.insert(dict);
    return false;
}
// upper: only from the waist up (upperbody_filter, as the shared script plays it: with 1 at +40), the legs go on standing.
void clipPlay(Ped p, uint32_t dict, uint32_t clip, float phase, float rate, float blend, bool upper) {
    alignas(16) static uint8_t blocks[16][0x100];
    static int next = 0;
    uint8_t* b = blocks[next++ & 15];
    memset(b, 0, 0x100);
    auto put = [b](int at, auto v) { memcpy(b + at, &v, sizeof v); };
    put(0x08, dict); put(0x0C, clip);
    put(0x10, phase); put(0x14, rate); put(0x18, 1.0f); put(0x20, blend); put(0x24, phase > 0.7f ? 0.05f : blend);  // out: longer than what is left of the clip = over at once
    if (upper) { put(0x1C, 0x35B1D869u); put(0x40, uint64_t(1)); }
    put(0x28, int32_t(-1)); put(0x50, -1.0f);
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<uint64_t>(b));
}
// Barber Here: a friendly face, as in the hairdresser's chair (PLAY_FACIAL_ANIM, face@face_human@gen_x@moods@base).
// Not the chair's own clip (x_base_idle_x of ...@generic@hairdresser): it brings a worried face of its own, which covers this one.
uint32_t g_smile[2][2] = {{0x72CBC38Au, 0x5D28DF5Au}, {0x94529E3Fu, 0x1B2CC2D9u}};  // Jason, Lucia: clip, dictionary (mouth closed)
uint32_t g_teeth[2][2] = {{0x5D307D1Au, 0x4C974A2Eu}, {0xBBB13931u, 0xD0C9A97Eu}};  // Tattoo Here's grillz: teeth bared (face@face_human@jason|lucia@selfies@loop)
constexpr uint32_t kGrillSlot = 0xB1B19590u;  // the slot of the parlour's grillz (its name isn't known)
bool g_grillz = false;  // a grill is the last thing put on the copy
double g_grillMute = 0;  // the grillz tab was left: the menu puts the grill you own back on a moment later, which isn't a look at it
bool g_teethOff = false;  // the bared teeth would stay for seconds: the barber's face takes over, once
double g_smileNext = 0;
void hereFace(double now) {
    if (hereTattoo() && !g_grillz) {
        const uint32_t* back = g_smile[g_bJason ? 0 : 1];
        if (!g_teethOff || !clipReady(back[1])) return;
        PED::PLAY_FACIAL_ANIM(hereShown(now), int(back[0]), int(back[1]));
        g_teethOff = false;
        g_smileNext = 0;
        util::log("Tattoo Here: the teeth away, face %08X", back[0]);
        return;
    }
    const Ped copy = hereShown(now);
    static Ped s_on{};
    static uint32_t s_clip = 0;
    const uint32_t* x = (hereTattoo() ? g_teeth : g_smile)[g_bJason ? 0 : 1];
    if (now < g_smileNext && s_on == copy && s_clip == x[0]) return;
    if (!clipReady(x[1])) return;
    PED::PLAY_FACIAL_ANIM(copy, int(x[0]), int(x[1]));
    g_smileNext = now + (hereTattoo() ? 2.0 : 5.0);
    if (!(s_on == copy) || s_clip != x[0]) util::log("Barber Here: face %08X", x[0]);
    s_on = copy;
    s_clip = x[0];
}
// ---- Tattoo Here ----
// You put on the game's own Underwear outfit before the menu opens (wardrobe::shopUnderwear), so the copy it shows wears it too,
// and your clothes again after it. The piece the menu puts on the copy tells where on the body the tattoo under the cursor is.
double g_tatNext = 0;
std::set<uint32_t> g_tatOn;
// The slot's own name says where it sits ("tattoo" + the names below, joaat):
// the part, lt / rt, then the side of it: out, inn, frt, bck. The camera goes there; turning and zooming start from that view.
const char* const kTatSlots[] = {
    "backupr", "backuprlt", "backuprrt", "backuprctr", "backmid", "backlwr", "backlwrctr", "backctr", "backfull",
    "torso", "torsort", "torsoctr", "torsofrt", "chestlt", "chestrt", "chestctr", "chestfull", "stomach",
    "stomachctr", "ribslt", "ribsrt", "hiplt", "hiprt", "collarfull", "collarctr", "necklt", "neckrt", "neckbck",
    "neckctr", "facebrowlt", "facetemplert", "facecheekbonelt", "facecheekbonert", "faceearltlwr", "faceearltbck",
    "faceearrtlwr", "faceearrtfrt", "armshoulderlt", "armshoulderrt", "armsleevelt", "armsleevert", "armuprltout",
    "armuprltfrt", "armuprltbck", "armuprrtout", "armuprrtinn", "armuprrtbck", "armuprbrt", "armuprart",
    "armelbowltbck", "armelbowrtbck", "armlwrrt", "armlwrltout", "armlwrltinn", "armlwrltbck", "armlwrrtout",
    "armlwrrtinn", "armlwrrtbck", "armlwrbrt", "armlwrart", "wristlt", "wristrt", "wristltfrt", "wristltbck",
    "wristltinn", "wristltout", "wristrtbck", "wristrtinn", "handlt", "handrt", "handthumbrt", "handfingerslt",
    "handfingersrt", "legsleevelt", "legsleevert", "legsleevertlt", "leguprrtlt", "leguprltfrt", "leguprltbck",
    "leguprltout", "leguprrtfrt", "leguprrtbck", "leguprrtout", "legkneelt", "legkneert", "legkneertlt",
    "legkneertbck", "leglwrlt", "leglwrrt", "leglwrltout", "leglwrltfrt", "leglwrltbck", "leglwrrtout", "leglwrrtinn",
    "leglwrrtbck", "ankleltout", "ankleltbck", "anklertout", "anklertinn", "feetlt",
};
struct TatView { int from = 0, to = 0; float at = 0.5f; float az = 0.f, pitch = -6.f, dist = 1.f; };  // a point between two bones; az: round you, 0 front, 90 your left
constexpr int kBHead = 21030, kBNeck = 14283, kBPelvis = 56200;
TatView tatView(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    const bool right = has("rt") && !(has("lt") && n.find("lt") < n.find("rt")) && n != "torsofrt" && !(starts("arm") && has("brt")) && !(starts("arm") && has("art"));
    const float side = right ? -1.f : 1.f;
    const bool lr = has("lt") || right;
    TatView v;
    if (starts("back")) { v = {kBPelvis, kBNeck, has("upr") ? 0.85f : has("lwr") ? 0.22f : has("full") ? 0.66f : 0.55f, 180.f - (lr ? side * 15.f : 0.f), -4.f, has("full") ? 1.6f : 1.15f}; return v; }
    if (starts("torso")) { v = {kBPelvis, kBNeck, 0.55f, lr ? side * 25.f : 0.f, -4.f, 1.5f}; return v; }
    if (starts("chest")) { v = {kBPelvis, kBNeck, 0.8f, lr ? side * 15.f : 0.f, -6.f, has("full") ? 1.25f : 0.95f}; return v; }
    if (starts("stomach")) { v = {kBPelvis, kBNeck, 0.3f, 0.f, -4.f, 1.0f}; return v; }
    if (starts("ribs")) { v = {kBPelvis, kBNeck, 0.6f, side * 45.f, -2.f, 1.15f}; return v; }
    if (starts("hip")) { v = {kBPelvis, kBNeck, 0.05f, side * 55.f, -4.f, 1.0f}; return v; }
    if (starts("collar")) { v = {kBPelvis, kBNeck, 0.95f, 0.f, -8.f, 0.9f}; return v; }
    if (starts("neck")) { v = {kBNeck, kBHead, 0.3f, has("bck") ? 180.f : lr ? side * 75.f : 0.f, has("bck") ? -8.f : 0.f, 0.95f}; return v; }
    if (starts("face")) { v = {kBHead, kBHead, 0.f, has("ear") ? side * 85.f : side * 40.f, -2.f, 0.7f}; return v; }
    // the limbs: the side they are seen from
    const float az = has("bck") ? side * 160.f : has("inn") ? side * -42.f : has("frt") ? side * 15.f : has("out") ? side * 90.f : side * 60.f;
    const int up = right ? 46065 : 37873, fore = right ? 54187 : 53675, hand = right ? 22798 : 34606;
    const int thigh = right ? 6884 : 65478, calf = right ? 43312 : 55120, foot = right ? 33646 : 45454;
    if (starts("leg") && has("rtlt")) {  // over both legs: from the middle
        if (starts("legupr")) return {6884, 55120, 0.5f, 0.f, -4.f, 1.35f};
        if (starts("legknee")) return {43312, 55120, 0.5f, 0.f, -6.f, 1.1f};
        return {43312, 55120, 0.5f, 0.f, -4.f, 2.2f};
    }
    if (starts("armshoulder")) return {up, fore, 0.25f, side * 75.f, -6.f, 0.95f};
    if (starts("armsleeve")) return {fore, fore, 0.f, side * 75.f, -4.f, 1.6f};
    const float palm = side * (g_bJason ? 0.f : -45.f);  // the posed arm: where its inside looks (Lucia's turns to her leg)
    if (starts("armupr") && has("inn")) return {up, fore, 0.6f, side * (g_bJason ? 10.f : -15.f), -25.f, 0.95f};
    if (starts("armlwr") && has("inn")) return {fore, hand, 0.5f, palm, g_bJason ? -50.f : -40.f, 0.95f};
    if (starts("wrist") && has("inn")) return {fore, hand, 0.9f, palm, g_bJason ? -50.f : -40.f, 0.65f};
    if (starts("armupr")) return {up, fore, 0.55f, az, -4.f, 0.95f};
    if (starts("armelbow")) return {fore, fore, 0.f, side * 150.f, -4.f, 0.8f};
    if (starts("armlwr")) return {fore, hand, 0.5f, az, -6.f, 0.95f};
    if (starts("wrist")) return {fore, hand, 0.92f, az, -8.f, 0.65f};
    if (starts("hand")) return {fore, hand, 1.25f, side * 80.f, -12.f, 0.65f};
    if (starts("legsleeve")) return {calf, calf, 0.f, side * 60.f, -4.f, 2.2f};
    if (starts("legupr")) return {thigh, calf, 0.5f, az, -4.f, 1.25f};
    if (starts("legknee")) return {calf, calf, 0.f, has("bck") ? 180.f : side * 10.f, -6.f, 0.9f};
    if (starts("leglwr")) return {calf, foot, 0.5f, az, -6.f, 1.2f};
    if (starts("ankle")) return {calf, foot, 0.92f, az, -12.f, 0.8f};
    if (starts("feet")) return {foot, foot, 0.f, side * 25.f, -35.f, 0.85f};
    return {kBPelvis, kBNeck, 0.4f, 0.f, -4.f, 2.6f};
}
const TatView kTatWhole = {kBPelvis, kBNeck, 0.6f, 0.f, -4.f, 1.9f};  // nothing chosen yet
TatView g_tatNow = kTatWhole;
// Where the body hides the tattoo when you stand (the inside of an arm, the ribs): the parlour's own customer pose from the waist up,
// held still while you go on standing (the customer sits, and there is no chair here)
// (scripted@businesses@store@generic@tattoos@shp_ts_ig1_tattoo_sequence@x@arms, <side>_arm_inner_<name>).
struct TatPose { uint32_t dict, clip; };
TatPose g_tatPose{}, g_tatPosed{};
Ped g_tatPosedOn{};
double g_tatPoseNext = 0;
TatPose tatPose(const std::string& n) {
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    const bool inn = n.find("inn") != std::string::npos;
    const std::string side = n.find("lt") != std::string::npos ? "left" : "right", who = g_bJason ? "jason" : "lucia";
    const uint32_t arms = g_bJason ? 0x7B22B124u : 0x04C245AAu;
    if (((starts("arm") || starts("wrist")) && inn) || starts("ribs")) return {arms, util::joaat((side + "_arm_inner_" + who).c_str())};
    return {};
}
void tattooPose(double now) {
    if (now < g_tatPoseNext) return;
    g_tatPoseNext = now + 0.1;
    const Ped copy = hereShown(now);
    if (copy == game::me()) return;
    if (!g_tatPose.clip) {
        if (g_tatPosed.clip) { TASK::CLEAR_PED_TASKS(copy, TRUE, FALSE); g_tatPosed = {}; }
        return;
    }
    if (!clipReady(g_tatPose.dict)) return;
    if (g_tatPosed.clip == g_tatPose.clip && g_tatPosedOn == copy && ENTITY::IS_ENTITY_PLAYING_ANIM(copy, int(g_tatPose.dict), int(g_tatPose.clip), 3)) return;
    clipPlay(copy, g_tatPose.dict, g_tatPose.clip, 0.5f, 0.f, 0.35f, true);
    g_tatPosed = g_tatPose;
    g_tatPosedOn = copy;
    g_tatPoseNext = now + 0.5;
    util::log("Tattoo Here: pose %08X", g_tatPose.clip);
}
bool g_tatNew = true;  // a new place: turning and zooming start again from its view
// Jason's tattoo slots whose name isn't known (13 tattoos): seen whole, not from the last place looked at
const uint32_t kTatUnnamed[] = {0x60B531C3, 0xE0BB7418, 0xA4782C36, 0x57989F8A, 0xB3A919F8, 0xE534FD0F, 0xAEF4908B, 0x1527E13C, 0x2EEDCE35};
bool g_headOn = false;        // the grillz or the piercings: tabs of their own
// The hairstyles with a part of their own for tied back (the way a parlour wears long hair), sorted.
const uint32_t kHairTies[] = {
    0x0099FBBC, 0x04978C49, 0x0532D9D4, 0x07F3877B, 0x090CCD62, 0x0A04CD26, 0x0C517518, 0x140A2F46, 0x1A13788B,
    0x1B4DBFC8, 0x211EC1B3, 0x29C6BDA7, 0x3B76E107, 0x43404776, 0x4BCCDD45, 0x4C4ECAE2, 0x4C940760, 0x4FB4048F,
    0x4FDCECF8, 0x5063C02A, 0x59A05B59, 0x59A58B7F, 0x629185D4, 0x645AA814, 0x73DC9FB7, 0x8092D98E, 0x89A8D826,
    0x89D3BD7C, 0x8EFB448A, 0x8F9032D6, 0x9121FB18, 0x935C3E48, 0x990817B3, 0x99F3DAD5, 0x9AB945D0, 0xA16F66BC,
    0xA187DEC1, 0xA1D959D6, 0xA6BEB8F3, 0xAE3555CF, 0xB213371A, 0xB82FE78D, 0xB85B7B98, 0xBF9D1D54, 0xC0C178E0,
    0xC3AEC1FA, 0xC803C0B1, 0xC81A2FCB, 0xCAD7DF59, 0xCC198669, 0xCDB118A2, 0xD037834B, 0xD6B0B4D1, 0xD7C5362A,
    0xDEEA2F5C, 0xE177AC06, 0xE5B081A3, 0xEAC54D48, 0xF002201B, 0xF1CC5E21, 0xF2DD4D8D, 0xF627EE5C, 0xF7D5F3DE,
    0xFBE074E4, 0xFC0BF729, 0xFDC422D2, 0xFE4ADA00, 0xFF092F84,
};
uint32_t hairTied(uint32_t own) { return std::binary_search(std::begin(kHairTies), std::end(kHairTies), own) ? 0xC9DA2588u : 0u; }
// The menu is browsed with the hair up, so none falls over the head, the neck and the back: put on before it
// opens and yours back after it (wardrobe::shopHairUp / shopDressed). Yours is tied back when it can be; this is for the rest.
uint32_t hairUpFor(uint32_t own) {
    const std::string n = wardrobe::pieceName(own);
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    if (!g_bJason) return has("Buzz") || has("Pixie") || has("Top Knot") || has("Topknot") ? 0u : 0x96AA2F0Du;  // High Top Knot
    for (const char* w : {"Mullet", "Long", "Mid Length", "Shaggy", "Curtain", "Flow", "Tuck", "Skullet", "Braid", "Wavy", "Waves", "Center Part", "Rear Knot", "Rock Star"})
        if (has(w) && !has("Top Knot")) return 0xAB945CBEu;  // Undercut Top Knot
    return 0u;  // short: nothing in the way
}
// A piercing's place by its name: the part of the head, and the side ("Left Brow Bar", "Right Helix & Flat Set").
TatView pierceView(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const float side = has("Right") ? -1.f : 1.f;
    if (has("Brow")) return {kBHead, kBHead, 0.03f, side * 25.f, -2.f, 0.45f};
    if (has("Nose") || has("Septum")) return {kBHead, kBHead, 0.f, 15.f, 4.f, 0.4f};
    if (has("Medusa") || has("Beauty Mark") || has("Lip")) return {kBHead, kBHead, -0.035f, has("Medusa") ? 0.f : side * 20.f, 0.f, 0.4f};
    return {kBHead, kBHead, 0.f, side * 80.f, -2.f, 0.5f};  // the ears
}
const std::map<uint32_t, std::string>& tatPlaces() {
    static const std::map<uint32_t, std::string> slots = [] {
        std::map<uint32_t, std::string> m;
        for (const char* n : kTatSlots) m[util::joaat((std::string("tattoo") + n).c_str())] = n;
        return m;
    }();
    return slots;
}
bool isTattoo(uint32_t cat) {
    return tatPlaces().count(cat) || cat == 0x18C93ACDu || std::find(std::begin(kTatUnnamed), std::end(kTatUnnamed), cat) != std::end(kTatUnnamed);
}
void tatLook(uint32_t cat, const std::string& catName, uint32_t item = 0) {
    const std::map<uint32_t, std::string>& slots = tatPlaces();
    const auto it = slots.find(cat);
    TatView v;
    std::string what;
    const std::string piece = item ? wardrobe::pieceName(item) : std::string();
    const bool pierce = catName.find("pierc") != std::string::npos || cat == 0x5C2426FAu || cat == 0xC003799Bu || cat == 0xDF1E409Bu || cat == 0x0F327CC6u || cat == 0x93D0787Eu || cat == 0xCC2298F7u;
    if ((cat == kGrillSlot || pierce) && util::now() < g_grillMute) return;
    if (it != slots.end()) { v = tatView(it->second); what = it->second; }
    else if (cat == kGrillSlot || catName.find("gril") != std::string::npos) { v = {kBHead, kBHead, 0.f, 0.f, -2.f, 0.45f}; what = "the teeth"; }
    else if (pierce) { v = pierceView(piece); what = "the piercing " + piece; }
    else if (cat == 0x18C93ACD) { v = {6884, 55120, 0.35f, 180.f, -4.f, 1.7f}; what = "both legs, behind"; }  // Lucia's Bed of Roses, the only one there
    else if (std::find(std::begin(kTatUnnamed), std::end(kTatUnnamed), cat) != std::end(kTatUnnamed)) { v = kTatWhole; what = util::fmt("all of you (%08X)", cat); }
    else return;
    if (g_grillz && cat != kGrillSlot) g_teethOff = true;
    g_grillz = cat == kGrillSlot || catName.find("gril") != std::string::npos;
    g_tatPose = it != slots.end() ? tatPose(it->second) : TatPose{};
    g_headOn = g_grillz || pierce;
    if (!memcmp(&v, &g_tatNow, sizeof v)) return;
    g_tatNow = v;
    g_tatNew = true;
    util::log("Tattoo Here: the camera on %s", what.c_str());
}
// Another tab of the parlour's menu (Tab / Q, LB / RB) while the teeth or a piercing are shown: back to all of you (the piece you own stays on, so
// the copy doesn't tell). A grill looked at after that brings the teeth back.
void grillTab() {
    if (!g_headOn) return;
    util::Pad pad;
    if (!ui::keyDown(VK_TAB) && !ui::keyDown('Q') && !(util::padState(&pad) && (pad.buttons & (0x100 | 0x200)))) return;
    g_teethOff = g_grillz;
    g_grillz = g_headOn = false;
    g_grillMute = util::now() + 1.0;
    g_tatNow = kTatWhole;
    g_tatNew = true;
    util::log("%s", "Tattoo Here: another tab: the camera on all of you");
}
// Back from a page to the menu's list the game dresses the copy in the look it began with: a tattoo bought since was gone from it until
// the next page. What the copy has shown, you wear and it lacks goes back on, unless it is trying something on.
std::set<uint32_t> g_tatShown;  // what came onto the copy since the menu opened
double g_tatShort = 0;          // the copy lacks one of yours since
void copyKeeps(Ped copy, const std::set<uint32_t>& on, double now) {
    std::vector<metaped::Worn> mine;
    if (copy == game::me() || !metaped::worn(game::me(), &mine) || mine.empty()) return;
    std::vector<metaped::Worn> lacks;
    std::set<uint32_t> own;
    for (const auto& x : mine) {
        own.insert(x.item);
        if (x.item && g_tatShown.count(x.item) && !on.count(x.item) && !metaped::covers(x.cat)) lacks.push_back(x);
    }
    const bool trying = std::any_of(on.begin(), on.end(), [&own](uint32_t i) { return g_tatShown.count(i) && !own.count(i); });
    if (lacks.empty() || trying) { g_tatShort = 0; return; }
    if (g_tatShort <= 0) g_tatShort = now;
    if (now - g_tatShort < 0.2) return;
    g_tatShort = now + 1.0;  // (the next try, should it not hold)
    for (const auto& x : lacks) {
        metaped::PieceKey k = x.key;
        const bool known = x.keyAt >= 0 || metaped::pieceKey(copy, x.item, &k);
        const int there = known ? metaped::pieceLoaded(k) : -1;
        if (there == 0) {
            metaped::requestPiece(k, nullptr);
            g_tatShort = now;
        } else {
            util::log("Tattoo Here: %08X on the copy again: %d", x.item, there == 1 ? int(metaped::wearPiece(copy, k)) : -1);
        }
    }
}
// ---- Remove Tattoo ----
// The barber's menu, which sells the parlour's goods here, has a prompt for taking off only on its nail and make-up pages, so a tattoo you
// wear couldn't be taken off again. Its key takes the tattoo off your body and out of your inventory, as the game does with one that
// another replaces. Free, like everything in the Here menus.
// And what a purchase leaves behind: a tattoo that takes another one's place goes on in two steps, and the menu gets the looks of all its
// tiles ready between them, without the new one. The next tile bought then took that one off you again, though it stayed yours. So those
// looks are made again once the new tattoo is on, and one that went off but is still yours goes back on (the game deletes those that
// can't be worn together with the new one).
namespace tatOff {
constexpr uint64_t kPageHash = 0xBAA9445A745EAA01ull;   // the page of tiles
constexpr uint32_t kReload = 0x78567D;                  // (what the page shows, quietly): its tiles again, as after a purchase
constexpr uint64_t kTryOnHash = 0xEA6BA1171ED1D9DDull;  // the part that puts what is under the cursor on the copy
constexpr uint32_t kForgetLooks = 0x74E14F;             // (that part, 0): the looks it got ready for the tiles go, the next ones are made of what is on now
struct Page { uintptr_t at = 0, model = 0; uint32_t item = 0; };  // item: under the cursor
Page pageNow() {
    // the controller's list of pages, the open one, and in it the part that puts what is under the cursor on the copy
    const auto at = read<uintptr_t>(read<uintptr_t>(g_bCtl + 0x78) + 0x48);
    const auto type = uintptr_t(read<uint64_t>(at) & kObjectTypeMask);
    if (!g_bCtl || !at || !typeOk(type) || read<uint64_t>(type + 0x10) != kPageHash) return {};
    const auto tryOn = read<uintptr_t>(at + 0x40);
    return {at, read<uintptr_t>(at + 8), tryOn ? read<uint32_t>(tryOn + 0xAC) : 0};
}
bool wears(Ped who, uint32_t item) {
    std::vector<metaped::Worn> w;
    if (!item || !metaped::worn(who, &w)) return false;
    for (const auto& x : w) if (x.item == item) return isTattoo(x.cat);
    return false;
}
bool youWear(uint32_t item) { return wears(game::me(), item); }
bool youOwn(uint32_t item, inv::Found* f) {
    const Ped me = game::me();
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
    return inv != 0 && inv != -1 && inv::findMine(me, inv, item, f);
}
// A tattoo under the cursor that is yours: on you, or left in your inventory only (the tile says applied, and the menu sells it no more).
bool yours(uint32_t item, double now) {
    if (youWear(item)) return true;
    inv::Found f;
    return wears(hereShown(now), item) && youOwn(item, &f);
}
uint32_t g_item = 0;  // the last one looked at, and whether you wear it
bool g_yours = false, g_busy = false;
double g_look = 0;
bool tilesAgain() {
    const Page p = pageNow();
    const auto tryOn = p.at ? read<uintptr_t>(p.at + 0x40) : 0;
    const auto type = uintptr_t(read<uint64_t>(tryOn) & kObjectTypeMask);
    if (!tryOn || !typeOk(type) || read<uint64_t>(type + 0x10) != kTryOnHash || !callShared(kForgetLooks, {tryOn, 0})) return false;
    const auto goods = p.at ? read<uintptr_t>(p.at + 0x48) : 0;
    return goods && callShared(kReload, {goods, 0});
}
std::set<uint32_t> g_had, g_gone;  // the tattoos you wear; those that went since the last purchase was done
double g_wornNext = 0, g_settled = 0;
bool g_known = false;  // g_had was read since the menu opened
void putBack(const std::set<uint32_t>& gone) {
    const Ped me = game::me();
    for (const uint32_t item : gone) {
        inv::Found f;
        if (youWear(item) || !youOwn(item, &f)) continue;
        metaped::PieceKey k;
        bool on = false;
        if (metaped::pieceKey(me, item, &k)) {
            for (int i = 0; i < 60 && metaped::pieceLoaded(k) == 0; ++i) {
                if (i == 0) metaped::requestPiece(k, nullptr);
                WAIT(0);
            }
            on = metaped::pieceLoaded(k) == 1 && metaped::wearPiece(me, k);
        }
        util::log("Tattoo Here: %08X went off you with a purchase, but is still yours: %s", item, on ? "on again" : "FAILED to put it on again");
    }
}
void afterPurchase(double now) {
    if (now < g_wornNext) return;
    g_wornNext = now + 0.05;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(game::me(), &w) || w.empty()) return;
    std::set<uint32_t> on;
    for (const auto& x : w) if (x.item && isTattoo(x.cat)) on.insert(x.item);
    for (const uint32_t i : g_had) if (!on.count(i)) g_gone.insert(i);
    if (g_known && std::any_of(on.begin(), on.end(), [](uint32_t i) { return !g_had.count(i); })) g_settled = now + 0.25;
    g_had = on;
    g_known = true;
    if (g_settled <= 0 || now < g_settled) return;
    if (!jobs::post("Tattoo Here", [gone = g_gone] {
            if (!g_bCtl) return;
            putBack(gone);
            if (!tilesAgain()) util::log("%s", "Tattoo Here: the tiles stay as they were");
        })) return;  // the queue is full: again with the next look
    g_settled = 0;
    g_look = 0;
    g_gone.clear();
}
void takeOff(uint32_t item) {
    const Ped me = game::me();
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
    inv::Found f;
    const bool owned = youOwn(item, &f);
    std::string why;
    const bool worn = youWear(item), off = metaped::removeItem(me, item, &why);
    if (worn && !off) return util::log("Tattoo Here: %08X didn't come off you: %s. It stays yours", item, why.c_str());
    const int out = owned ? wallet::removeItemAt(me, item, f.guid) : -2;
    if (owned && out != 0) wardrobe::equip(inv, f.guid, false, 0xC2BB4AFAu);  // kept, but not worn
    // the page takes the same item for bought already
    const Page p = pageNow();
    if (p.at && read<uint32_t>(p.at + 0xA4) == item) {
        write64(p.at + 0xA0, read<uint32_t>(p.at + 0xA0));
        write64(p.at + 0xA8, read<uint64_t>(p.at + 0xA8) & ~(8ull << 32));
    }
    inv::Found still;
    for (int i = 0; out == 0 && i < 40 && inv::findMine(me, inv, item, &still); ++i) WAIT(0);
    const bool again = tilesAgain();
    util::log("Tattoo Here: %08X removed: off you %s%s, inventory %d, tiles %s", item, off ? "yes" : "no: ", off ? "" : why.c_str(), out, again ? "again" : "as they were");
}
void tick(double now) {
    if (vmUncertain) return;
    afterPurchase(now);
    static bool s_held = false;
    util::Pad pad{};
    const bool onPad = util::padState(&pad), held = ui::keyDown('E') || (onPad && (pad.buttons & 0x8000));
    const bool press = held && !s_held;
    s_held = held;
    if (g_busy) return;
    const Page p = pageNow();
    if (!p.model) return;
    if (p.item != g_item || now > g_look) {
        g_item = p.item;
        g_yours = yours(p.item, now);
        g_look = now + 0.25;
    }
    if (!g_yours || ui::isOpen()) return;
    if (!ui::hidden()) {
        static const char* const kKey[] = {"Y", "TRIANGLE", "X"};
        ui::hudPrompt(onPad ? kKey[std::clamp(util::padFamily(), 0, 2)] : "E", "Delete This Tattoo for Good");
    }
    if (!press) return;
    g_busy = true;
    g_look = 0;
    if (!jobs::post("Tattoo Here", [item = p.item] {
            if (g_bCtl) takeOff(item);
            for (int i = 0; i < 20 && youWear(item); ++i) WAIT(50);
            g_busy = false;
        })) g_busy = false;
}
void off() {
    g_item = 0;
    g_yours = g_busy = g_known = false;
    g_had.clear();
    g_gone.clear();
    g_settled = 0;
}
}  // namespace tatOff
void tattooTick(double now) {
    grillTab();
    tatOff::tick(now);
    if (now < g_tatNext) return;
    g_tatNext = now + 0.1;
    const Ped copy = hereShown(now);  // or you, when the menu shows you yourself
    if (copy == game::me() && !ENTITY::IS_ENTITY_VISIBLE(copy)) return;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(copy, &w) || w.empty()) return;
    std::set<uint32_t> on;
    std::string plus;
    static int s_cover = -1;
    int cover = 0;
    for (const auto& x : w) cover += x.item && metaped::covers(x.cat) ? 1 : 0;
    if (cover != s_cover) util::log("Tattoo Here: the copy wears %d clothes", s_cover = cover);
    for (const auto& x : w) {
        if (!x.item) continue;
        on.insert(x.item);
        if (!g_tatOn.empty() && !g_tatOn.count(x.item)) {
            plus += util::fmt(" %08X (%s)", x.item, metaped::name(x.cat).c_str());
            g_tatShown.insert(x.item);
            tatLook(x.cat, metaped::name(x.cat), x.item);
        }
    }
    if (!plus.empty()) util::log("Tattoo Here: on the copy now:%s", plus.substr(0, 400).c_str());
    g_tatOn = on;
    copyKeeps(copy, on, now);
}
bool g_dressOwed = false;  // the queue was full: your clothes back with the next frame that has room
void tattooOff() {
    tatOff::off();
    g_tatShown.clear();
    g_tatShort = 0;
    g_tatNow = kTatWhole;
    g_tatNew = true;
    g_tatOn.clear();
    g_tatNext = 0;
    g_double = Ped{};
    g_dressOwed = !jobs::post("Tattoo Here", [] { wardrobe::shopDressed(); });
}
void clipsOff() {  // the session is over: nothing posed any more, the dictionaries back
    for (const uint32_t d : g_clipDicts) STREAMING::REMOVE_ANIM_DICT(int(d));
    g_clipDicts.clear();
    if (!(g_fetched == Ped{}) && ENTITY::DOES_ENTITY_EXIST(g_fetched)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_fetched, g_fetchedFrom, FALSE, FALSE, FALSE, -1.0f);
    g_fetched = Ped{};
    g_tatPose = g_tatPosed = {};
    g_tatPosedOn = g_double = Ped{};
    g_tatPoseNext = g_smileNext = g_grillMute = 0;
    g_grillz = g_teethOff = g_headOn = false;
}
void nailPoseOff() {
    g_nailOnPed = g_nailBase = Ped{};
    if (!g_nailOn) return;
    g_nailOn = false;
    g_nailNext = 0;
    TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
    g_double = Ped{};
}

bool viewTaken() { return freecam::active() || spooner::active(); }  // theirs is the view (#378)
void barberCamOff() {
    if (g_bCam < 0) return;
    CAM::SET_CAM_ACTIVE(g_bCam, FALSE);
    CAM::DESTROY_CAM(g_bCam, FALSE);
    if (!viewTaken()) CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_bCam = -1;
}
// the session's own script cameras sit at the shop's chair (Lucia: the view jumped 5 km there on opening, while browsing
// and flew back for ~8 s after leaving): count the other active script cameras, optionally switch them off
// Asking about all 1,024 ids every frame took 25 ms of it (12 instead of 35 fps in these menus): the ids that exist are kept, and
// 32 more looked at each frame; all of them when a menu opens or another camera has taken the picture.
std::vector<int> g_cams;
int g_camsAt = 0;
void camsLook(bool all) {
    for (int i = 0; i < (all ? 1024 : 32); ++i, g_camsAt = (g_camsAt + 1) & 1023)
        if (CAM::DOES_CAM_EXIST(g_camsAt) && std::find(g_cams.begin(), g_cams.end(), g_camsAt) == g_cams.end()) g_cams.push_back(g_camsAt);
    g_cams.erase(std::remove_if(g_cams.begin(), g_cams.end(), [](int id) { return !CAM::DOES_CAM_EXIST(id); }), g_cams.end());
}
int barberOtherCams(bool off) {
    int n = 0;
    for (const int id : g_cams)
        if (id != g_bCam && CAM::IS_CAM_ACTIVE(id)) {
            ++n;
            if (off) CAM::SET_CAM_ACTIVE(id, FALSE);
        }
    return n;
}
void barberCamTakeBack() {
    if (g_bCam < 0) return;
    camsLook(!CAM::IS_CAM_RENDERING(g_bCam));
    const int n = barberOtherCams(true);
    if (n > 0 || !CAM::IS_CAM_RENDERING(g_bCam)) {
        CAM::SET_CAM_ACTIVE(g_bCam, TRUE);
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    }
}
// Kerosene unloaded (Insert) with a shop menu open: our camera off (as #378 does); the prices go back in barberfree::shutdown
void barberUnload() { clipsOff(); barberCamOff(); tattooStoreOff(); loadLimitOff(); }
// In and out without a cut: our camera starts where the game's stood and glides to the menu's view, and back at the end.
struct CamAt { Vector3 p; float pitch, yaw, fov; bool ok; };
CamAt g_glideFrom{}, g_camLast{};
float g_glide = 1.f;    // how far on the way in / out, 0..1
double g_glideNow = 0;  // its last frame
bool g_glideOut = false;  // on the way back already (Nails Here starts it while the menu closes)
double g_glideHeld = 0;  // waiting with the start since
constexpr float kGlideIn = 1.7f, kGlideOut = 1.3f;
float glideOn(double now, float whole) {  // a hitch of the game (the menu loads) doesn't make it jump ahead
    g_glide = (std::min)(1.f, g_glide + float(std::clamp(now - g_glideNow, 0.0, 0.05)) / whole);
    g_glideNow = now;
    return g_glide;
}
bool camRad() { return !game::rotUnitsKnown() || !game::rotIsDegrees(); }
CamAt gameCam() {
    const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float u = camRad() ? 57.2957795f : 1.f, fov = CAM::GET_GAMEPLAY_CAM_FOV();
    const float d = game::dist(c, game::coords(game::me()));
    return {c, rot.x * u, rot.z * u, fov, d < 12.f && fov > 5.f && fov < 120.f};
}
// What is on the screen: after a while of standing still the game shows you from a camera of its own, metres from the usual one
CamAt seenCam() {
    const Vector3 c = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const float u = camRad() ? 57.2957795f : 1.f, fov = CAM::GET_FINAL_RENDERED_CAM_FOV();
    if (game::dist(c, game::coords(game::me())) < 15.f && fov > 5.f && fov < 120.f) return {c, rot.x * u, rot.z * u, fov, true};
    return gameCam();
}
float turnBetween(float a, float b) { float d = std::fmod(b - a, 360.f); if (d > 180.f) d -= 360.f; if (d < -180.f) d += 360.f; return d; }
// The way (round her or over her, and which way round) is chosen when a flight starts and kept: the game's camera and the pose move on
// meanwhile, and at about a quarter turn the picture jumped from one way to the other.
bool g_wayRound = false;
float g_wayTurn = 0.f, g_wayArc = 0.f, g_wayAt = 0.f;
float nearTurn(float d, float was) { return d + 360.f * std::round((was - d) / 360.f); }
// On the way from a to b. Over more than a quarter turn it goes round the figure, else over the head: never through it.
CamAt camBetween(const CamAt& a, const CamAt& b, float s) {
    const float w = s * s * s * (s * (s * 6.f - 15.f) + 10.f), k = 0.01745329252f;
    const bool first = s <= 0.f || s < g_wayAt;
    g_wayAt = s;
    const float turn = first ? turnBetween(a.yaw, b.yaw) : nearTurn(turnBetween(a.yaw, b.yaw), g_wayTurn);
    g_wayTurn = turn;
    if (first) g_wayRound = std::fabs(turn) > 90.f || (g_glideOut && hereNails());  // (from over her hands: round her head, not over it)
    CamAt o = b;
    o.pitch = a.pitch + (b.pitch - a.pitch) * w;
    o.yaw = a.yaw + turn * w;
    o.fov = 2.f / k * std::atan(std::tan(a.fov * 0.5f * k) + (std::tan(b.fov * 0.5f * k) - std::tan(a.fov * 0.5f * k)) * w);
    const Vector3 at = game::coords(game::me());
    o.p = game::vec(a.p.x + (b.p.x - a.p.x) * w, a.p.y + (b.p.y - a.p.y) * w, a.p.z + (b.p.z - a.p.z) * w);
    if (g_wayRound) {
        const float ax = a.p.x - at.x, ay = a.p.y - at.y, bx = b.p.x - at.x, by = b.p.y - at.y;
        const float wa = std::atan2(ay, ax) / k, ra = std::sqrt(ax * ax + ay * ay), rb = std::sqrt(bx * bx + by * by);
        float round = turnBetween(wa, std::atan2(by, bx) / k);
        if (!first) round = nearTurn(round, g_wayArc);
        else if (std::fabs(round) > 60.f && round * turn < 0.f) round += turn > 0.f ? 360.f : -360.f;  // the way round the view turns
        g_wayArc = round;
        const float g = (wa + round * w) * k, rr = ra + (rb - ra) * w;
        o.p.x = at.x + std::cos(g) * rr;
        o.p.y = at.y + std::sin(g) * rr;
    }
    if (!g_glideOut && hereNails()) {
        // Nails Here, on the way in: over her shoulder or round her in one even arc, the hands in the middle all the way; the view narrows
        // once the head is behind it 
        const auto ray = [k](const CamAt& c, float d) {
            return game::vec(c.p.x - std::sin(c.yaw * k) * std::cos(c.pitch * k) * d, c.p.y + std::cos(c.yaw * k) * std::cos(c.pitch * k) * d, c.p.z + std::sin(c.pitch * k) * d);
        };
        const Vector3 from = ray(a, (std::max)(1.f, game::dist(a.p, at))), to = ray(b, g_nailView.dist);
        o.p.z += 0.7f * w * w * (1.f - w) / 0.148f;
        const Vector3 v = game::vec(from.x + (to.x - from.x) * w - o.p.x, from.y + (to.y - from.y) * w - o.p.y, from.z + (to.z - from.z) * w - o.p.z);
        o.pitch = std::atan2(v.z, std::sqrt(v.x * v.x + v.y * v.y)) / k;
        o.yaw = std::atan2(-v.x, v.y) / k;
        const float h = std::clamp((s - 0.45f) / 0.55f, 0.f, 1.f), n = h * h * h * (h * (h * 6.f - 15.f) + 10.f);
        o.fov = 2.f / k * std::atan(std::tan(a.fov * 0.5f * k) + (std::tan(b.fov * 0.5f * k) - std::tan(a.fov * 0.5f * k)) * n);
        return o;
    }
    // well over the head wherever it comes near her (not at the two ends, which stay as they are)
    const float dx = o.p.x - at.x, dy = o.p.y - at.y, d = std::sqrt(dx * dx + dy * dy);
    const float near01 = std::clamp((1.5f - d) / 1.0f, 0.f, 1.f), ends = std::clamp((std::min)(s / (g_glideOut ? 0.1f : 0.22f), (1.f - s) / 0.22f), 0.f, 1.f);  // out: up at once, you stand where the menu's figure was
    const float want = at.z + 1.45f, much = near01 * near01 * (3.f - 2.f * near01) * ends * ends * (3.f - 2.f * ends);
    if (!g_wayRound && o.p.z < want) o.p.z += (want - o.p.z) * much;
    return o;
}
void camPut(const CamAt& c) {
    const float u = camRad() ? 0.01745329252f : 1.f;
    CAM::SET_CAM_COORD(g_bCam, c.p, FALSE);
    CAM::SET_CAM_ROT(g_bCam, game::vec(c.pitch * u, 0.f, c.yaw * u), 2, FALSE);
}
// after the session: from the menu's last view to where the game's camera is now. true: there (or no way to go)
bool barberCamLeave(double now) {
    if (g_bCam < 0 || !g_camLast.ok) return true;
    const float before = g_glide, s = glideOn(now, kGlideOut);
    // The game's camera can be away (at the shop) while the session ends and is back in one go: what it jumps is made up for over half a second
    static CamAt was{}, off{};
    static double at = 0;
    CamAt to = gameCam();
    if (!to.ok) to = was.ok && before > 0.f ? was : g_glideFrom;
    if (!to.ok) to = g_camLast;
    if (before <= 0.f || !was.ok) off = {};
    else {
        const float fade = float(std::exp(-6.0 * std::clamp(now - at, 0.0, 0.2)));
        off.p = game::vec(off.p.x * fade, off.p.y * fade, off.p.z * fade);
        off.pitch *= fade; off.yaw *= fade; off.fov *= fade;
        const float yaw = turnBetween(to.yaw, was.yaw);
        if (game::dist(to.p, was.p) > 0.3f || std::fabs(yaw) > 12.f || std::fabs(to.fov - was.fov) > 4.f) {
            off.p = game::vec(off.p.x + was.p.x - to.p.x, off.p.y + was.p.y - to.p.y, off.p.z + was.p.z - to.p.z);
            off.pitch += was.pitch - to.pitch; off.yaw += yaw; off.fov += was.fov - to.fov;
        }
    }
    was = to;
    at = now;
    to.p = game::vec(to.p.x + off.p.x, to.p.y + off.p.y, to.p.z + off.p.z);
    to.pitch += off.pitch; to.yaw += off.yaw; to.fov += off.fov;
    const CamAt c = camBetween(g_camLast, to, s);
    camPut(c);
    if (hereNails() && g_camDof[6] != 0.f) CAM::_SET_CAM_FOCUS_DISTANCE(g_bCam, (std::max)(0.15f, game::dist(c.p, game::coords(game::me()))));
    CAM::SET_CAM_FOV(g_bCam, c.fov);
    barberCamTakeBack();
    return s >= 1.f && game::dist(off.p, Vector3{}) < 0.01f && std::fabs(off.yaw) < 0.3f;
}
// How far from `at` the camera can stand that way (up to `want`): turned with the stick beside a wall or a fridge it stood inside.
// The nearest of three looks, a little to both sides: it moves in before it gets there. In quickly, out again slowly.
float camRoom(const Vector3& at, float yaw, float pitch, float want, float dt) {
    static float s_in = 0.f;  // how far it has moved in
    static double s_seen = 0;
    const float k = 0.01745329252f, kGap = 0.14f, reach = want + kGap;
    float room = 9.f;
    for (const float side : {0.f, -9.f, 9.f}) {
        const float a = (yaw + side) * k, p = pitch * k;
        const Vector3 to = game::vec(at.x + std::sin(a) * std::cos(p) * reach, at.y - std::cos(a) * std::cos(p) * reach, at.z - std::sin(p) * reach);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(at, to, 1 | 2 | 16, game::me(), 7);  // the world, vehicles, objects; no people
        alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
        Vector3 e;
        memcpy(&e, end, sizeof e);
        room = (std::min)(room, game::dist(at, e));
    }
    const float need = (std::max)(0.f, want - (std::max)(0.3f, room - kGap));
    const double now = util::now();
    s_in = now - s_seen > 0.5 ? need : s_in + (need - s_in) * (1.f - std::exp((need > s_in ? -18.f : -5.f) * dt));
    s_seen = now;
    return (std::max)((std::min)(want, 0.3f), want - s_in);
}
// Moved in, it sees wider: as much of you in the picture as from where it wanted to stand
float roomFov(float fov, float want, float dist) {
    const float k = 0.01745329252f;
    return dist > want - 0.01f ? fov : (std::max)(fov, (std::min)(62.f, 2.f / k * std::atan(std::tan(fov * 0.5f * k) * want / dist)));
}
void barberCam(double now) {
    static const bool s_unload = util::onPluginUnload(&barberUnload);
    (void)s_unload;
    if (viewTaken()) return;
    const Ped me = hereShown(now);  // the copy the menu shows, you when there is none
    const float k = 0.01745329252f;
    if (g_bCam < 0) {
        g_bCam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
        if (g_bCam < 0) return;
        const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
        g_bYaw = std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k + 180.f;  // looking back at the face
        g_bPitch = hereNails() ? g_nailView.pitch : -6.f;
        g_bDist = hereNails() ? g_nailView.dist : 1.0f;
        g_bFov = hereNails() ? g_nailView.fov : 28.f;
        if (hereTattoo()) { g_bYaw = 0.f; g_tatNew = true; }  // the view gives the direction (from the second session on it was turned twice: her back)
        if (hereNails()) g_bYaw = 0.f;  // J / L only: the direction comes from the hands, every frame
        CAM::SET_CAM_ACTIVE(g_bCam, TRUE);
        g_glide = g_glideFrom.ok ? 0.f : 1.f;
        g_glideNow = g_glideHeld = now;
        g_camLast = {};
    }
    static double last = 0;
    const float dt = float((std::min)(0.1, (std::max)(0.0, now - last)));
    last = now;
    const float farthest = hereNails() ? 2.f : 4.f;
    if (ui::keyDown('J')) g_bYaw += 90.f * dt;
    if (ui::keyDown('L')) g_bYaw -= 90.f * dt;
    if (ui::keyDown('I')) g_bDist = (std::max)(hereTattoo() ? 0.3f : 0.5f, g_bDist - 1.2f * dt);
    if (ui::keyDown('K')) g_bDist = (std::min)(farthest, g_bDist + 1.2f * dt);
    // the pad, as in Dudlydooo's wardrobe previews (#378): the right stick turns round you, LT / RT zoom out / in. Read along only
    // (no pads::keepCameraPad, which would take the d-pad, A and B from the shop's menu too); only LT / RT are kept from the game:
    // its shop camera zooms with them as well, and the picture went to and fro between the two
    pads::keepTriggers();
    util::Pad pad;
    if (util::padState(&pad)) {
        const float x = std::clamp(float(pad.rx) / 32767.f, -1.f, 1.f);
        if (std::fabs(x) > 0.15f) g_bYaw += x * 65.f * dt;
        const float z = (float(pad.leftTrigger) - float(pad.rightTrigger)) / 255.f;
        if (std::fabs(z) > 0.05f) g_bDist = std::clamp(g_bDist + z * 0.9f * dt, hereTattoo() ? 0.3f : 0.45f, farthest);
    }
    Vector3 t;
    float yaw = g_bYaw, dist = g_bDist;
    if (hereNails()) {
        // from her own direction, on the middle between the wrists; right / up: how far (m) that stands off the middle of the picture
        const Vector3 a = PED::GET_PED_BONE_COORDS(me, 22798, game::vec(0.f, 0.f, 0.f)), b = PED::GET_PED_BONE_COORDS(me, 34606, game::vec(0.f, 0.f, 0.f));
        t = game::vec((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
        const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
        yaw += std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k + 180.f + g_nailView.yaw;
        const float sp = -std::sin(g_bPitch * k), cp = std::cos(g_bPitch * k), sy = std::sin(yaw * k), cy = std::cos(yaw * k);  // the picture's right and up
        t = game::vec(t.x - cy * g_nailView.right - sy * sp * g_nailView.up, t.y - sy * g_nailView.right + cy * sp * g_nailView.up, t.z + cp * g_nailView.up);
        // the hands move a little: the view goes after them slowly
        static Vector3 st;
        static double seen = 0;
        const float go = now - seen > 0.5 || now - g_nailShown < 0.8 ? 1.f : 1.f - std::exp(-2.f * dt);
        seen = now;
        st = game::vec(st.x + (t.x - st.x) * go, st.y + (t.y - st.y) * go, st.z + (t.z - st.z) * go);
        t = st;
    } else if (hereTattoo()) {
        const Vector3 zero = game::vec(0.f, 0.f, 0.f);
        const Vector3 a = PED::GET_PED_BONE_COORDS(me, g_tatNow.from, zero), b = PED::GET_PED_BONE_COORDS(me, g_tatNow.to, zero);
        t = game::vec(a.x + (b.x - a.x) * g_tatNow.at, a.y + (b.y - a.y) * g_tatNow.at, a.z + (b.z - a.z) * g_tatNow.at);
        if (g_tatNow.from == g_tatNow.to && g_tatNow.from == kBHead && g_tatNow.dist < 0.6f) t.z += g_tatNow.at;  // (a height, for a piercing)
        if (g_grillz) t.z -= 0.04f;  // the head's bone is level with the nose
        const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
        const float want = std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k + 180.f + g_tatNow.az;
        // the view glides from place to place
        static Vector3 st;
        static float sYaw = 0.f, sPitch = 0.f, sDist = 0.f;
        if (g_tatNew) { g_tatNew = false; sYaw += g_bYaw; g_bYaw = 0.f; g_bDist = g_tatNow.dist; }  // on from where you had turned it
        static double seen = 0;
        const float w = now - seen > 0.5 ? 1.f : 1.f - std::exp(-7.f * dt);
        seen = now;
        if (w >= 1.f) { st = t; sYaw = want; sPitch = g_tatNow.pitch; sDist = g_bDist; }
        float turn = std::fmod(want - sYaw, 360.f);
        if (turn > 180.f) turn -= 360.f;
        if (turn < -180.f) turn += 360.f;
        sYaw += w >= 1.f ? turn * w : std::clamp(turn * w, -240.f * dt, 240.f * dt);  // (a turn right round her started with 30 degrees a frame)
        sPitch += (g_tatNow.pitch - sPitch) * w;
        sDist += (g_bDist - sDist) * w;
        // quick from place to place, slow once there: following each breath and shift of weight made the whole picture sway
        const float far_ = std::clamp((game::dist(st, t) - 0.03f) / 0.09f, 0.f, 1.f);
        const float wp = w >= 1.f ? 1.f : 1.f - std::exp(-(0.7f + 6.3f * far_) * dt);
        st = game::vec(st.x + (t.x - st.x) * wp, st.y + (t.y - st.y) * wp, st.z + (t.z - st.z) * wp);
        t = st;
        yaw = sYaw + g_bYaw;
        g_bPitch = sPitch;
        dist = sDist;
    } else {
        t = PED::GET_PED_BONE_COORDS(me, 21030, game::vec(0.f, 0.f, 0.f));  // the head
        // breathing and shifting feet moved the whole picture 2 to 4 cm: the view goes after the head slowly, as the shop's stands still
        static Vector3 st;
        static double seen = 0;
        if (t.x != 0.f || t.y != 0.f) {
            const float go = now - seen > 0.5 || g_glide < 0.3f || game::dist(st, t) > 0.3f ? 1.f : 1.f - std::exp(-0.7f * dt);
            seen = now;
            st = game::vec(st.x + (t.x - st.x) * go, st.y + (t.y - st.y) * go, st.z + (t.z - st.z) * go);
            t = st;
        }
    }
    const bool gone = !hereNails() && t.x == 0.f && t.y == 0.f;
    if (gone) { t = game::coords(me); t.z += 0.62f; }
    float fov = g_bFov;
    if (hereNails() && dist > g_nailView.dist) {  // zooming out widens the view: farther off the camera stood in the next wall
        fov = 2.f / k * std::atan(std::tan(g_bFov * 0.5f * k) * dist / g_nailView.dist);
        dist = g_nailView.dist;
    }
    if (!hereNails() && !gone) {  // (the nails' view stays 0.95 m from the hands)
        const float want = dist;
        dist = camRoom(t, yaw, g_bPitch, want, dt);
        fov = roomFov(fov, want, dist);
    }
    const Vector3 f = game::vec(-std::sin(yaw * k) * std::cos(g_bPitch * k), std::cos(yaw * k) * std::cos(g_bPitch * k), std::sin(g_bPitch * k));
    CamAt put{game::vec(t.x - f.x * dist, t.y - f.y * dist, t.z - f.z * dist), g_bPitch, yaw, fov, true};
    float focus = dist - g_camDof[7];
    if ((gone || game::dist(put.p, game::coords(game::me())) > 30.f) && g_camLast.ok) put = g_camLast;  // the copy is just gone: its place reads 0, 0, 0
    if (g_glide < 1.f && g_glideFrom.ok) {
        // the menu's figure and its pose take the game a hitch: off only when they stand
        const auto s = read<uintptr_t>(g_bCtl + 0x108);
        if (g_glide <= 0.f && now - g_glideHeld < 3.0 && !(s && (read<uint32_t>(s + 0x80) & 0x10))) g_glideNow = now;
        put = camBetween(g_glideFrom, put, glideOn(now, kGlideIn));
        focus = game::dist(put.p, t) - g_camDof[7];
    }
    camPut(put);
    g_camLast = put;
    if (hereNails() && g_camDof[6] != 0.f) {  // before the FOV: it throws the FOV away
        alignas(16) static uint8_t d[0x20];
        memset(d, 0, sizeof d);
        memcpy(d, g_camDof, 24);
        const int bits = int(g_camDof[6]);
        for (int i = 0; i < 4; ++i) d[0x18 + i] = bits >> i & 1;
        if (bits < 16) CAM::_SET_CAM_DOF_PARAMS(g_bCam, Any(reinterpret_cast<uint64_t>(d)));
        if (g_camDof[7] > 0.f) CAM::_SET_CAM_FOCUS_DISTANCE(g_bCam, (std::max)(0.15f, focus));
    }
    CAM::SET_CAM_FOV(g_bCam, put.fov);
    barberCamTakeBack();
}
// The wardrobe keeps the game's own camera. Only where a room is too narrow for it (it stood behind the wall) this one takes its place:
// the same look, before the wall, and wider for it
int g_wCam = -1;
void wardCamOff() {
    if (g_wCam < 0) return;
    CAM::SET_CAM_ACTIVE(g_wCam, FALSE);
    CAM::DESTROY_CAM(g_wCam, FALSE);
    if (!viewTaken()) CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_wCam = -1;
}
// The free way from you to a view of the menu, and how far it stands from you
float wardRoom(const CamAt& c, Vector3 fig, float* whole, Vector3* at, Vector3* f) {
    const float k = 0.01745329252f, flat = std::cos(c.pitch * k);
    *f = game::vec(-std::sin(c.yaw * k) * flat, std::cos(c.yaw * k) * flat, std::sin(c.pitch * k));
    *whole = ((fig.x - c.p.x) * f->x + (fig.y - c.p.y) * f->y) / (flat * flat);
    *at = game::vec(c.p.x + f->x * *whole, c.p.y + f->y * *whole, c.p.z + f->z * *whole);
    float room = *whole;
    const Vector3 body = game::vec(fig.x, fig.y, at->z);  // (from you, not from the middle of the picture: a door beside you is no wall)
    for (const float side : {-0.2f, 0.f, 0.2f}) {  // the walls beside the lens as well
        const Vector3 to = game::vec(c.p.x + std::cos(c.yaw * k) * side, c.p.y + std::sin(c.yaw * k) * side, c.p.z);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(body, to, 1 | 2 | 16, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
        Vector3 e;
        memcpy(&e, end, sizeof e);
        room = (std::min)(room, game::dist(body, e) - 0.14f);
    }
    return room;
}
void wardCam(double now) {
    static CamAt s_was{}, s_full{};  // the last picture, and the menu's view of all of you
    static Vector3 s_ours{};
    static int s_shown = 0, s_still = 0;
    static bool s_left = false;  // the menu's camera has been closer since ours went
    if (!g_shopCtl || !read<uintptr_t>(g_shopCtl + 0x68) || freecam::active() || spooner::active()) {
        wardCamOff();
        s_full.ok = s_was.ok = false;
        return;
    }
    static const bool s_unload = util::onPluginUnload(&wardCamOff);
    (void)s_unload;
    const CamAt c = seenCam(), was = s_was;
    s_was = c;
    static double s_chosen = 0;  // when a list was chosen last: only then the menu's camera goes closer, not for LB / RB
    util::Pad pad;
    if (ui::keyDown(VK_SPACE) || ui::keyDown(VK_RETURN) || ui::keyDown(VK_LBUTTON) || (util::padState(&pad) && (pad.buttons & 0x1000))) s_chosen = now;
    if (g_wCam >= 0) {
        // The menu goes closer for a list of tops, shoes and so on and shows its own camera again by itself: ours is over then
        if (game::dist(c.p, s_ours) < 0.02f) { s_shown = 100; return; }
        if (++s_shown < 4) return;
        CAM::SET_CAM_ACTIVE(g_wCam, FALSE);
        CAM::DESTROY_CAM(g_wCam, FALSE);
        g_wCam = -1;
        s_left = now - s_chosen > 0.6;
        s_still = 0;
        if (s_left && s_full.ok) s_was = s_full;
    }
    if (!c.ok || !was.ok) return;
    const Vector3 fig = game::coords(hereShown(now));
    const bool still = game::dist(c.p, was.p) < 0.002f && std::fabs(c.yaw - was.yaw) < 0.05f;
    s_still = still ? s_still + 1 : 0;
    if (s_full.ok && game::dist(c.p, s_full.p) > 0.4f) s_left = true;
    if (s_full.ok && !s_left && s_still < 4) return;  // only just setting out for the closer view
    float whole = 0.f, room = 0.f;
    Vector3 at{}, f{};
    CamAt view = c;
    if (!still) {  // on its way back from a closer view: straight to the end of it, else the wall shows for a moment
        if (!s_full.ok || game::dist(c.p, s_full.p) > game::dist(was.p, s_full.p)) return;
        room = wardRoom(c, fig, &whole, &at, &f);
        if (room > whole - 0.02f) return;
        view = s_full;
    }
    room = wardRoom(view, fig, &whole, &at, &f);
    if (whole < (s_full.ok ? 0.6f : 2.8f) || whole > 3.9f) return;  // the menu's view isn't there yet
    if (!s_full.ok) s_full = c;
    if (room > whole - 0.05f) return;
    room = (std::max)(room, 0.8f);
    g_wCam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
    if (g_wCam < 0) return;
    const float u = camRad() ? 0.01745329252f : 1.f;
    s_ours = game::vec(at.x - f.x * room, at.y - f.y * room, at.z - f.z * room);
    s_shown = 0;
    CAM::SET_CAM_COORD(g_wCam, s_ours, FALSE);
    CAM::SET_CAM_ROT(g_wCam, game::vec(view.pitch * u, 0.f, view.yaw * u), 2, FALSE);
    CAM::SET_CAM_FOV(g_wCam, roomFov(view.fov, whole, room));
    CAM::SET_CAM_ACTIVE(g_wCam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    util::log("Wardrobe Anywhere: a wall before the camera: %.2f of %.2f m, fov %.0f", room, whole, roomFov(view.fov, whole, room));
}
// The menu hides you a few frames before its copy stands, and takes the copy away before you're back (0.05 to 0.25 s with nobody in the
// picture): you fill those gaps yourself.
void hereFill(double now, bool leaving, uint32_t flags) {
    const Ped me = game::me();
    if (!leaving && (flags & 0x48)) g_doubleNext = 0;  // the copy comes about now: looked for every frame
    const Ped who = leaving ? (g_double == Ped{} ? me : g_double) : hereShown(now);
    const bool copy = !(who == me) && ENTITY::DOES_ENTITY_EXIST(who) && ENTITY::IS_ENTITY_VISIBLE(who);
    if (copy && g_meShown && !leaving) { ENTITY::SET_ENTITY_VISIBLE(me, FALSE); g_meShown = false; }
    if (!copy && !ENTITY::IS_ENTITY_VISIBLE(me)) {
        ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
        g_meShown = true;
        util::log("Barber Here: nobody in the picture: you, visible now %d", ENTITY::IS_ENTITY_VISIBLE(me) ? 1 : 0);
    }
}
uint64_t playerEntity(uintptr_t image) {
    const Ped me = game::me();
    using Resolve = uint64_t (*)(const void*);  // the game's fwGuid -> fwEntity* (1.0.2.1)
    return reinterpret_cast<Resolve>(image + 0x350170)(&me);
}
}  // namespace

// every frame (wardrobe::tick): the camera while the menu is open, the end of the session
// End a session that never got ready (started while the player was on the phone, it stayed at flags 4 and blocked
// every later start). With the session's real end (89FC5C, as the early end): the controller's abort (8C26EC) left every
// later session without menu entries.
bool barberAbort(uintptr_t ctl) {  // false: the queue is full
    return jobs::post("Barber Here", [ctl] {
        const auto image = reinterpret_cast<uintptr_t>(getGameBase());
        const auto script = currentStoryScript();
        const auto s = read<uintptr_t>(ctl + 0x108);
        if (!image || !script.shared || vmUncertain || !s) return;
        uint64_t one[1] = {s};
        uint64_t r = 0;
        FunctionRef f{0x89FC5C, 0, script.shared};
        const bool ok = callOnStoryScript(image + kScriptCall, script, &f, 1, one, 1, &r);
        util::log("Barber Here: the session never got ready: ended (%s)", ok ? "ok" : "FAILED");
        barberfree::freeOff();
        tattooStoreOff();
        wardrobe::shopDressed();
    });
}
bool sessionLives(uintptr_t ctl) {
    const auto s = read<uintptr_t>(ctl + 0x108);
    return s && read<uint32_t>(s + 0x80) != 0;
}
void vccTick(double now);
// Tattoo Here was open when Kerosene was reloaded: your clothes back once you've left the menu.
void clothesLeft() {
    static int s_step = 0;  // 0 not looked yet, 1 waiting for the menu, 2 nothing (more) to do
    static uint64_t s_ctl = 0;
    if (s_step == 2) return;
    if (s_step == 0) {
        s_step = wardrobe::shopLeft(&s_ctl) ? 1 : 2;
        if (s_step == 1) util::log("%s", "Tattoo Here: a reload came before your clothes were back");
        return;
    }
    if (!currentStoryScript().shared || (s_ctl && sessionLives(uintptr_t(s_ctl)))) return;
    if (jobs::post("Tattoo Here", [] {
            if (!ENTITY::IS_ENTITY_VISIBLE(game::me())) ENTITY::SET_ENTITY_VISIBLE(game::me(), TRUE);
            wardrobe::shopDressed();
        })) s_step = 2;
}
// ---- A tattoo over another one (Kerosene #446, here_looks.cpp) ----
// The game does that in two steps: it takes the old one off, then puts on a look made of two copies, your clothes and the tile's own copy
// of your body with the new tattoo. In between the menu builds its tiles again and releases their copies, the one the second step is
// waiting for among them: what went on was the clothes alone, without a head, a body, hair or tattoos, and that was what the game wrote
// into your record too.
// So for a moment after your look was written into the record (the end of the first step) a released copy is kept, and goes a few
// seconds later. One replacement leaves about 24 of them, so a few in a row fill the room there is: then the oldest ones go early, never
// one the second step may still need (a full list once let the new ones go instead: no head and no body again after the third in 6 seconds).
// Game build 1.0.2.1 only (nhook checks the handlers' first bytes).
namespace keptLooks {
constexpr uint32_t kReleaseRva = 0x3E8EE50u;   // _RELEASE_OUTFIT_COLLECTION(collection)
constexpr uint32_t kToRecordRva = 0x3E83650u;  // _COPY_OUTFIT_COLLECTION_TO_PERSCHAR_OUTFIT(character, collection, which)
constexpr uint64_t kReleaseNative = 0x8D7FC24751107432ull;
constexpr uint64_t kOpenMs = 1500, kKeepMs = 6000;  // the second step used its copy 0.6 s after the first one's end
constexpr size_t kMost = 72;                        // kept at once: about three replacements
// The game has 192 places for collections (about 70 taken in the open world, a menu's tiles about 14 more) and hands out none when they're full.
constexpr uint32_t kPlacesRva = 0x78A34D4u, kFirstRva = 0x78A34D8u;  // how many, and the first of them (0x80 each: +7A taken, +7E still going)
constexpr uint32_t kPlaces = 192;
constexpr int kRoom = 32;  // left free for the menu's next tiles
using nhook::Call;
struct Kept { int handle; uint64_t since; };
void (*g_release)(void*) = nullptr;
void (*g_toRecord)(void*) = nullptr;
std::mutex g_lock;  // the game's scripts run on several threads
std::vector<Kept> g_kept;
std::atomic<uint64_t> g_until{0};
std::atomic<int> g_early{0};  // the oldest ones released before their time since the last line
std::atomic<int> g_records{0}, g_held{0}, g_let{0};  // for the lab: looks written, copies kept, copies released since the start
bool g_on = false;
thread_local bool t_ours = false;  // a kept copy that goes now: through the hook too, but not kept again

// How many places the game has left; kPlaces if that can't be told.
int placesLeft() {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!image || read<uint32_t>(image + kPlacesRva) != kPlaces) return int(kPlaces);
    using Table = std::array<std::array<uint8_t, 0x80>, kPlaces>;
    static Table s_table;  // (under g_lock)
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(image + kFirstRva), &s_table, sizeof s_table, nullptr)) return int(kPlaces);
    int left = 0;
    for (const auto& place : s_table) left += !place[0x7A] && !place[0x7E] ? 1 : 0;
    return left;
}
void letGo(const Call& like, int handle) {
    uint64_t arg = uint32_t(handle);
    Call one = like;
    one.args = &arg;
    g_release(&one);
}
void toRecordStub(void* c) {
    g_toRecord(c);
    g_until = GetTickCount64() + kOpenMs;
    ++g_records;
}
void releaseStub(void* c) {
    const auto* call = static_cast<const Call*>(c);
    const uint64_t now = GetTickCount64();
    if (!t_ours && now < g_until && call && call->args && call->count == 1) {
        const int handle = int(uint32_t(call->args[0]));
        std::vector<int> early;
        std::unique_lock<std::mutex> l(g_lock);
        const bool again = std::any_of(g_kept.begin(), g_kept.end(), [handle](const Kept& k) { return k.handle == handle; });
        if (again) return;
        if (handle != -1) {
            const int left = placesLeft();
            while (!g_kept.empty() && now - g_kept.front().since > kOpenMs && (g_kept.size() >= kMost || left + int(early.size()) < kRoom)) {
                early.push_back(g_kept.front().handle);
                g_kept.erase(g_kept.begin());
            }
            g_kept.push_back({handle, now});
            l.unlock();
            for (const int h : early) letGo(*call, h);
            g_early += int(early.size());
            g_let += int(early.size());
            ++g_held;
            return;
        }
    }
    g_release(c);
}
void unhook() {
    nhook::detach(kReleaseRva);
    nhook::detach(kToRecordRva);
}
void unload() {  // nocat: the plugin goes: nobody would release the kept ones after it
    std::vector<Kept> all;
    { std::lock_guard<std::mutex> l(g_lock); all.swap(g_kept); }
    t_ours = true;
    for (const Kept& k : all) vh::invoke<void>(kReleaseNative, k.handle);
    t_ours = false;
    if (g_on) unhook();
    g_on = false;
}
// Every frame: `session` while Tattoo Here runs. The hooks stay until the last kept copy is released.
void tick(bool session) {
    if (session && !g_on) {
        static const bool s_unload = util::onPluginUnload(&unload);
        (void)s_unload;
        g_on = nhook::attach(kReleaseRva, releaseStub, &g_release) && nhook::attach(kToRecordRva, toRecordStub, &g_toRecord);
        static bool s_said = false;
        if (!g_on) {
            unhook();
            if (!s_said) util::log("%s", "Tattoo Here: the copies of your look can't be kept on this build: don't replace a tattoo");
        } else if (!s_said) util::log("%s", "Tattoo Here: the copies of your look are kept while a tattoo replaces another");
        s_said = true;
    }
    if (!g_on) return;
    const uint64_t now = GetTickCount64();
    std::vector<int> due;
    bool empty;
    {
        std::lock_guard<std::mutex> l(g_lock);
        for (auto it = g_kept.begin(); it != g_kept.end();)
            if (now - it->since > kKeepMs) { due.push_back(it->handle); it = g_kept.erase(it); }
            else ++it;
        empty = g_kept.empty();
    }
    if (empty || !due.empty())
        if (const int early = g_early.exchange(0)) util::log("Tattoo Here: %d copies of your look released early: several tattoos in a row", early);
    if (!due.empty()) {
        // (g_until stays: the next purchase may be between its two steps right now)
        t_ours = true;
        for (const int h : due) vh::invoke<void>(kReleaseNative, h);
        t_ours = false;
        g_let += int(due.size());
        util::log("Tattoo Here: %zu copies of your look released", due.size());
    }
    if (!session && empty && now >= g_until) {
        unhook();
        g_on = false;
    }
}
}  // namespace keptLooks

// ---- The game's own lock on its shops (Kerosene #446, here_lock.cpp) ----
// A shop controller drops a start without a word while something else locks its key ("barber"). A mission does, and so does a load; the
// game's small pastimes do too (key E2B88C6A: the scene at home after a load is one), and that one has no end while you only stand there.
// A pastime alone doesn't keep our menus out: the start is taken under a key of our own.
namespace shopLock {
enum class Lock { Free, Pastime, Held };
constexpr uint64_t kKeyHeld = 0x5BCEDE49ECAADB25ull;              // is this key locked by something else?
constexpr uint64_t kAddLocked = 0xB08642659114809Dull;            // (holder, key, 0): the holder locks this key too, at once if it's on
constexpr uint64_t kDropLocked = 0x98681D8AAD9781C2ull;           // (holder, key): no longer
constexpr uint32_t kProbe = 0x4B686570u;                          // no key of the game either
// Everything that locks the barber or the wardrobe, but for the pastimes (95D37E3D: missions and loads)
constexpr uint32_t kHolders[] = {0x95D37E3Du, 0x4E3759DBu, 0xE7E965D1u, 0xB1F0ADAAu, 0x61C1B6BFu, 0x0C89E461u, 0x3C747756u, 0x92157EA2u};
constexpr uint32_t kOurKey = 0x4B686572u;                         // no key of the game
constexpr uint32_t kConditionIndex = 0x51AF;                      // the condition "my key is free": +0x10 the key, +0x14 what it holds of it
constexpr uint64_t kConditionHash = 0xB726B229B2A7A1F3ull;
uintptr_t g_condition = 0, g_lockCtl = 0;  // under our key just now, and whose it is
uint32_t g_was = 0;

bool ready() {
    static const bool ok = game::nativeOk(kKeyHeld) && game::nativeOk(kAddLocked) && game::nativeOk(kDropLocked);
    return ok;
}
bool isOfType(uintptr_t object, uintptr_t type) { return object && type && uintptr_t(read<uint64_t>(object) & kObjectTypeMask) == type; }
bool held(uint32_t key) { return (vh::invoke<int>(kKeyHeld, key) & 0xFF) != 0; }
bool heldForGood() {  // by more than a pastime: a key of our own under all the others, only for the question
    for (const uint32_t h : kHolders) vh::invoke<void>(kAddLocked, h, kProbe, 0);
    const bool yes = held(kProbe);
    for (const uint32_t h : kHolders) vh::invoke<void>(kDropLocked, h, kProbe);
    return yes;
}
bool setKey(uintptr_t condition, uint32_t key) {
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(condition + 0x10), &key, sizeof key, nullptr) != 0;
}
uintptr_t conditionOf(ScriptContext script, uintptr_t ctl) {  // the controller's conditions: +0x10, their list +8 {.. +8 items, +0x10 how many}
    const auto type = typeRecord(script.shared, kConditionIndex, kConditionHash);
    const auto list = read<uintptr_t>(read<uintptr_t>(ctl + 0x10) + 8), items = read<uintptr_t>(list + 8);
    if (!type || !list || !items) return 0;
    for (int o = 8; o < 0x100; o += 8)
        if (const auto c = read<uintptr_t>(items + o); c > 0x10000 && !(c & 7) && isOfType(c, type)) return c;
    return 0;
}
void back() {  // the condition has its own key again. What it took under ours it gives back by itself
    if (!g_condition) return;
    if (const auto script = currentStoryScript(); isOfType(g_condition, typeRecord(script.shared, kConditionIndex, kConditionHash)) &&
                                                  read<uint32_t>(g_condition + 0x10) == kOurKey)
        setKey(g_condition, g_was);
    g_condition = 0;
}
void tick() {  // the start was taken or dropped (+0x20 bit 1: asked for)
    if (g_condition && !(read<uint32_t>(g_lockCtl + 0x20) & 1)) back();
}
Lock of(ScriptContext script, uintptr_t ctl) {
    back();
    if (!ready()) return Lock::Free;
    const auto c = conditionOf(script, ctl);
    const uint32_t key = c ? read<uint32_t>(c + 0x10) : 0;
    if (!key || !held(key)) return Lock::Free;
    return heldForGood() ? Lock::Held : Lock::Pastime;
}
bool pass(ScriptContext script, uintptr_t ctl) {  // right before the start
    static const bool s_unload = util::onPluginUnload(&back);
    (void)s_unload;
    const auto c = conditionOf(script, ctl);
    if (!c || held(kOurKey)) return false;
    g_was = read<uint32_t>(c + 0x10);
    if (!setKey(c, kOurKey)) return false;
    g_condition = c, g_lockCtl = ctl;
    return true;
}
}  // namespace shopLock

// A menu that ends before you could use it, or never gets ready, is opened once more by itself (Kerosene #446, here_shop.cpp).
int g_try = 0;
double g_again = 0;      // when
double g_lockSince = 0;  // waiting for the game to let go of its shops (a load, a mission): since when
bool g_bLeft = false;    // you left the menu yourself
void hereStart();
void hereAgain(double now) {
    if (g_again <= 0 || now < g_again || g_bCtl) return;
    const double at = g_again;
    g_again = 0;  // (the start may set the next one)
    if (!jobs::post("Barber Here", [] { hereStart(); })) g_again = at;
}
void barberTick(double now) {
    hereAgain(now);
    if (g_dressOwed && !g_bCtl) g_dressOwed = !jobs::post("Tattoo Here", [] { wardrobe::shopDressed(); });
    keptLooks::tick(g_bCtl && hereTattoo());
    shopLock::tick();
    if (!g_here) alone();  // so that the next copy after a reload knows this one is still there
    clothesLeft();
    vccTick(now);
    loadLimitTick(now);
    standTick(now);
    wardCam(now);
    if (g_bAfterUntil > 0 && viewTaken()) {  // Freecam came on during the way back: nothing left to hand over
        barberCamOff();
        g_bAfterUntil = 0;
    }
    if (g_bAfterUntil > 0) {  // after the session: the game camera flies back from the shop's chair (~10 s, Lucia); ours stays until
        // it is near you again, then it hands over without a blend
        // (the gameplay camera's own coordinate is already near you while the view flies: no use as a test)
        const bool back = barberCamLeave(now);
        static double quietSince = 0;
        // the game's own follow camera stays active the whole time: wait only for the
        // session's cameras at the shop's chair (17/145, far away) to be gone
        int farCams = 0;
        const Vector3 here = game::coords(game::me());
        for (const int id : g_cams)
            if (id != g_bCam && CAM::DOES_CAM_EXIST(id) && game::dist(CAM::GET_CAM_COORD(id), here) > 100.f) ++farCams;
        if (farCams > 0) quietSince = 0;        else if (quietSince == 0) quietSince = now;
        if (now > g_bAfterUntil || (back && quietSince > 0 && now - quietSince > 0.1 && now > g_bAfterUntil - 14.5)) {
            util::log("Barber Here: camera handed back %.1f s after the session", now - (g_bAfterUntil - 15.0));
            barberCamOff();
            g_bAfterUntil = 0;
            quietSince = 0;
        }
    }
    if (barberSync::takeReplaced()) {  // the exit was kept here: no exit animation either
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
        util::log("Barber Here: the exit stays where you stand");
        g_bGroundUntil = 0;  // no put-back needed: the placement is skipped (the check below stays as a log)
    }
    if (g_bGroundUntil > 0) {  // the kept exit set Jason down ~0.5 m in the air: back on the spot he started from
        const Ped me = game::me();
        const Vector3 c = game::coords(me);
        const float dx = c.x - g_bPos.x, dy = c.y - g_bPos.y;
        if (dx * dx + dy * dy < 9.f && std::fabs(c.z - g_bPos.z) > 0.15f) {
            util::log("Barber Here: set down %.2f m off the spot he started from: put back", c.z - g_bPos.z);
            // (no offset: the start spot is the ped's own coordinate; game::teleport adds the ped's height and set him 1 m up)
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, g_bPos, FALSE, FALSE, FALSE, -1.0f);
        }
        if (now > g_bGroundUntil) g_bGroundUntil = 0;
    }
    if (!g_bCtl) return;
    // Ended before it was ready, the session stays on the controller: the camera stood still and every later start found a menu open
    static double s_deadSince = 0;
    // (it may even stay alive when the call to end it failed: given up after 5 s, else you'd stay in underwear and the prices at 0)
    static double s_abort = 0;
    if (!g_bAborted) s_abort = 0;
    else if (s_abort == 0) s_abort = now;
    const bool dead = g_bAborted && (!sessionLives(g_bCtl) || now - s_abort >= 5.0);
    if ((hereFlags() & 0x20) != 0) g_bLeft = true;
    if (!dead) s_deadSince = 0;
    else if (s_deadSince == 0) s_deadSince = now;
    const bool on = read<uint64_t>(g_bCtl + 0x108) != 0 && !(dead && now - s_deadSince > 1.0);
    // The menu shows a copy of you and hides you; seldom it makes none and the picture stays empty: you then
    static double s_noneSince = 0;
    if (on && g_bSeen && now - g_bSince > 4.0) {
        const Ped me = game::me();
        if (hereShown(now) == me && !ENTITY::IS_ENTITY_VISIBLE(me)) {
            if (s_noneSince == 0) s_noneSince = now;
            else if (now - s_noneSince > 2.0) {
                ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
                util::log("%s", "Barber Here: the menu made no copy of you: you are shown yourself");
                s_noneSince = 0;
            }
        } else s_noneSince = 0;
    }
    const bool posing = on && g_bSeen && !g_glideOut;  // not on you, once the copy is gone
    if (posing && hereTattoo()) { tattooTick(now); tattooPose(now); hereFace(now); }
    if (posing && !hereTattoo() && !hereNails()) hereFace(now);
    if (posing && hereNails()) nailPose(now);
    if (on && g_bSeen) {
        const auto s = read<uintptr_t>(g_bCtl + 0x108);
        if (!g_glideOut && g_camLast.ok && s && (read<uint32_t>(s + 0x80) & 0x20) != 0) { g_glideOut = true; g_glide = 0.f; g_glideNow = now; }
        if (g_limitCode) g_limitUntil = now + 2.0;  // the lists load quickly as long as the menu is open
        if (g_glideOut || g_meShown || now - g_bSince < 3.0) hereFill(now, g_glideOut, s ? read<uint32_t>(s + 0x80) : 0u);
        if (g_glideOut) barberCamLeave(now);
        else barberCam(now);
    }
    if (g_bSince < 0) g_bSince = now;
    if (now < g_bNext && g_bShown && !g_glideOut) return;  // every frame while it comes and goes
    g_bNext = now + 0.25;
    {  // timings (about 5 s from leaving until you can move): log when the session's flags / exit state change
        static uint64_t lastSig = ~0ull;
        const auto s = on ? read<uintptr_t>(g_bCtl + 0x108) : 0;
        const uint64_t sig = s ? (uint64_t(read<uint32_t>(s + 0x80)) | uint64_t(read<uint32_t>(s + 0x19C)) << 32) : 0;
        if (sig != lastSig) { lastSig = sig; util::log("Barber Here: %.2f s session flags %X exit state %u", now - g_bSince, uint32_t(sig), uint32_t(sig >> 32)); }
    }
    if (on && !g_bEnded) {  // leaving (flag 0x20 from the session's End): the game waits ~4-5 s for its switch effect before it ends
        // the session and gives control back; run the real end (89FC5C) now
        const auto s = read<uintptr_t>(g_bCtl + 0x108);
        // Jason: not while session flag 2 is still set (an early end with flags 2F crashed or hung, with 2D it
        // was fine); the game's own end follows a moment later, or flag 2 clears first
        const uint32_t ef = s ? read<uint32_t>(s + 0x80) : 0;
        if (s && (ef & 0x20) != 0 && (ef & 2) == 0) {  // both leads
            // our camera stays on until the session is over: turned off here, the session's own camera at the shop's chair showed
            // and the view jumped there and back (Lucia)
            g_bEnded = jobs::post("Barber Here", [s] {
                const auto image = reinterpret_cast<uintptr_t>(getGameBase());
                const auto script = currentStoryScript();
                if (!script.shared || vmUncertain) return;
                uint64_t one[1] = {s};
                uint64_t r = 0;
                FunctionRef end{0x89FC5C, 0, script.shared};
                const bool ok = callOnStoryScript(image + kScriptCall, script, &end, 1, one, 0, &r);
                util::log("Barber Here: early end %s", ok ? "run" : "FAILED");
            });
        }
    }
    if (on && !g_bShown) {  // the session is ready (flag 8) but its show step never came (Lucia): run it, as the game does for Jason
        const auto s = read<uintptr_t>(g_bCtl + 0x108);
        const uint32_t flags = s ? read<uint32_t>(s + 0x80) : 0;
        if ((flags & 0x10) != 0) g_bShown = true;
        else if ((flags & 8) == 0 && now - g_bSince > 6.0 && !g_bAborted) {
            g_bAborted = barberAbort(g_bCtl);  // (not queued: again next time)
        }
        else if ((flags & 8) != 0) {
            g_bShown = jobs::post("Barber Here", [s] {
                const auto image = reinterpret_cast<uintptr_t>(getGameBase());
                const auto script = currentStoryScript();
                if (!script.shared || vmUncertain) return;
                uint64_t one[1] = {s};
                uint64_t r = 0;
                FunctionRef show{0x17C225, 0, script.shared};
                const bool ok = callOnStoryScript(image + kScriptCall, script, &show, 1, one, 1, &r);
                barberCamTakeBack();  // the show step turns the session's camera at the shop's chair on: ours again at once
                util::log("Barber Here: show step %s", ok ? "run" : "FAILED");
            });
        }
    }
    if (on) { g_bSeen = true; return; }
    if (!g_bSeen && now - g_bSince < 10) return;
    if (!g_glideOut) { g_glide = 0.f; g_glideNow = now; }
    g_glideOut = true;
    if (g_meShown || !ENTITY::IS_ENTITY_VISIBLE(game::me())) ENTITY::SET_ENTITY_VISIBLE(game::me(), TRUE);
    g_meShown = false;
    loadLimitOff();
    g_bAfterUntil = now + 15.0;  // our camera stays until the game camera is back (see the top)
    barberSync::disarm();
    const Ped p = game::me();
    const Vector3 was = game::coords(p);
    if (game::dist(was, g_bPos) > 3.f) {  // only if the hook couldn't keep the player here
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, g_bPos, FALSE, FALSE, FALSE, -1.0f);  // no offset: g_bPos is the ped's own coordinate
        ENTITY::SET_ENTITY_HEADING(p, g_bHead);
        util::log("Barber Here: session over away from the start (%.2f %.2f %.2f): put back", was.x, was.y, was.z);
    } else {
        util::log("Barber Here: session over where it began");
    }
    barberfree::freeOff();
    tattooStoreOff();
    if (hereTattoo()) tattooOff();
    nailPoseOff();
    clipsOff();
    g_bCtl = 0;
    if (g_bLeft || (!g_bAborted && g_bSince >= 0 && now - g_bSince > 6.0)) return;
    util::log("Barber Here: the menu ended by itself (try %d, never ready %d)", g_try, g_bAborted ? 1 : 0);
    if (g_try == 1) g_again = now + 1.5;
    else util::notify("Shop menu: the menu didn't come up. Try again in a moment");
}

bool typeOk(uintptr_t rec) {
    if (rec < 0x10000 || (rec & 7)) return false;
    const auto prog = read<uintptr_t>(rec + 0x50);
    return prog > 0x10000 && typeRecord(prog, read<uint32_t>(rec + 0x1C), read<uint64_t>(rec + 0x10)) == rec;
}
constexpr uint32_t kVccIndex = 0x49EA;
constexpr uint64_t kVccHash = 0xA5BEC3F8F6B65BA6ull;
// The controller only exists near a mod shop (the world shop script makes it, 9866AF61:3BDD). Elsewhere we make one the same way:
// four small services of its own (1A8, 3936, 5259, 186C), the rest are the story's, then the game's own maker 0x78DC50.
uintptr_t g_vccSlot = 0, g_vccWas = 0;  // the borrowed place in the flow manager and whose it is
uint64_t g_vccList = 0;  // the story scope's list that keeps our controller
using NewObj = void (*)(uint64_t* out, uintptr_t type);
constexpr uintptr_t kNewObj = 0x7CD470;
uint64_t newObject(uintptr_t image, uintptr_t type) {
    uint64_t out = 0;
    NC_TRY {
        reinterpret_cast<NewObj>(image + kNewObj)(&out, type);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        vmUncertain = true;
        return 0;
    }
    return out;
}
void put64(uint64_t at, uint64_t v) { WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, 8, nullptr); }
uintptr_t vccMake(uintptr_t image, ScriptContext script) {
    constexpr uint8_t code[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x5C, 0x24, 0x28, 0x48, 0x89, 0xCE};
    if (memcmp(reinterpret_cast<const void*>(image + kNewObj), code, sizeof code)) return util::log("vcc: newobj isn't there"), 0;
    unsigned n = 0;
    const auto barber = findOfType(image, script, kBarberIndex, kBarberHash, &n);
    if (!barber || n != 1) return util::log("vcc: %u barber controllers", n), 0;
    // the story's scope: 89C { +8: 47 { +8: 187 { +8: array with the barber controller in it } } }
    const auto prog = read<uintptr_t>(uintptr_t(read<uint64_t>(read<uintptr_t>(barber + 0x18)) & kObjectTypeMask) + 0x50);
    std::vector<uintptr_t> scopes;
    findOfType(image, script, 0x89C, 0xFE6A149559940832ull, &n, &scopes, prog);
    uintptr_t scope = 0, look = 0;  // look: the story's 5811, which also knows the context (2337) the services want
    std::vector<uintptr_t> looks;
    findOfType(image, script, 0x5811, 0xC4D57666847767D7ull, &n, &looks);
    for (const auto s : scopes) {
        const auto list = read<uintptr_t>(read<uintptr_t>(s + 8) + 8), arr = list ? read<uintptr_t>(list + 8) : 0;
        const auto count = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
        for (uint32_t i = 0; i < count; ++i)
            if (read<uint64_t>(arr + 0x28 + 8 * i) == barber) scope = s;
        if (scope != s) continue;
        for (uint32_t i = 0; i < count; ++i)
            if (std::find(looks.begin(), looks.end(), read<uint64_t>(arr + 0x28 + 8 * i)) != looks.end()) look = read<uint64_t>(arr + 0x28 + 8 * i);
    }
    util::log("vcc: %u scopes, the story's %llX", n, (unsigned long long)scope);
    if (!scope) return 0;
    const uint64_t holder = scope;  // (the maker would add the controller to the scope of its first argument; with this one it leaves that to us)
    if (!look && !looks.empty()) look = looks[0];  // (another script's: the story itself has none)
    if (!look) {
        std::vector<uintptr_t> contexts;
        findOfType(image, script, 0x2337, 0x4F2AAAA52122C01Full, &n, &contexts);
        const auto rec = typeRecord(script.shared, 0x5811, 0xC4D57666847767D7ull);
        look = rec && !contexts.empty() ? newObject(image, rec) : 0;
        util::log("vcc: %zu contexts, a look of our own %llX", contexts.size(), (unsigned long long)look);
        const auto subRec = typeRecord(script.shared, 0x1E95, 0x44BF616F271B659Cull);
        const auto sub = look && subRec ? newObject(image, subRec) : 0;
        uintptr_t tableRec = 0;  // an empty lookup table, a type of the game's own library: in one of the programs the story brings along
        for (const uintptr_t from : {script.root, script.shared}) {
            const auto table = read<uintptr_t>(from + 0x148);
            const auto count = read<uint32_t>(from + 0x144);
            for (uint32_t i = 0; table && count <= 512 && i < count && !tableRec; ++i) tableRec = typeRecord(read<uintptr_t>(table + 24ull * i), 0x1036, 0x61DDE9A2BDF6EB85ull);
        }
        const auto table = sub && tableRec ? newObject(image, tableRec) : 0;
        util::log("vcc: its parts: %llX, table %llX", (unsigned long long)sub, (unsigned long long)table);
        if (!look || !sub || !table) return 0;
        put64(sub + 8, contexts[0]); put64(sub + 0x10, 0x472D68EB00000016ull); put64(sub + 0x20, table);
        put64(look + 8, contexts[0]); put64(look + 0x10, contexts[0]); put64(look + 0x18, 0x472D68EB00000016ull); put64(look + 0x20, sub);
    }
    const uint64_t c[2] = {look ? read<uint64_t>(look + 8) : 0, look ? read<uint64_t>(look + 0x10) : 0}, d[2] = {look, look};
    uint64_t r[4] = {};
    FunctionRef make{0x78DC50, 0, script.shared};
    util::log("vcc: %zu looks, the story's %llX, context %llX %llX", looks.size(), (unsigned long long)look, (unsigned long long)c[0], (unsigned long long)c[1]);
    if (!c[0] || !c[1]) return 0;
    struct { uint32_t index; uint64_t hash; int first, second; uint32_t begin; } kinds[4] = {{0x1A8, 0x039383F4159C45F0ull, 8, 0x18, 0x5FEF74}, {0x3936, 0x8093B61158987181ull, 8, 0x18, 0x6D2001},
                                                                            {0x5259, 0xB8762006EA4143F1ull, 8, 0x10, 0x42E738}, {0x186C, 0x37294FB0C79A3A59ull, 8, 0x58, 0x6516B8}};
    uint64_t made[4] = {};
    for (int i = 0; i < 4; ++i) {
        const auto rec = typeRecord(script.shared, kinds[i].index, kinds[i].hash);
        made[i] = rec ? newObject(image, rec) : 0;
        if (!made[i]) return util::log("vcc: service %X not made", kinds[i].index), 0;
        put64(made[i] + kinds[i].first, c[0]);
        put64(made[i] + kinds[i].second, c[1]);
        FunctionRef begin{kinds[i].begin, 0, script.shared};  // its own start: signs up with the context
        if (!callOnStoryScript(image + kScriptCall, script, &begin, 1, &made[i], 0, r)) return util::log("vcc: service %X did not start", kinds[i].index), 0;
    }
    const auto p36 = read<uint64_t>(barber + 0x98), p5d = read<uint64_t>(barber + 0xA8), p5e = read<uint64_t>(barber + 0xB0);
    const uint64_t args[10] = {holder, p36, p5d, p5e, d[1], d[0], made[1], made[2], made[3], made[0]};
    if (!callOnStoryScript(image + kScriptCall, script, &make, 10, args, 1, r)) return util::log("vcc: the maker failed"), 0;
    const uint64_t list = read<uint64_t>(read<uintptr_t>(scope + 8) + 8), ctl = r[0];
    const auto before = read<uint32_t>(list + 0x10);
    // the list keeps it alive and the story runs it with the other components (187 2BCF501C40424374: add)
    g_vccList = list;
    const uint64_t two[2] = {list, ctl};
    FunctionRef add{0x22047, 0, prog};
    const bool ok = callOnStoryScript(image + kScriptCall, script, &add, 2, two, 0, r);
    util::log("vcc: made %llX, added %d (%u -> %u components)", (unsigned long long)ctl, ok, before, read<uint32_t>(list + 0x10));
    return ok ? ctl : 0;
}
// Our controller, found again in the list (the collector moves young objects)
uintptr_t vccInList(uintptr_t image, ScriptContext script, bool* old) {
    const auto rec = typeRecord(script.shared, kVccIndex, kVccHash);
    const auto arr = g_vccList ? read<uintptr_t>(g_vccList + 8) : 0;
    const auto n = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
    for (uint32_t i = n; rec && i-- > 0;) {
        const auto o = read<uintptr_t>(arr + 0x28 + 8 * i);
        if (!o || (read<uint64_t>(o) & kObjectTypeMask) != rec) continue;
        const auto young = allocation(read<uintptr_t>(image + 0xABCE178)), home = allocation(read<uintptr_t>(image + 0xABCE1E8));
        *old = young == home ? o > 0x283A00000ull : allocation(o) == home;
        return o;
    }
    return 0;
}
// the flow manager (B1424161: F1D 9EEFDE7EF99DC8C8) of the story runs every controller in its array: count, capacity, items from +0x28
bool vccEnlist(uintptr_t image, ScriptContext script, uintptr_t ctl) {
    unsigned n = 0;
    if (g_vccSlot && read<uintptr_t>(g_vccSlot) == ctl) return true;
    const auto barber = findOfType(image, script, kBarberIndex, kBarberHash, &n);
    if (!barber) return false;
    const auto old = allocation(read<uintptr_t>(image + 0xABCE1E8));
    std::vector<uint64_t> b(32768);
    MEMORY_BASIC_INFORMATION r{};
    uintptr_t manager = 0;
    for (auto cur = old; !manager && VirtualQuery(reinterpret_cast<const void*>(cur), &r, sizeof r) && reinterpret_cast<uintptr_t>(r.AllocationBase) == old;) {
        const auto end = reinterpret_cast<uintptr_t>(r.BaseAddress) + r.RegionSize;
        if (r.State == MEM_COMMIT && r.Protect == PAGE_READWRITE)
            for (; cur < end && !manager; cur += b.size() * 8) {
                SIZE_T got = 0;
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cur), b.data(), (std::min)(size_t(end - cur), b.size() * 8), &got);
                for (size_t i = 0; i < got / 8; ++i) {
                    const auto t = uintptr_t(b[i] & kObjectTypeMask);
                    if ((b[i] >> 32) == 0 || t < 0x10000 || (b[i] & 7) || !typeOk(t) || read<uint64_t>(t + 0x10) != 0x9EEFDE7EF99DC8C8ull) continue;
                    const auto o = cur + i * 8, arr = read<uintptr_t>(o + 0x80);
                    const auto cnt = arr ? read<uint32_t>(arr + 8) : 0;
                    for (uint32_t k = 0; k < cnt && k < 4096; ++k) if (read<uintptr_t>(arr + 0x28 + 8 * k) == barber) manager = o;
                    if (manager) break;
                }
            }
        cur = end;
    }
    if (!manager) return util::log("vcc: no manager"), false;
    const auto arr = read<uintptr_t>(manager + 0x80);
    const auto cnt = read<uint32_t>(arr + 8), cap = read<uint32_t>(arr + 0xC);
    util::log("vcc: manager %llX, %u of %u", (unsigned long long)manager, cnt, cap);
    // Its tables are built for exactly these controllers, so ours borrows the barber's place while it runs
    for (uint32_t k = 0; k < cnt; ++k) {
        const auto at = arr + 0x28 + 8 * k;
        if (read<uintptr_t>(at) != barber) continue;
        if (!read<uint64_t>(ctl + 0x60)) put64(ctl + 0x60, read<uint64_t>(barber + 0x60));  // the manager's listener: one for all its controllers
        put64(at, ctl);
        g_vccSlot = at; g_vccWas = barber;
        util::log("vcc: in the barber's place, %u", k);
        break;
    }
    return true;
}
// Mod Shop Here: the game's own mod shop menu on the car you sit in, anywhere. Steps, as the shop's own script does them:
// make the controller (vccMake), let it run in the story's flow manager (vccEnlist), prepare and start it, say "go" (3BD79F: the
// shop does that once the car is parked), and after you leave say "done" (3BD839), which gives the camera and controls back.
enum class Vcc { Off, Made, Started, Open, Leaving };
Vcc g_vcc = Vcc::Off;
double g_vccSince = 0;
uintptr_t g_vccCtl = 0;
Vehicle g_vccCar{};
// The menu is the one of Vice Auto Customs (store, title, place from its data files, and the game's number for its trade).
constexpr uint32_t kVccStore = 0x53424D30, kVccTitle = 0x4AF2946E, kVccPlace = 0xA7A53F4C, kVccTrade = 10;
// The trades of all mod shops, each with its own exclusive builds: street, lowrider, donk, muscle, hot rod, track, high-end, off-road,
// Willie's paint jobs, wraps, the plain workshop, chopper, street bikes, off-road bikes.
constexpr uint32_t kVccTrades[] = {10, 4, 0, 5, 3, 7, 2, 6, 41, 40, 9, 12, 14, 13};
// All shops in one: the menu asks the game for the parts of each slot with a list of trades (its shop's own and the common ones).
// While that menu runs, the question names the trades of all shops. Only our copy of the list differs, no game data changes.
constexpr uint32_t kPartsForSlotRva = 0x4A84430;  // (vehicle, slot, trades, out)
void (*g_partsForSlot)(void*) = nullptr;
bool g_allShops = false;
void partsForSlotAll(void* ctx);
void partsForSlotStub(void* ctx) {
    struct Ctx { uint64_t* args; uint64_t* ret; int32_t count; };
    auto* c = static_cast<Ctx*>(ctx);
    if (g_allShops && c && c->count >= 0 && c->args && modshopArmour::partsFor(ctx, partsForSlotAll)) return;
    partsForSlotAll(ctx);
}
void partsForSlotAll(void* ctx) {
    struct Ctx { uint64_t* args; uint64_t* ret; int32_t count; };
    struct Trades { uint64_t type; uint32_t count, room, stride, pad; uint64_t more[2]; uint32_t kind[64]; };  // as a script array
    static_assert(offsetof(Trades, kind) == 0x28);
    auto* c = static_cast<Ctx*>(ctx);
    const uint64_t was = g_allShops && c && c->count >= 0 && c->args ? c->args[3] : 0;
    const uint32_t n = was ? read<uint32_t>(was + 8) : 0;
    if (!n || n > 32 || read<uint32_t>(was + 0x10) != 4) return g_partsForSlot(ctx);
    Trades all{};
    all.type = read<uint64_t>(was);
    all.stride = 4;
    auto add = [&](uint32_t kind) {
        for (uint32_t i = 0; i < all.count; ++i) if (all.kind[i] == kind) return;
        if (all.count < 64) all.kind[all.count++] = kind;
    };
    for (uint32_t i = 0; i < n; ++i) add(read<uint32_t>(was + 0x28 + 4ull * i));
    for (const uint32_t trade : kVccTrades) add(trade);
    all.room = all.count;
    c->args[3] = reinterpret_cast<uint64_t>(&all);
    g_partsForSlot(ctx);
    c->args[3] = was;
}
void allShops(bool on) {
    if (on) g_allShops = nhook::attach(kPartsForSlotRva, partsForSlotStub, &g_partsForSlot);
    else if (g_allShops) { g_allShops = false; nhook::detach(kPartsForSlotRva); }
}
// The mod shop asks for the parts of 10 slots a frame (5AA423; a car has some 400), then builds its pages with 350 points a frame
// (99F01D): more of both while our menu runs (Kerosene #446, here_modshop.cpp). The first is one byte.
struct ModLoad { uint32_t at, theirs, ours; bool byte; };
constexpr ModLoad kModLoad[] = {{0x5AA693, 10, 200, true}, {0x99F183, 350, 7000, false}, {0x99F199, 350, 7000, false}};
uintptr_t g_modLoadCode = 0;
bool modLoadPut(uintptr_t at, uint32_t was, uint32_t now, bool byte) {
    const uint32_t mask = byte ? 0xFFu : ~0u, here = read<uint32_t>(at);
    return ((here ^ vmOperand(was)) & mask) == 0 && codeWrite(at, (here & ~mask) | (vmOperand(now) & mask));
}
void modLoadOff() {
    if (!g_modLoadCode) return;
    int n = 0;
    for (const ModLoad& v : kModLoad) n += modLoadPut(g_modLoadCode + v.at, v.ours, v.theirs, v.byte) ? 1 : 0;
    g_modLoadCode = 0;
    util::log("Mod Shop Here: the game's load limits back (%d of 3)", n);
}
void modLoadOn(uintptr_t shared) {
    if (g_modLoadCode) return;
    const auto code = shared ? read<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return;
    for (const ModLoad& v : kModLoad)
        if (((read<uint32_t>(code + v.at) ^ vmOperand(v.theirs)) & (v.byte ? 0xFFu : ~0u)) != 0)
            return util::log("Mod Shop Here: the load limit at %X isn't what 1.0.2.1 has: left alone", v.at);
    static const bool s_unload = util::onPluginUnload(&modLoadOff);
    (void)s_unload;
    g_modLoadCode = code;
    for (const ModLoad& v : kModLoad) modLoadPut(code + v.at, v.theirs, v.ours, v.byte);
    util::log("%s", "Mod Shop Here: its lists load quickly");
}
bool g_vccBusy = false;  // a job of ours is on its way
// Where the session stands, for the next copy of Kerosene: a reload with the menu open would leave the car held and the barber's place
// taken for good, and nobody to say "done" to the menu.
struct VccNote { uint32_t size, state; uint64_t ctl, slot, was, list; Vehicle car; };
VccNote* vccNote() {
    static VccNote* const n = static_cast<VccNote*>(util::keptMemory(L"modshophere", sizeof(VccNote)));
    return n;
}
void vccState(Vcc s, double now) {
    g_vcc = s;
    g_vccSince = now;
    if (VccNote* n = vccNote()) *n = {uint32_t(sizeof(VccNote)), uint32_t(s), g_vccCtl, g_vccSlot, g_vccWas, g_vccList, g_vccCar};
}
void vccGiveBack() {
    if (g_vccSlot && g_vccWas && read<uintptr_t>(g_vccSlot) == g_vccCtl) put64(g_vccSlot, g_vccWas);
    g_vccSlot = g_vccWas = 0;
    modshopArmour::close();
    allShops(false);
    modLoadOff();
    barberfree::freeOff();
    if (game::exists(g_vccCar)) ENTITY::FREEZE_ENTITY_POSITION(g_vccCar, FALSE);
    g_vccCar = Vehicle{};
    g_vccCtl = 0;
}
// Before a reload (natives, no waiting): what holds only while this copy is there. The menu itself goes on, the next copy takes it over.
void vccUnload() {
    if (g_vcc == Vcc::Off) return;
    modshopArmour::close();
    allShops(false);
    barberfree::freeOff();
    if (game::exists(g_vccCar)) ENTITY::FREEZE_ENTITY_POSITION(g_vccCar, FALSE);
}
// The session of the copy before this one, once that one is gone. False: not yet.
bool vccTakeOver(ScriptContext script, double now) {
    const VccNote* n = vccNote();
    if (!n || n->size != sizeof(VccNote) || n->state < uint32_t(Vcc::Started) || n->state > uint32_t(Vcc::Leaving)) return true;
    if (!script.shared || !alone()) return false;
    const VccNote was = *n;
    if (!was.slot || read<uintptr_t>(was.slot) != was.ctl) { vccState(Vcc::Off, now); return true; }  // another story session by now
    g_vccCtl = was.ctl;
    g_vccSlot = was.slot;
    g_vccWas = was.was;
    g_vccList = was.list;
    g_vccCar = was.car;
    if (game::exists(g_vccCar)) {
        ENTITY::FREEZE_ENTITY_POSITION(g_vccCar, TRUE);
        allShops(true);
        if (g_allShops) modshopArmour::open(g_vccCar);
    }
    barberfree::freeOn(true);
    vccState(Vcc(was.state), now);
    util::log("Mod Shop Here: goes on after the reload (state %u)", was.state);
    return true;
}
bool vccCall(uint32_t at, uint64_t* r) {
    const auto script = currentStoryScript();
    if (!script.shared || vmUncertain || !g_vccCtl) return false;
    const uint64_t one[1] = {g_vccCtl};
    FunctionRef f{at, 0, script.shared};
    return callOnStoryScript(reinterpret_cast<uintptr_t>(getGameBase()) + kScriptCall, script, &f, 1, one, r ? 1 : 0, r);
}
bool vccStart(uintptr_t image, ScriptContext script, uintptr_t ctl) {
    const Vehicle v = game::vehicle();
    // looked at again: up to 5 s have gone by since the row was pressed
    if (!game::exists(v) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != game::me() || !vccEnlist(image, script, ctl)) return false;
    g_vccCtl = ctl;
    g_vccCar = v;
    modLoadOn(script.shared);
    allShops(true);
    if (g_allShops) modshopArmour::open(v);
    barberfree::freeOn(true);  // everything costs nothing while the menu runs, as in the other Here menus
    uint64_t r = 0;
    if (!vccCall(0x3BD6B2, &r)) return false;
    uint32_t c[28] = {};
    auto f = [&](int at, float x) { memcpy(&c[at], &x, 4); };
    const Vector3 p = game::coords(v);
    const Ped me = game::me();
    const uint64_t va = v.a, vb = v.b, ma = me.a, mb = me.b;
    memcpy(c, &ctl, 8);
    c[2] = kVccTrade; c[3] = kVccStore; f(4, 1.f);
    memcpy(&c[5], &va, 8); memcpy(&c[7], &vb, 8);  // the car (+0xF4)
    c[10] = kVccTitle;            // +0x108
    f(12, p.x); f(13, p.y); f(14, p.z); f(16, game::heading(v)); c[17] = kVccPlace;  // where it stands
    memcpy(&c[18], &ma, 8); memcpy(&c[20], &mb, 8);  // you (+0x130)
    c[24] = 1;
    uint64_t args[14];
    memcpy(args, c, sizeof args);
    args[13] = 0;
    FunctionRef start{0x943085, 0, script.shared};
    if (!callOnStoryScript(image + kScriptCall, script, &start, 14, args, 1, &r)) return false;
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);  // no rolling away meanwhile (a hill, a ledge)
    return true;
}
int storeUp();
bool nocatShopUp() { return g_vcc != Vcc::Off || g_bCtl || g_again > 0 || storeUp(); }  // one of the game's shop menus, opened by us
void modShopHere() {
    jobs::post("Mod Shop Here", [] {
        const auto image = reinterpret_cast<uintptr_t>(getGameBase());
        const auto script = currentStoryScript();
        const double now = util::now();
        const VccNote* n = vccNote();  // also one a reload left open, not taken over yet
        if (g_vcc != Vcc::Off || g_bCtl || (n && n->size == sizeof(VccNote) && n->state >= uint32_t(Vcc::Started))) return util::notify("A menu is already open");
        if (vmUncertain) return util::notify("Mod Shop Here is off after an error: restart the game");
        if (!script.shared) return util::notify("Not possible right now");
        if (!game::exists(game::vehicle())) return util::notify("Get in a vehicle first");
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(game::vehicle(), -1) != game::me()) return util::notify("Get in the driver's seat first");
        if (ENTITY::GET_ENTITY_SPEED(game::vehicle()) > 1.f) return util::notify("Stop the vehicle first");
        bool old = false;
        if (read<uint64_t>(uintptr_t(read<uint64_t>(g_vccList) & kObjectTypeMask) + 0x10) != 0x2BCF501C40424374ull) g_vccList = 0;  // another story session
        if (!vccInList(image, script, &old) && !vccMake(image, script)) return util::notify("Mod Shop Here doesn't work here");
        vccState(Vcc::Made, now);
    });
}
// Each shop's own script gets an event for every part that has been fitted; the menu's preview and its performance values wait for it.
// Here the story runs the menu and never gets that event: the values stayed at the first kit's and the preview went on after 5 s only
// (its own fallback timer, +0x124). So once a new preview is on its way, both are told as the event would do it.
constexpr uint32_t kVccPreviewIndex = 0x4773;
constexpr uint64_t kVccPreviewHash = 0xA00706BD41F792ACull;
constexpr uint32_t kVccValuesIndex = 0x1AA2;  // the values on the right: +0x80 the car, +0x94/+0x98 the ratings
constexpr uint64_t kVccValuesHash = 0x3C07A8C8F4DE43FAull;
uintptr_t g_vccPreview = 0;
uint32_t g_vccTimer = 0;  // the preview's fallback timer: a new one for every change
double g_vccChanged = 0, g_vccLook = 0;
int g_vccTold = 0;
uintptr_t vccFind(uintptr_t from, uintptr_t type, int depth, std::string* path) {
    for (uint32_t at = 8; at < 0x190; at += 8) {
        const auto o = read<uintptr_t>(from + at);
        if (o < 0x200000000ull || o > 0x300000000ull || (o & 7) != 0) continue;
        if ((read<uint64_t>(o) & kObjectTypeMask) == type) { *path = util::fmt("+%X", at) + *path; return o; }
        if (depth > 1)
            if (const auto r = vccFind(o, type, depth - 1, path)) { *path = util::fmt("+%X", at) + *path; return r; }
    }
    return 0;
}
void vccValues(double now) {
    const auto script = currentStoryScript();
    const auto type = typeRecord(script.shared, kVccPreviewIndex, kVccPreviewHash);
    if (!type) return;
    if (!g_vccPreview || (read<uint64_t>(g_vccPreview) & kObjectTypeMask) != type) {
        g_vccPreview = 0;
        if (now < g_vccLook) return;
        g_vccLook = now + 0.5;
        std::string path;
        g_vccPreview = vccFind(read<uintptr_t>(g_vccCtl + 0x148), type, 2, &path);
        if (!g_vccPreview) return;
        g_vccTimer = 0;
        util::log("Mod Shop Here: preview at %s", path.c_str());
    }
    const auto timer = read<uint32_t>(g_vccPreview + 0x124);
    if (timer && timer != g_vccTimer) { g_vccTimer = timer; g_vccChanged = now; g_vccTold = 0; }
    static constexpr double kAt[3] = {0.6, 1.2, 2.0};
    if (!g_vccTimer || g_vccTold >= 3 || now - g_vccChanged < kAt[g_vccTold]) return;
    const bool sent = jobs::post("Mod Shop Here", [] {
        g_vccBusy = false;
        const auto s = currentStoryScript();
        const auto p = g_vccPreview;
        const auto rec = typeRecord(s.shared, kVccPreviewIndex, kVccPreviewHash);
        if (!s.shared || vmUncertain || !p || !rec || (read<uint64_t>(p) & kObjectTypeMask) != rec) return;
        const auto call = reinterpret_cast<uintptr_t>(getGameBase()) + kScriptCall;
        // the event: the car and the part (nobody reads the part)
        const auto shown = typeRecord(s.shared, kVccValuesIndex, kVccValuesHash);
        uint64_t args[4] = {read<uint64_t>(p + 0xD0), read<uint64_t>(p + 0xA8), read<uint64_t>(p + 0xB0), 0}, r = 0;
        bool ok = true;
        if (args[0] && shown && (read<uint64_t>(args[0]) & kObjectTypeMask) == shown) {
            FunctionRef values{0x826488, 0, s.shared};
            ok = callOnStoryScript(call, s, &values, 4, args, 0, &r);
        }
        if (ok && g_vccTold >= 3 && read<uint32_t>(p + 0x124) == g_vccTimer) {
            args[0] = p;
            FunctionRef fitted{0x935BAA, 0, s.shared};
            ok = callOnStoryScript(call, s, &fitted, 4, args, 0, &r);
        }
        if (!ok) util::log("%s", "Mod Shop Here: the values were not updated");
    });
    if (sent) g_vccBusy = true, ++g_vccTold;  // else the queue is full: again next frame
}
void vccTick(double now) {
    static const bool s_unload = util::onPluginUnload(&vccUnload);
    (void)s_unload;
    static bool s_taken = false;
    if (!s_taken && !(s_taken = vccTakeOver(currentStoryScript(), now))) return;
    modshopArmour::tick();
    if (g_vcc == Vcc::Off || g_vccBusy) return;
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    const auto script = currentStoryScript();
    const double t = now - g_vccSince;
    if (!script.shared || vmUncertain) { vccGiveBack(); return vccState(Vcc::Off, now); }
    // false: the queue is full, so the step stays as it is and comes again next frame (a job runs in the worker's turn, never in here)
    auto post = [](void (*job)()) { return jobs::post("Mod Shop Here", [job] { job(); g_vccBusy = false; }) && (g_vccBusy = true); };
    const auto menu = g_vccCtl ? read<uintptr_t>(g_vccCtl + 0x148) : 0;
    const uint32_t flags = menu ? read<uint32_t>(menu + 0x60) : 0;
    switch (g_vcc) {
    case Vcc::Made: {  // the collector takes it to the old heap within a frame or so; its address stays from then on
        bool old = false;
        const auto ctl = vccInList(image, script, &old);
        if ((!ctl || !old) && t < 5) return;
        post([] {
            const auto img = reinterpret_cast<uintptr_t>(getGameBase());
            const auto s = currentStoryScript();
            bool o = false;
            const auto c = vccInList(img, s, &o);
            const bool ok = c && o && vccStart(img, s, c);
            util::log("Mod Shop Here: start %s", ok ? "run" : "FAILED");
            if (!ok) { vccGiveBack(); util::notify("Mod Shop Here doesn't work here"); }
            vccState(ok ? Vcc::Started : Vcc::Off, util::now());
        });
        return;
    }
    case Vcc::Started:
        if (menu && (flags & 4) != 0 && read<uint32_t>(g_vccCtl + 0x170) == 0) {  // loading: "go"
            post([] { util::log("Mod Shop Here: go %d", vccCall(0x3BD79F, nullptr)); });
            return;
        }
        if ((flags & 0x10) != 0) { util::log("Mod Shop Here: open after %.2f s", t); return vccState(Vcc::Open, now); }
        if (t < 25) return;
        util::log("Mod Shop Here: not open in time (menu %llX flags %X): stopped", (unsigned long long)menu, flags);
        if (!post([] { vccCall(0x3BD839, nullptr); vccCall(0x3BD839, nullptr); })) return;
        return vccState(Vcc::Leaving, now);
    case Vcc::Open:  // leaving in the menu clears +0x158 and waits for the shop to say "done"
        if (menu && read<uint32_t>(g_vccCtl + 0x158) != 0) return vccValues(now);
        g_vccPreview = 0;
        if (!post([] { util::log("Mod Shop Here: done %d", vccCall(0x3BD839, nullptr)); })) return;
        return vccState(Vcc::Leaving, now);
    case Vcc::Leaving:
        if ((menu || read<uint32_t>(g_vccCtl + 0x20) != 0) && t < 10) return;
        util::log("Mod Shop Here: over %.2f s after leaving (state %X)", t, read<uint32_t>(g_vccCtl + 0x20));
        vccGiveBack();
        return vccState(Vcc::Off, now);
    default: return;
    }
}
// What Barber Here opens next: 8 the barber (also the default), 1 the nail salon, 0x100 the tattoo parlour.
void setHereKind(uint64_t kind) { if (g_bCtl || g_again > 0) return;  /* the running menu goes by it */ g_hereKind = kind ? kind : kBarberKind; }
// How far the view before you reaches (up to `reach`) if you faced `heading`: the menus' cameras stand up to about 1.5 m before you.
float roomBefore(Ped me, float heading, float reach, bool low = false) {
    const float k = 0.01745329252f;
    const Vector3 c = game::coords(me);
    float room = reach;
    const float wide = reach > 2.f ? 9.f : 18.f;
    for (const float side : {-wide, 0.f, wide})
        for (const float up : {0.1f, 0.6f, -0.7f}) {
            if (up < 0.f && !low) continue;
            const float a = (heading + side) * k;
            const Vector3 from = game::vec(c.x, c.y, c.z + up), to = game::vec(c.x - std::sin(a) * reach, c.y + std::cos(a) * reach, c.z + up);
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, me, 7);
            alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
            if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            Vector3 at;
            memcpy(&at, end, sizeof at);
            room = (std::min)(room, game::dist(from, at));
        }
    return room;
}
// Close before a wall the camera stood behind it and the menu showed the void: you turn to where there is room first
void turnToRoom(Ped me, float reach) {
    const float unit = camRad() ? 57.2957795f : 1.f, was = game::heading(me) * unit;  // the game's angles are radians here: the looks below are in degrees
    float best = was, room = roomBefore(me, was, reach);
    const float before = room;
    for (const float turn : {30.f, -30.f, 45.f, -45.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f, 135.f, -135.f, 150.f, -150.f, 180.f}) {
        if (room >= reach - 0.3f) break;
        const float r = roomBefore(me, was + turn, reach);
        if (r > room + 0.1f) { room = r; best = was + turn; }
    }
    if (best == was) return;
    ENTITY::SET_ENTITY_HEADING(me, best / unit);
    util::log("Here: %.1f m of room before you, turned by %.0f degrees to %.1f m", before, best - was, room);
}
// The wardrobe's camera stands 3.2 m before you: you turn to where it has room, and in a narrow place step back for the rest
void wardSpot(Ped me) {
    constexpr float need = 3.4f;
    const float unit = camRad() ? 57.2957795f : 1.f, was = game::heading(me) * unit;
    float best = 0.f, bestRoom = -1.f, bestStep = 0.f;
    for (const float turn : {0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f, 150.f, -150.f, 180.f}) {
        const float front = roomBefore(me, was + turn, need);
        float step = 0.f;
        if (front < need - 0.01f) step = std::clamp(roomBefore(me, was + turn + 180.f, 1.9f, true) - 0.45f, 0.f, need - front);
        if (step < 0.1f) step = 0.f;
        if (front + step > bestRoom + 0.05f) bestRoom = front + step, best = turn, bestStep = step;
        if (bestRoom >= need - 0.05f) break;
    }
    if (best == 0.f && bestStep == 0.f) return;
    const float a = (was + best) * 0.01745329252f;
    const Vector3 c = game::coords(me), to = game::vec(c.x + std::sin(a) * bestStep, c.y - std::cos(a) * bestStep, c.z);
    ENTITY::SET_ENTITY_HEADING(me, (was + best) / unit);
    if (bestStep > 0.f) {  // only onto the same floor
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(to, game::vec(to.x, to.y, to.z - 2.f), 1 | 16, me, 7);
        alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
        Vector3 e{};
        const bool floor = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF);
        if (floor) memcpy(&e, end, sizeof e);
        if (floor && std::fabs(c.z - floorBelow(me) - e.z) < 0.12f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, to, FALSE, FALSE, FALSE, -1.0f);
        else bestStep = 0.f;
    }
    util::log("Wardrobe Anywhere: turned by %.0f degrees, %.2f m back, %.2f m of room for the camera", best, bestStep, bestRoom);
}
void barberHere() {
    if (g_bCtl || g_again > 0 || g_vcc != Vcc::Off) return util::notify("A menu is already open");
    g_try = 0;
    g_lockSince = 0;
    hereStart();
}
void hereStart() {
    if (vmUncertain) return util::notify("Shop menu: restart the game before retrying");
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!image || getGameVersion() != kBuild || !compatibleEntry(image + kScriptCall)) return util::notify("Shop menu: this game build isn't supported");
    const auto me = game::me();
    if (!game::exists(me) || game::exists(game::vehicle())) return util::notify("Shop menu: on foot, please");
    const int lead = game::lead();  // 1 Jason, 0 Lucia
    if (g_bAfterUntil > 0) { barberCamOff(); g_bAfterUntil = 0; }  // the last menu's camera is still on its way back
    g_bAborted = false;
    g_bJason = lead == 1;
    if (lead != 0 && lead != 1) return util::notify("Shop menu: as Jason or Lucia, please");
    if (g_bCtl) return util::notify("Shop menu: a shop menu is already open");
    if (lead == 1 && hereNails()) return util::notify("Nails Here: the nail salon only serves Lucia");  // the game has no manicure for Jason
    const auto script = currentStoryScript();
    if (!script.shared) return util::notify("Shop menu: the story isn't ready");
    if (standFirst(me, hereStart)) return;
    if (g_lockSince <= 0) util::notify("Opening the shop's menu...");  // the game takes about 3 s to show it 
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE))  // on the phone the session never gets ready, and putting the
        return util::notify("Shop menu: put the phone away first");  // phone away by clearing tasks didn't help
    unsigned count = 0;
    const auto ctl = findOfType(image, script, kBarberIndex, kBarberHash, &count);
    if (!ctl || count != 1) {
        util::log("Barber Here: %u barber controller(s)", count);
        return util::notify("Shop menu: not available here right now (near a barber's, try a few steps away)");
    }
    if (sessionLives(ctl) || g_bCtl) return util::notify("Shop menu: a shop menu is already open");
    const shopLock::Lock lock = shopLock::of(script, ctl);
    if (lock == shopLock::Lock::Held) {
        const double now = util::now();
        if (g_lockSince <= 0) util::log("%s", "Barber Here: the game keeps its shops closed: waiting"), util::notify("One moment, the game is still busy..."), g_lockSince = now;
        if (now - g_lockSince < 10.0) { g_again = now + 0.5; return; }
        g_lockSince = 0;
        return util::notify("The game keeps its shops closed right now (a mission or a scene). Try again after it");
    }
    g_lockSince = 0;
    if (++g_try > 1) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // whatever kept the first one from opening
    g_cams.clear();
    g_double = Ped{};
    g_glideFrom = seenCam();
    g_glideOut = false;
    turnToRoom(me, 1.8f);
    if (hereTattoo() && !wardrobe::shopUnderwear()) util::log("%s", "Tattoo Here: stays dressed");
    if (hereTattoo()) {
        g_bJason = lead == 1;
        wardrobe::shopHairUp(&hairUpFor, &hairTied);
    }
    if (!barberSync::install(image)) util::log("Barber Here: the exit hook could not be placed (you'll be put back instead)");
    {  // the service: +0x178 (start cell 2) 8 = the barber's own store (Jason 50D3744E: every haircut and beard), 0x32 = only
        // what the bathroom mirror offers (buzz cuts, beard trims)
        const uint64_t zero = 0, kind = hereTattoo() ? kBarberKind : g_hereKind;
        if (hereTattoo() && !tattooStoreOn(script.shared)) return wardrobe::shopDressed(), util::notify("Tattoo Here: this game build isn't supported");
        if (!hereTattoo() && kind == kBarberKind) makeupPageOn(script.shared);
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ctl + 0x170), &zero, 8, nullptr);
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(ctl + 0x178), &kind, 8, nullptr);
    }
    if (hereNails()) clipReady(g_nailClip.dict), clipReady(kStandDict);
    loadLimitOn(script.shared);  // its lists too: a few pieces a frame otherwise
    uint64_t one[1] = {ctl};
    uint64_t r = 0;
    FunctionRef slot2{0x8C1E2A, 0, script.shared};
    if (!callOnStoryScript(image + kScriptCall, script, &slot2, 1, one, 0, &r)) return tattooStoreOff(), wardrobe::shopDressed(), util::notify("Shop menu: the script call failed; restart the game");
    // prepare (0x697C01): the controller, the place value the safe-house mirror passes, two zero cells
    uintptr_t inner = 0;
    {
        std::vector<uintptr_t> g;
        unsigned ng = 0;
        findOfType(image, script, 0x65B6, 0xE3584E8272D80787ull, &ng, &g);
        if (ng == 1) inner = g[0];
    }
    const uint32_t value = inner ? read<uint32_t>(inner + 0x6E8) : 0x3F5B84Fu;
    uint64_t prepArgs[4] = {ctl, value, 0, 0};
    uint64_t ready = 0;
    FunctionRef prep{0x697C01, 0, script.shared};
    if (!callOnStoryScript(image + kScriptCall, script, &prep, 4, prepArgs, 1, &ready)) return tattooStoreOff(), wardrobe::shopDressed(), util::notify("Shop menu: the script call failed; restart the game");
    const auto shop = read<uintptr_t>(ctl + 0xE8);  // the shop record slot 2 made
    const auto pos = game::coords(me);
    auto pair = [](float lo, float hi) { uint32_t a, b; memcpy(&a, &lo, 4); memcpy(&b, &hi, 4); return uint64_t(a) | (uint64_t(b) << 32); };
    const float camHi = 0.8575f;
    uint32_t camBits;
    memcpy(&camBits, &camHi, 4);
    uint64_t args[14] = {ctl, 0, hereTattoo() ? kBarberKind : g_hereKind, 0xC016C8B4u, 0, pair(pos.x, pos.y), pair(pos.x, pos.z), 0, 0, lead == 1 ? kJason : kLucia,
                         uint64_t(camBits) << 32 | 0xB10, 0x7D6326AA6D4C87F4ull, 0, shop};
    uint64_t rs = 0;
    FunctionRef start{0x8C1CD9, 0, script.shared};
    if (lock == shopLock::Lock::Pastime) util::log("Barber Here: past the lock of a pastime: %d", shopLock::pass(script, ctl) ? 1 : 0);
    if (!callOnStoryScript(image + kScriptCall, script, &start, 14, args, 1, &rs)) return tattooStoreOff(), wardrobe::shopDressed(), util::notify("Shop menu: the script call failed; restart the game");
    g_meShown = false;
    if (hereTattoo()) wardrobe::shopMenuIs(ctl);
    g_bCtl = ctl; g_bPos = pos; g_bHead = game::heading(me); g_bSeen = false; g_bSince = -1;
    g_bEnded = g_bLeft = false;
    g_bAfterUntil = 0;
    g_bShown = false;  // Lucia: barberTick runs the session's show step (17C225) once it is ready
    barberSync::arm(playerEntity(image));
    barberfree::freeOn();  // the session's styles cost nothing (the item database's cash prices at 0, put back at its end)
    util::log("Barber Here: started at %.2f %.2f %.2f (controller %llX, shop record %llX)", pos.x, pos.y, pos.z,
              static_cast<unsigned long long>(ctl), static_cast<unsigned long long>(shop));
}
}  // namespace nativeWardrobe
#else
namespace nativeWardrobe { void setHereKind(uint64_t) {} void barberHere() {} void barberTick(double) {} void modShopHere() {} void shutdown(bool) {} }
namespace nativeWardrobe {
bool standFirst(Ped, void (*)()) { return false; }
void open() { util::notify("Wardrobe Anywhere: unsupported game build"); }  // the simulator
}  // namespace nativeWardrobe
#endif

#if defined(_WIN32) && defined(NOCAT_SEH)
#include "../ported/ported_skybase_store.inl"
#include "../ported/ported_skybase_looks_screen.inl"
#endif
