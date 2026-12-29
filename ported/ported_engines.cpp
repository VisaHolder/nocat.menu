// Engine Swap and Drive Type for the car you're in.
// From Engine n' Drivetrain Swaps, Tokochev23, https://github.com/Tokochev23/engine-n-drivetrain-swaps, 09caff5, MIT. Full text: licenses/ported/engines.txt.
// Theirs sells the engines in the game's Mod Shop as parts of its own, and those part ids end up in saved cars. Ours takes only what changes the car
// itself: the three hooks for the parts, the choice of the sound and the sound's update. Which engine a car runs on stands in our own file
// (engine_swaps.ini, by model and plate). The game gets no new parts, shop items or prices.
//
// The game builds a car's engine, gearbox and drive tables again whenever one of its parts changes, and that is the moment the hook puts the other
// car's tables in. To get that moment, the car's own engine stage changes to another one the game sells for it and straight back. The parts at the
// end are the ones it had.
#include "kerosene.h"
#include "drivetrain.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
extern HMODULE g_module;  // main.cpp
namespace nocat::ported_engines {
namespace {
#include "ported_engines_table.inl"
constexpr uint32_t ENGINE_SLOT = 0x1324C9DA;
constexpr uint32_t ENGINE_TABLE = 0x88D3A1A3, GEARBOX_TABLE = 0x6FDD2F18, DRIVE_TABLE = 0xEDF48412;
constexpr int SOUND_GROUPS = 20;
constexpr uint32_t CAR_SOUND_COMMANDS = 0xF0A244EF;
// Places in the game, build 1.0.2.1.
constexpr uintptr_t RVA_APPLY_PARTS = 0x3D3B740, RVA_CAR_SOUND_UPDATE = 0x3D19DF0, RVA_PICK_CAR_SOUND = 0xDEF480, RVA_REMOVE_CAR_SOUND = 0x98EC90,
                    RVA_ENABLE_SOUND_GROUP = 0x835AA0, RVA_OPEN_SOUND_COMMANDS = 0x4E52AA0, RVA_CLOSE_SOUND_COMMANDS = 0x4E529A0,
                    RVA_MODEL_INDEX = 0x380F180, RVA_MODEL_TABLES = 0x5289D30;
constexpr uint8_t kApplySig[7] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41}, kPickSig[7] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30},
                  kUpdateSig[7] = {0x56, 0x57, 0x53, 0xB8, 0x80, 0x10, 0x00};

// ======== the game's own things (the layouts are the source's) ========
// One table of a car's handling: engine, gearbox, brakes and so on.
// Its functions are called through the game's list by hand: as virtual functions of a type only this file knows, GCC takes it that nobody ever wrote
// any and leaves the calls out.
struct Table {
    void* const* functions;
    uint32_t Kind() { return reinterpret_cast<uint32_t (*)(Table*)>(functions[2])(this); }
    Table* Clone() { return reinterpret_cast<Table* (*)(Table*)>(functions[3])(this); }
};
struct EngineTable : Table {
    uint8_t unknown8[0x24];
    float riseRate;  // how fast the revs may climb and drop, in rpm per second. 0 is no limit.
    uint8_t unknown30[4];
    float fallRate;
};
struct Differential { float values[3]; };
struct DriveTable : Table {
    uint8_t unknown8[0x58];
    float front;      // 0 to 1
    float frontAxle;  // twice that
    float rearAxle;   // twice what is left
    uint8_t unknown6C[4];
    Differential frontDifferential;
    uint8_t unknown7C[0xC];
    Differential rearDifferential;
};
struct ModelTables {
    uint8_t unknown0[8];
    uint32_t model;
    uint8_t unknownC[8];
    uint32_t count;
    Table** items;
};
struct CarTables {
    uint8_t unknown0[8];
    uintptr_t car;
    uint8_t unknown10[0x14];
    uint32_t count;
    Table** items;
    uint8_t unknown30[0x28];
    ModelTables* model;
    bool ownCopies;
};
struct CarSound {
    uint8_t unknown0[0xB0];
    uintptr_t car;
    uint8_t unknownB8[0xF8];
    uint8_t groups[0x128];
    uint32_t activeGroups;
    uint8_t unknown2DC[0x350];
    uint32_t forcedName;
};
struct CarSoundSlot {
    uint8_t unknown0[8];
    uintptr_t car;
    uint8_t unknown10[0x18];
    CarSound* sound;
};
static_assert(offsetof(EngineTable, riseRate) == 0x2C && offsetof(EngineTable, fallRate) == 0x34, "engine table");
static_assert(offsetof(DriveTable, front) == 0x60 && offsetof(DriveTable, frontDifferential) == 0x70 && offsetof(DriveTable, rearDifferential) == 0x88, "drive table");
static_assert(offsetof(ModelTables, count) == 0x14 && offsetof(ModelTables, items) == 0x18, "model tables");
static_assert(offsetof(CarTables, count) == 0x24 && offsetof(CarTables, items) == 0x28 && offsetof(CarTables, model) == 0x58 && offsetof(CarTables, ownCopies) == 0x60, "car tables");
static_assert(offsetof(CarSound, activeGroups) == 0x2D8 && offsetof(CarSound, forcedName) == 0x62C && offsetof(CarSoundSlot, sound) == 0x28, "car sound");
using ApplyPartsFn = uintptr_t (*)(CarTables* tables, void* effects, uintptr_t c, uintptr_t d);
using CarSoundUpdateFn = uintptr_t (*)(CarSoundSlot* slot, uintptr_t b, uintptr_t c, uintptr_t d);
using PickCarSoundFn = uintptr_t (*)(CarSound* sound, uint32_t defaultName);

bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0, size = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD && peek(g + pe + 0x50, &size, 4) && size >= 0x0B06D000u ? g : uintptr_t(0);
    }();
    return b;
}
template <typename T> T GameFunction(uintptr_t rva) { return reinterpret_cast<T>(base() + rva); }
uintptr_t CarAddress(uintptr_t pointer) { return pointer & ~uintptr_t(15); }  // the game keeps flags in the low bits of its car pointers

// ======== which car runs on what ========
struct Swap {
    Vehicle v{};            // script thread only
    uintptr_t car = 0;
    uint32_t id = 0;
    int engine = -1, drive = -1;  // what it should have; -1: its own
    uint32_t sound = 0;     // the donor its sound comes from now
    bool restartSound = false;
    uint32_t applied = 0;   // how often the game went over its parts since we asked
    bool engineOn = false, driveOn = false;  // what went in the last time
    float front = -1.f;     // the power to the front wheels after that
};
constexpr int kMax = 64;
Swap g_swaps[kMax];
std::atomic<int> g_count{0}, g_restarts{0};  // 0: the hooks only pass on
SRWLOCK g_lock = SRWLOCK_INIT;
std::atomic<bool> g_fault{false};
std::atomic<uint32_t> g_inFlight{0}, g_picked{0};
ApplyPartsFn g_applyWas = nullptr;
CarSoundUpdateFn g_updateWas = nullptr;
PickCarSoundFn g_pickWas = nullptr;
struct DetourGuard {
    DetourGuard() noexcept { g_inFlight.fetch_add(1, std::memory_order_acq_rel); }
    ~DetourGuard() noexcept { g_inFlight.fetch_sub(1, std::memory_order_acq_rel); }
};
struct Locked {
    Locked() { AcquireSRWLockExclusive(&g_lock); }
    ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
};
int indexOf(uintptr_t car, uint32_t id) {  // the lock is held. The game reuses the memory of cars that are gone, so both have to fit
    for (int i = 0, n = g_count; i < n; ++i) if (g_swaps[i].car == car && (!id || g_swaps[i].id == id)) return i;
    return -1;
}
void forgetAt(int i) {  // the lock is held
    if (g_swaps[i].restartSound) --g_restarts;
    const int last = g_count - 1;
    if (i != last) g_swaps[i] = g_swaps[last];
    g_swaps[last] = Swap{};
    g_count = last;
}
bool swapOf(uint32_t id, Swap* out) {
    Locked l;
    for (int i = 0, n = g_count; i < n; ++i) if (g_swaps[i].id == id) { *out = g_swaps[i]; return true; }
    return false;
}

// ======== power and gears ========
Table* FindTable(Table* const* items, uint32_t count, uint32_t kind) {
    for (uint32_t i = 0; i < count; i++) if (items[i] && items[i]->Kind() == kind) return items[i];
    return nullptr;
}
EngineTable* FindEngineTable(Table* const* items, uint32_t count) { return static_cast<EngineTable*>(FindTable(items, count, ENGINE_TABLE)); }
bool CopyTable(CarTables* to, const ModelTables* from, uint32_t kind) {
    for (uint32_t i = 0; i < to->count; i++) {
        if (!to->items[i] || to->items[i]->Kind() != kind) continue;
        Table* donor = FindTable(from->items, from->count, kind);
        Table* copy = donor ? donor->Clone() : nullptr;
        if (!copy) return false;
        to->items[i] = copy;
        to->ownCopies = true;
        return true;
    }
    return false;
}
const ModelTables* TablesOf(uint32_t model) {  // call it guarded
    const int index = GameFunction<int (*)(uint32_t)>(RVA_MODEL_INDEX)(model);
    const ModelTables* t = index > 0 ? GameFunction<const ModelTables* (*)(int)>(RVA_MODEL_TABLES)(index) : nullptr;
    return t && t->model == model && t->items && t->count && t->count < 256 ? t : nullptr;
}
// Upgrades add a few percent of the car's original value. If the new engine has no limit (0), that turns into a tiny one and it takes forever to rev.
void KeepRevsFree(const ModelTables* from, CarTables* to) {
    const EngineTable* original = FindEngineTable(from->items, from->count);
    EngineTable* engine = FindEngineTable(to->items, to->count);
    if (!original || !engine || engine == FindEngineTable(to->model->items, to->model->count)) return;  // shared by every car of its model
    if (original->riseRate == 0) engine->riseRate = 0;
    if (original->fallRate == 0) engine->fallRate = 0;
}
// Taken from the game's own cars. An axle without power is all zeros.
constexpr Differential NO_POWER = {0.0f, 0.0f, 0.0f}, FRONT_ONLY = {0.75f, 0.75f, 1.0f}, REAR_ONLY = {0.36f, 0.36f, 1.0f}, BOTH_AXLES = {0.7f, 0.7f, 1.0f};
bool ChangeDrive(CarTables* tables, int type) {
    const float front = DRIVE_TYPES[type].front;
    for (uint32_t i = 0; i < tables->count; i++) {
        if (!tables->items[i] || tables->items[i]->Kind() != DRIVE_TABLE) continue;
        auto* drive = static_cast<DriveTable*>(tables->items[i]->Clone());
        if (!drive) return false;
        drive->front = front;
        drive->frontAxle = 2 * front;
        drive->rearAxle = 2 * (1 - front);
        drive->frontDifferential = front == 0 ? NO_POWER : front == 1 ? FRONT_ONLY : BOTH_AXLES;
        drive->rearDifferential = front == 1 ? NO_POWER : front == 0 ? REAR_ONLY : BOTH_AXLES;
        tables->items[i] = drive;
        tables->ownCopies = true;
        return true;
    }
    return false;
}
struct Pass { uintptr_t car = 0; uint32_t id = 0; int engine = -1, drive = -1; bool engineOn = false, driveOn = false; const ModelTables* donor = nullptr; float front = -1.f; };
bool passFor(CarTables* tables, Pass* p) {
    NC_TRY {
        p->car = tables ? CarAddress(tables->car) : 0;
        if (!p->car || !tables->model || !tables->items) return false;
        p->id = *reinterpret_cast<const uint32_t*>(p->car + 0x9C);
    } NC_EXCEPT(0) { return false; }
    Locked l;
    const int i = indexOf(p->car, p->id);
    if (i < 0) return false;
    p->engine = g_swaps[i].engine;
    p->drive = g_swaps[i].drive;
    return true;
}
void before(CarTables* tables, Pass* p) {
    NC_TRY {
        if (p->engine >= 0 && (p->donor = TablesOf(ENGINES[p->engine].donor)) != nullptr) {
            const bool engine = CopyTable(tables, p->donor, ENGINE_TABLE);
            p->engineOn = CopyTable(tables, p->donor, GEARBOX_TABLE) && engine;
        }
        if (p->drive >= 0) p->driveOn = ChangeDrive(tables, p->drive);
    } NC_EXCEPT(0) { g_fault = true; p->donor = nullptr; }
}
void after(CarTables* tables, Pass* p) {
    NC_TRY {
        if (p->donor) KeepRevsFree(p->donor, tables);
        if (const auto* d = static_cast<const DriveTable*>(FindTable(tables->items, tables->count, DRIVE_TABLE))) p->front = d->front;
    } NC_EXCEPT(0) { g_fault = true; }
    Locked l;
    const int i = indexOf(p->car, p->id);
    if (i < 0) return;
    Swap& s = g_swaps[i];
    ++s.applied;
    s.engineOn = p->engineOn; s.driveOn = p->driveOn; s.front = p->front;
    const uint32_t sound = p->engineOn ? ENGINES[p->engine].donor : 0;
    if (s.sound == sound) return;
    s.sound = sound;
    if (!s.restartSound) ++g_restarts;
    s.restartSound = true;
}
// Runs when a car spawns and after every part change, right before the game applies the parts to the car's tables.
uintptr_t ApplyPartsHook(CarTables* tables, void* effects, uintptr_t c, uintptr_t d) {
    DetourGuard guard;
    Pass p;
    const bool ours = g_count.load(std::memory_order_acquire) > 0 && !g_fault && passFor(tables, &p);
    if (ours) before(tables, &p);
    const uintptr_t result = g_applyWas(tables, effects, c, d);
    if (ours) after(tables, &p);
    return result;
}

// ======== sound ========
uintptr_t PickCarSoundHook(CarSound* sound, uint32_t defaultName) {
    DetourGuard guard;
    if (g_count.load(std::memory_order_acquire) > 0 && !g_fault) {
        NC_TRY {
            uint32_t donor = 0;
            const uintptr_t car = sound->car;
            AcquireSRWLockShared(&g_lock);
            for (int i = 0, n = g_count; i < n; ++i) if (g_swaps[i].car == car) donor = g_swaps[i].sound;
            ReleaseSRWLockShared(&g_lock);
            if (donor) sound->forcedName = donor, g_picked = donor;
        } NC_EXCEPT(0) { g_fault = true; }
    }
    return g_pickWas(sound, defaultName);
}
bool TakeSoundRestart(uintptr_t car) {
    Locked l;
    const int i = indexOf(car, 0);
    if (i < 0 || !g_swaps[i].restartSound) return false;
    g_swaps[i].restartSound = false;
    --g_restarts;
    return true;
}
// Sound commands are lost unless one of these is open, and the game only opens its own inside the update below. There are 16 engine sound slots. Lose
// the command that stops one and it's never freed, until every car in the game goes silent. So: always closed again, whatever happens in between.
struct SoundCommands {
    alignas(16) uint8_t state[0x30];
    alignas(16) uint8_t commands[0x1000];
    SoundCommands() { GameFunction<void (*)(void*, uint32_t, void*, uint32_t)>(RVA_OPEN_SOUND_COMMANDS)(state, CAR_SOUND_COMMANDS, commands, sizeof(commands)); }
    ~SoundCommands() { GameFunction<void (*)(void*)>(RVA_CLOSE_SOUND_COMMANDS)(state); }
};
uint32_t removeSound(CarSoundSlot* slot) {  // the groups that were on
    uint32_t groups = 0;
    if (!peek(reinterpret_cast<uintptr_t>(slot->sound) + offsetof(CarSound, activeGroups), &groups, 4)) return 0;
    SoundCommands open;
    NC_TRY { GameFunction<void (*)(CarSoundSlot*)>(RVA_REMOVE_CAR_SOUND)(slot); } NC_EXCEPT(0) { g_fault = true; }
    return groups;
}
void soundOn(CarSoundSlot* slot, uint32_t groups) {
    SoundCommands open;
    NC_TRY {
        for (int group = 0; group < SOUND_GROUPS; group++)
            if (groups >> group & 1) GameFunction<void (*)(void*, int, bool)>(RVA_ENABLE_SOUND_GROUP)(slot->sound->groups, group, true);
    } NC_EXCEPT(0) { g_fault = true; }
}
// The game only picks a car's sound once. After a swap we remove the old one, and this update creates it again.
uintptr_t CarSoundUpdateHook(CarSoundSlot* slot, uintptr_t b, uintptr_t c, uintptr_t d) {
    DetourGuard guard;
    uint32_t groups = 0;
    if (g_restarts.load(std::memory_order_acquire) > 0 && !g_fault && slot && TakeSoundRestart(CarAddress(slot->car)) && slot->sound) groups = removeSound(slot);
    const uintptr_t result = g_updateWas(slot, b, c, d);
    // The game turns these on when a car gets close enough to hear. This one already was, so it would stay silent.
    if (groups && slot->sound) soundOn(slot, groups);
    return result;
}

// ======== the hooks in and out ========
int g_ids[3] = {};
int g_ready = 0;  // 0 not tried, 1 in, -1 not possible
int (*g_hookFn)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
BOOL (*g_unhookFn)(int) = nullptr;
BOOL (*g_addPart)(Vehicle, uint32_t) = nullptr;
BOOL (*g_removePart)(Vehicle, uint32_t) = nullptr;
void unhook() {
    if (!g_unhookFn || g_ready <= 0) return;
    for (int& id : g_ids) { if (id > 0) g_unhookFn(id); id = 0; }
    g_ready = 0;
    for (int i = 0; i < 2000 && g_inFlight.load(std::memory_order_acquire); ++i) Sleep(1);
    if (g_inFlight.load(std::memory_order_acquire)) {  // a call is still inside: this DLL's code has to stay where it is
        HMODULE pinned = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&unhook), &pinned);
        util::log("engines: a call was still running at unload, the plugin stays in memory");
    }
}
bool executable(uintptr_t rva) {
    MEMORY_BASIC_INFORMATION mi;
    return VirtualQuery(reinterpret_cast<void*>(base() + rva), &mi, sizeof mi) && mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
bool ready() {  // the hooks go in with the first swap, not before
    if (g_ready) return g_ready > 0;
    g_ready = -1;
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
        get(g_hookFn, "hookInstall"); get(g_unhookFn, "hookRemove"); get(g_addPart, "addVehiclePart"); get(g_removePart, "removeVehiclePart");
    }
    if (!base() || !g_hookFn || !g_unhookFn) { util::log("engines: not game build 1.0.2.1, or this ViceHook has no hooks: off"); return false; }
    for (uintptr_t rva : {RVA_REMOVE_CAR_SOUND, RVA_ENABLE_SOUND_GROUP, RVA_OPEN_SOUND_COMMANDS, RVA_CLOSE_SOUND_COMMANDS, RVA_MODEL_INDEX, RVA_MODEL_TABLES})
        if (!executable(rva)) { util::log("engines: no code at game+0x%llX: off", (unsigned long long)rva); return false; }
    struct { const char* name; uintptr_t rva; const uint8_t* sig; void* to; void** was; } const hooks[3] = {
        {"car parts", RVA_APPLY_PARTS, kApplySig, reinterpret_cast<void*>(&ApplyPartsHook), reinterpret_cast<void**>(&g_applyWas)},
        {"car sound", RVA_PICK_CAR_SOUND, kPickSig, reinterpret_cast<void*>(&PickCarSoundHook), reinterpret_cast<void**>(&g_pickWas)},
        {"car sound update", RVA_CAR_SOUND_UPDATE, kUpdateSig, reinterpret_cast<void*>(&CarSoundUpdateHook), reinterpret_cast<void**>(&g_updateWas)}};
    for (int i = 0; i < 3; ++i) {
        g_ids[i] = g_hookFn(::g_module, reinterpret_cast<void*>(base() + hooks[i].rva), hooks[i].to, hooks[i].was, hooks[i].sig, 7);
        if (g_ids[i] > 0) continue;
        util::log("engines: the %s code isn't the one we know, or another mod has it: off", hooks[i].name);
        g_ids[i] = 0;
        g_ready = 1;  // take out what went in
        unhook();
        g_ready = -1;
        return false;
    }
    g_ready = 1;
    util::log("engines: hooks in");
    return true;
}

// ======== the car you're in ========
struct Now { Vehicle v{}; vmods::Info info; uint32_t model = 0; int family = -1; std::string key; };
int FamilyOfModel(uint32_t model) { for (const Car& c : CARS) if (c.model == model) return c.family; return -1; }
bool lookAt(const Vehicle& v, Now* n) {
    *n = Now{};
    n->v = v;
    if (!base() || !game::exists(v) || !vmods::inspect(v, &n->info) || !n->info.vehicle || !n->info.ecs || !n->info.compC1E) return false;
    if (!peek(n->info.compC1E + 0x350, &n->model, 4)) return false;
    n->family = FamilyOfModel(n->model);
    uint64_t plate = 0;
    if (n->info.comp && peek(n->info.comp + 0x508, &plate, 8) && plate) n->key = util::fmt("%08x_%016llx", n->model, (unsigned long long)plate);
    return true;
}
float factoryFront(uint32_t model) {  // -1: can't be read
    NC_TRY {
        const ModelTables* t = TablesOf(model);
        const auto* d = t ? static_cast<const DriveTable*>(FindTable(t->items, t->count, DRIVE_TABLE)) : nullptr;
        return d ? d->front : -1.f;
    } NC_EXCEPT(0) { return -1.f; }
    return -1.f;
}

// ---- our file ----
util::Ini g_file;
bool g_fileRead = false;
std::wstring filePath() { return util::dataDir() + L"engine_swaps.ini"; }
util::Ini& file() { if (!g_fileRead) { g_fileRead = true; g_file.load(filePath()); } return g_file; }
void saved(const std::string& key, int* engine, int* drive) {
    *engine = *drive = -1;
    const std::vector<std::string> p = util::split(file().get(key), ',');
    if (p.size() != 2) return;
    for (int i = 0; i < ENGINE_COUNT; ++i) if (p[0] == ENGINES[i].name) *engine = i;
    for (int i = 0; i < DRIVE_TYPE_COUNT; ++i) if (p[1] == DRIVE_TYPES[i].name) *drive = i;
}
void keepInFile(const std::string& key, int engine, int drive) {
    if (key.empty()) return;
    auto& f = file();
    if (engine < 0 && drive < 0) f.kv.erase(std::remove_if(f.kv.begin(), f.kv.end(), [&](const auto& k) { return k.first == key; }), f.kv.end());
    else f.set(key, std::string(engine < 0 ? "Own" : ENGINES[engine].name) + "," + (drive < 0 ? "Own" : DRIVE_TYPES[drive].name));
    f.saveSoon(filePath(), "# Engine swaps and drive types, by model and license plate\n");
}

int64_t enginePart(const Vehicle& v) { vshop::forgetCar(); return vshop::readSlot(v, ENGINE_SLOT); }  // read now, not what the shop page saw a moment ago
// ---- one car after the other: its engine stage to another one and back ----
struct Job {
    Vehicle v{};
    int engine = -1, drive = -1;
    std::string key;     // written to our file when it worked; empty: not
    bool quiet = false;
    int step = 0, tries = 0, ticks = 0;
    double t = 0;
    uint32_t id = 0, part = 0, other = 0;
};
std::vector<Job> g_jobs;  // the first one is at work once its step isn't 0
bool g_keep = false, g_held = false, g_lastOk = false;
int g_engine = 0, g_drive = 0;  // the rows: 0 its own, then the tables
uint32_t g_seen = 0;            // the car the saved swap was looked up for
void put(const Vehicle& v, uint32_t part) { if (!g_addPart || !g_addPart(v, part)) vh::invoke<void>(0xF8D9720AB9633C40ull, v, uint64_t(part), uint64_t(0)); }
void take(const Vehicle& v, uint32_t part) { if (!g_removePart || !g_removePart(v, part)) vh::invoke<void>(0xBAF45734DD937C4Eull, v, uint64_t(part)); }
void putBack(const Job& j) { if (j.part) put(j.v, j.part); else take(j.v, j.other); }
// Drivetrain & Sound keeps the gearbox values it found when you got in, and would write those into the new gearbox. It lets go for that moment.
void hold(bool on) {
    if (on && !g_held && drive::settings.enabled) { g_held = true; drive::settings.enabled = false; }
    else if (!on && g_held) { g_held = false; drive::settings.enabled = true; }
}
void clearApplied(uint32_t id) { Locked l; for (int i = 0, n = g_count; i < n; ++i) if (g_swaps[i].id == id) g_swaps[i].applied = 0; }
bool want(const Job& j, const vmods::Info& info) {
    Locked l;
    int i = indexOf(info.vehicle, 0);
    if (i >= 0 && g_swaps[i].id != info.ecs) forgetAt(i), i = -1;
    if (i < 0) {
        if (g_count >= kMax) return false;
        i = g_count;
        g_swaps[i] = Swap{};
        g_swaps[i].car = info.vehicle;
        g_swaps[i].id = info.ecs;
        g_swaps[i].v = j.v;
        ++g_count;
    }
    g_swaps[i].engine = j.engine;
    g_swaps[i].drive = j.drive;
    g_swaps[i].applied = 0;
    return true;
}
void order(const Vehicle& v, int engine, int drive, const std::string& key, bool quiet);
void finish(bool ok, const char* why) {
    const Job j = g_jobs.front();
    g_jobs.erase(g_jobs.begin());
    hold(false);
    g_lastOk = ok;
    const std::string what = j.engine >= 0 && j.drive >= 0 ? std::string(ENGINES[j.engine].title) + " and " + DRIVE_TYPES[j.drive].title : j.engine >= 0 ? ENGINES[j.engine].title : j.drive >= 0 ? DRIVE_TYPES[j.drive].title : "its own engine and drive type";
    util::log("engines: %08X: %s: %s%s", j.id, what.c_str(), ok ? "on" : "no: ", ok ? "" : why);
    if (ok && !j.key.empty()) keepInFile(j.key, j.engine, j.drive);
    if (!ok && (!j.quiet || j.step >= 2)) util::notify("%s", why);
    else if (ok && !j.quiet) util::notify("This car now has %s", what.c_str());
    if (!ok && j.step >= 2 && (j.engine >= 0 || j.drive >= 0) && game::exists(j.v)) order(j.v, -1, -1, "", true);  // nothing half done: its own things back
}
bool start(Job& j) {  // false: finished already
    Now n;
    if (!lookAt(j.v, &n)) return finish(false, "This vehicle can't be read"), false;
    std::vector<uint32_t> sold;
    const int64_t cur = enginePart(j.v);
    if (n.family < 0 || !vmods::slotParts(n.info, ENGINE_SLOT, &sold)) return finish(false, "The game has no engine upgrades for this one, so it can't be swapped"), false;
    if (cur < 0) return finish(false, "This car's engine can't be read"), false;
    j.id = n.info.ecs;
    j.part = uint32_t(cur);
    j.other = 0;
    for (uint32_t s : FAMILIES[n.family].stages) if (!j.other && s != j.part && std::find(sold.begin(), sold.end(), s) != sold.end()) j.other = s;
    if (!j.other) return finish(false, "The game has no engine upgrades for this one, so it can't be swapped"), false;
    if (j.v == game::vehicle()) hold(true);
    j.step = 1;
    j.ticks = 0;
    return true;
}
void work(double now) {
    if (g_jobs.empty()) return;
    if (!g_jobs.front().step) {
        for (size_t i = 0; i < g_jobs.size();) if (game::exists(g_jobs[i].v)) ++i; else g_jobs.erase(g_jobs.begin() + long(i));
        const auto slow = std::find_if(g_jobs.begin(), g_jobs.end(), [](const Job& j) { return std::fabs(ENTITY::GET_ENTITY_SPEED(j.v)) < 2.f; });  // never in the middle of a drive
        if (slow == g_jobs.end()) return;
        std::rotate(g_jobs.begin(), slow, slow + 1);
        if (!start(g_jobs.front())) return;
    }
    Job& j = g_jobs.front();
    if (!game::exists(j.v)) return finish(false, "The car is gone");
    Swap s;
    if (j.step == 1) {  // the drivetrain gets two ticks to let go
        if (++j.ticks < 3) return;
        Now n;
        if (!lookAt(j.v, &n) || n.info.ecs != j.id || !want(j, n.info)) return finish(false, "This vehicle can't be read");
        put(j.v, j.other);
        j.step = 2;
        j.t = now;
    } else if (j.step == 2) {
        const bool went = !g_fault && swapOf(j.id, &s) && s.applied;
        if (now - j.t < 0.15 || (!went && now - j.t < 3.0)) return;
        clearApplied(j.id);
        putBack(j);
        j.step = 3;
        j.tries = 1;
        j.t = now;
    } else {
        if (now - j.t < 0.15) return;
        const bool went = g_fault || (swapOf(j.id, &s) && s.applied);  // after a fault the hooks only pass on, and the car gets its own things
        if (!went && now - j.t < 1.0) return;
        const bool back = enginePart(j.v) == int64_t(j.part);
        if (back && went) {
            const bool ok = (j.engine < 0 && j.drive < 0) || (!g_fault && (j.engine < 0 || s.engineOn) && (j.drive < 0 || s.driveOn));
            return finish(ok, "The game didn't take it on this car");
        }
        if (now - j.t < 1.0) return;
        if (++j.tries <= 4) { putBack(j); j.t = now; return; }
        finish(false, back ? "The game didn't take it on this car" : "This car's engine upgrade didn't go back on. Check it in the Mod Shop");
    }
}
void order(const Vehicle& v, int engine, int drive, const std::string& key, bool quiet) {
    for (size_t i = 0; i < g_jobs.size();) if (!g_jobs[i].step && g_jobs[i].v == v) g_jobs.erase(g_jobs.begin() + long(i)); else ++i;
    Job j;
    j.v = v; j.engine = engine; j.drive = drive; j.key = key; j.quiet = quiet;
    g_jobs.push_back(j);
}
// What the car has, or is about to get.
void current(const Now& n, int* engine, int* drive) {
    *engine = *drive = -1;
    Swap s;
    if (swapOf(n.info.ecs, &s)) *engine = s.engine, *drive = s.drive;
    for (const Job& j : g_jobs) if (j.v == n.v) *engine = j.engine, *drive = j.drive;
}
void pick(bool engineRow, int at) {
    const Vehicle v = game::vehicle();
    Now n;
    if (!game::exists(v) || !game::driverSeat()) return util::notify("Get in the driver's seat first");
    if (!lookAt(v, &n) || n.family < 0) return util::notify("Swaps work on cars, trucks and vans the game sells engine upgrades for");
    if (!ready()) return util::notify("Engine swaps aren't made for this game version, or another mod uses the same code");
    if (g_fault) return util::notify("Engine swaps switched themselves off after an error. Restart the game");
    int engine = -1, drive = -1;
    current(n, &engine, &drive);
    if (engineRow) {
        engine = at - 1;
        if (engine >= 0 && ENGINES[engine].donor == n.model) { engine = -1; util::toast("That is this car's own engine"); }
    } else {
        drive = at - 1;
        const float front = factoryFront(n.model);
        if (drive >= 0 && front >= 0.f && FactoryDrive(front) == drive) { drive = -1; util::toast("That is this car's own drive type"); }
    }
    g_keep = true;
    order(v, engine, drive, n.key, false);
    if (std::fabs(ENTITY::GET_ENTITY_SPEED(v)) >= 2.f) util::notify("It goes in as soon as you stop");
}
void allOwn() {  // every car we changed gets its own things back
    if (!g_jobs.empty() && g_jobs.front().step == 2 && game::exists(g_jobs.front().v)) {  // the menu may be on its way out: the part first, now
        clearApplied(g_jobs.front().id);
        putBack(g_jobs.front());
        g_jobs.front().step = 3;
        g_jobs.front().tries = 1;
        g_jobs.front().t = util::now();
    }
    std::vector<Vehicle> cars;
    { Locked l; for (int i = 0, n = g_count; i < n; ++i) if (g_swaps[i].engine >= 0 || g_swaps[i].drive >= 0) cars.push_back(g_swaps[i].v); }
    for (size_t i = g_jobs.size(); i-- > 0;) if (!g_jobs[i].step) g_jobs.erase(g_jobs.begin() + long(i)); else { cars.push_back(g_jobs[i].v); g_jobs[i].key.clear(); g_jobs[i].quiet = true; }
    for (const Vehicle& v : cars) if (game::exists(v)) order(v, -1, -1, "", true);
}
void keepTick(double now) {  // a car with a saved swap gets it back when you get in
    static double s_next = 0;
    if (!g_keep || now < s_next) return;
    s_next = now + 0.5;
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || !game::driverSeat()) { g_seen = 0; return; }
    const uint32_t id = vmods::vehicleEcs(v);
    if (!id || id == g_seen) return;
    Now n;
    if (!lookAt(v, &n)) return;
    g_seen = id;
    if (n.key.empty() || n.family < 0) return;
    int engine, drive, e, d;
    saved(n.key, &engine, &drive);
    if (engine < 0 && drive < 0) return;
    current(n, &e, &d);
    if ((e != engine || d != drive) && !g_fault && ready()) order(v, engine, drive, "", true);
}
void forgetTick(double now) {  // cars that are gone, and cars that have their own things and sound back
    static double s_next = 0;
    if (now < s_next || !g_count) return;
    s_next = now + 5.0;
    Swap all[kMax];
    int n = 0;
    { Locked l; n = g_count; std::copy(g_swaps, g_swaps + n, all); }
    for (int i = 0; i < n; ++i) {  // no lock while asking the game: its other threads may be waiting for it in our hooks
        if (std::any_of(g_jobs.begin(), g_jobs.end(), [&](const Job& j) { return j.v == all[i].v; })) continue;
        const bool gone = !game::exists(all[i].v) || vmods::vehicleEcs(all[i].v) != all[i].id;
        Locked l;
        const int at = indexOf(all[i].car, all[i].id);
        if (at >= 0 && (gone || (g_swaps[at].engine < 0 && g_swaps[at].drive < 0 && !g_swaps[at].restartSound))) forgetAt(at);
    }
}
std::string nowText() {
    static double s_next = 0;
    static std::string s_text;
    if (util::now() < s_next) return s_text;
    s_next = util::now() + 0.5;
    Now n;
    int engine = -1, drive = -1;
    if (!game::exists(game::vehicle())) return s_text = "No car";
    if (!lookAt(game::vehicle(), &n) || n.family < 0) return s_text = "Can't be swapped";
    current(n, &engine, &drive);
    return s_text = !g_jobs.empty() ? "Working" : engine < 0 && drive < 0 ? "Its own" : engine < 0 ? DRIVE_TYPES[drive].title : drive < 0 ? ENGINES[engine].title : std::string(ENGINES[engine].title) + " / " + DRIVE_TYPES[drive].title;
}
// Before the plugin goes: the parts are right and nothing of the game leads here. Nothing may wait now, so a swapped engine stays in the car until the
// game goes over its parts the next time. Its tables are the game's own copies.
void letGo() {
    if (!g_jobs.empty() && g_jobs.front().step >= 2 && game::exists(g_jobs.front().v)) putBack(g_jobs.front());
    g_jobs.clear();
    hold(false);
    unhook();
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    std::vector<std::string> engines{"Its Own"}, drives{"Its Own"};
    for (const Engine& e : ENGINES) engines.push_back(e.title);
    for (const DriveType& d : DRIVE_TYPES) drives.push_back(d.title);
    const int page = ui::create("Engine Swap", "vehicle_performance");
    ui::get(page).info("This Car", "The engine and drive type we put in the car you're in.", [] { return nowText(); })
        .list("Engine", &g_engine, engines, "Another car's engine with its power, gears and sound. Pick one with Left and Right, then press {A}.").onEnter([] { pick(true, g_engine); }).noSave()
        .list("Drive Type", &g_drive, drives, "Which wheels get the power. Pick one with Left and Right, then press {A}.").onEnter([] { pick(false, g_drive); }).noSave()
        .action("Back to Its Own", "Puts this car's own engine and drive type back, and forgets the ones saved for it.", [] {
            const Vehicle v = game::vehicle();
            Now n;
            if (!lookAt(v, &n)) return util::notify("Get in a car first");
            int engine = -1, drive = -1;
            current(n, &engine, &drive);
            if (engine < 0 && drive < 0) saved(n.key, &engine, &drive);  // swapped before the menu was loaded again
            keepInFile(n.key, -1, -1);
            g_engine = g_drive = 0;
            if (n.family < 0 || (engine < 0 && drive < 0) || !ready()) return util::notify("This car has its own engine and drive type");
            order(v, -1, -1, "", false);
        })
        .toggle("Keep on My Cars", &g_keep, "A car you swapped gets its engine and drive type back when you get in, after a restart too. Goes on with your first swap.", [] { g_seen = 0; });
    if (const int perf = pageOf("Performance"); perf >= 0) ui::get(perf).link("Engine Swap", page, "Another car's engine with its power, gears and sound, and front, rear or four-wheel drive.");
    else util::log("engines: no page Performance");
}
void tick(double now) {
    if (!g_keep && g_jobs.empty() && !g_count) return;
    if (!game::exists(game::me())) {  // no natives before you are in the world
        if (g_held && !g_jobs.empty()) { hold(false); g_jobs.clear(); }
        return;
    }
    static bool s_told = false;
    if (g_fault && !s_told) {
        s_told = true;
        util::notify("Engine swaps switched themselves off after an error");
        util::log("engines: a fault in the game's code: off until the game restarts");
    }
    keepTick(now);
    work(now);
    forgetTick(now);
}
void off() {
    g_keep = false;
    g_engine = g_drive = 0;
    g_held = false;  // Drivetrain & Sound is switched off now too
    allOwn();  // the next ticks do it; what is saved per car stays in the file for when Keep on My Cars is on again
}
}  // namespace nocat::ported_engines
