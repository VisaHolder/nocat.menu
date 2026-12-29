// Knock out instead of kill. #included by ported_power.cpp, which names where it comes from.
// Six calls in the game's own damage code go through here while it's on: a hit that would kill becomes the game's own knockout. The places are checked
// byte for byte first; the two hooks on the criminal profile that the original also has are left out.
namespace knock {
constexpr uint32_t kExpectedImageSize = 0x0B06D000u;  // 1.0.2.1
// Verified 1.0.2.1 globals & engine helper RVAs
constexpr uint64_t kLocalPlayerPedRva   = 0x0AB56E38ull;  // CPed* g_LocalPlayerPed
constexpr uint64_t kEntityPoolsRva      = 0x0ABBE7C0ull;  // void* g_EntityPools[32]
constexpr uint64_t kGetDeathStateRva    = 0x04E23950ull;  // uint8_t (uint32_t ecsId)
constexpr uint64_t kIsPlayerPedRva      = 0x04E52850ull;  // uint8_t (uint32_t ecsId)
constexpr uint64_t kIsHumanModelRva     = 0x04EAD9E0ull;  // uint8_t (uint32_t modelType)
constexpr uint64_t kGetPedHealthRva     = 0x0062DE50ull;  // float (void* ped)
constexpr uint64_t kApplyKnockOutRva    = 0x01C2B830ull;  // void (calc, resp, victim, dmg, bFlag, p5, p6)
constexpr uint64_t kSetPedKnockedOutRva = 0x01FC7960ull;  // void (void* ped, uint8_t ko)
constexpr uint64_t kGetVehSeatMgrRva    = 0x04EB3780ull;  // void* (uint32_t vehEcsId)
constexpr uint64_t kGetVehDriverRva     = 0x04EB37F0ull;  // void* (void* seatMgrPlus40)

// Verified 1.0.2.1 E8/E9 rel32 call/jmp sites & original callees
constexpr uint64_t kSiteInstantKillRva       = 0x026D2909ull;
constexpr uint64_t kCalleeInstantKillRva     = 0x026D4260ull;

constexpr uint64_t kSiteLethalHealthRva      = 0x026D376Full;
constexpr uint64_t kSiteSubHealthRva         = 0x026D4866ull;
constexpr uint64_t kCalleeApplyHealthRva     = 0x0191D850ull;

constexpr uint64_t kSiteDyingHealth0Rva      = 0x04668B8Cull;
constexpr uint64_t kCalleeSetPedHealthRva    = 0x0191D9B0ull;

constexpr uint64_t kSiteDyingState5Rva       = 0x04668BAAull;
constexpr uint64_t kCalleeSetDeathStateRva   = 0x01FC7AF0ull;

constexpr uint64_t kSiteOnDeathStateChgRva   = 0x0138DB02ull;  // E9 jmp -> OnDeathStateChanged
constexpr uint64_t kCalleeOnDeathStateChgRva = 0x04BB8D00ull;

// Engine function pointer types (Windows x64 ABI)
using GetDeathStateFn      = uint8_t(__fastcall*)(uint32_t ecsId);
using IsPlayerPedFn        = uint8_t(__fastcall*)(uint32_t ecsId);
using IsHumanModelFn       = uint8_t(__fastcall*)(uint32_t modelType);
using GetPedHealthFn       = float(__fastcall*)(void* ped);
using ApplyKnockOutFn      = void(__fastcall*)(void* calc, void* outResp, void* victim, float dmg, uint8_t bFlag,
                                               void* p5, void* p6);
using SetPedKnockedOutFn   = void(__fastcall*)(void* ped, uint8_t ko);
using GetVehSeatMgrFn      = void*(__fastcall*)(uint32_t vehEcsId);
using GetVehDriverFn       = void*(__fastcall*)(void* seatMgrPlus40);

using EvalInstantKillFn    = uint8_t(__fastcall*)(uint32_t weaponHash, void* victim, void* weaponInfo, void* outResp,
                                                  uint64_t* pDamageFlags, void* arg6, float arg7, void* arg8);
using ApplyHealthFn        = void(__fastcall*)(void* calc, void* victim, float newHealth, void* outResp, void* p5,
                                               void* p6, void* p7);
using SetPedHealthFn       = void(__fastcall*)(void* ped, float newHealth, uint8_t bFlag);
using SetDeathStateFn      = void(__fastcall*)(void* ped, int32_t state);
using OnDeathStateChgFn    = void(__fastcall*)(void* healthComp, int32_t oldState, int32_t newState);

struct ByteSig {
    const char* name;
    uint64_t rva;
    uint8_t len;
    uint8_t bytes[20];
};

// Exact byte signatures verified against game_scarlett_master.exe 1.0.2.1
constexpr ByteSig kRequiredSigs[] = {
    {"call_InstantKill", 0x026D2904ull, 14,
     {0x48, 0x89, 0x44, 0x24, 0x28, 0xE8, 0x52, 0x19, 0x00, 0x00, 0x41, 0x8A, 0x4D, 0x08}},
    {"call_LethalApplyHealth", 0x026D376Aull, 15,
     {0x48, 0x89, 0x44, 0x24, 0x28, 0xE8, 0xDC, 0xA0, 0x24, 0xFF, 0xE9, 0xE9, 0x01, 0x00, 0x00}},
    {"call_SubApplyHealth", 0x026D4861ull, 14,
     {0x48, 0x89, 0x44, 0x24, 0x20, 0xE8, 0xE5, 0x8F, 0x24, 0xFF, 0xF6, 0x47, 0x08, 0x04}},
    {"call_DyingSetHealth0", 0x04668B82ull, 15,
     {0xC5, 0xF0, 0x57, 0xC9, 0x48, 0x89, 0xF1, 0x41, 0xB0, 0x01, 0xE8, 0x1F, 0x4E, 0x2B, 0xFD}},
    {"call_DyingSetState5", 0x04668BA2ull, 13,
     {0x48, 0x89, 0xF1, 0xBA, 0x05, 0x00, 0x00, 0x00, 0xE8, 0x41, 0xEF, 0x95, 0xFD}},
    {"jmp_OnDeathStateChanged", 0x0138DAF6ull, 17,
     {0x8B, 0x05, 0x44, 0x14, 0x83, 0x09, 0x89, 0x81, 0xAC, 0x00, 0x00, 0x00, 0xE9, 0xF9, 0xB1, 0x82, 0x03}},
    {"GetDeathState", kGetDeathStateRva, 12,
     {0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x81, 0xF9, 0xFF, 0xFF, 0x01, 0x00}},
    {"IsPlayerPed", kIsPlayerPedRva, 12,
     {0xE9, 0x0B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {"IsHumanModelType", kIsHumanModelRva, 12,
     {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x07, 0x00, 0x00, 0x00, 0x34, 0x01, 0x48}},
    {"GetPedHealth", kGetPedHealthRva, 12,
     {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53}},
    {"ApplyKnockOutHit", kApplyKnockOutRva, 12,
     {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x88}},
    {"SetPedKnockedOut", kSetPedKnockedOutRva, 12,
     {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x8B, 0x99, 0x9C}},
    {"GetVehSeatMgr", kGetVehSeatMgrRva, 12,
     {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15, 0x24, 0xBC, 0xD0, 0x05}},
    {"GetVehDriver", kGetVehDriverRva, 12,
     {0x0F, 0xB6, 0x01, 0x48, 0x83, 0xF8, 0x0F, 0x77, 0x5D, 0x8B, 0x54, 0x81}},
};

struct CallHookSlot {
    const char* name;
    uint64_t callSiteRva;
    uint64_t origCalleeRva;
    void* detourFn;
    int32_t origRel;
    uint8_t* stubAddr;
    bool patched;
};

constexpr size_t kRecentRingSize = 64;
struct RecentPlayerTargetRing {
    std::atomic<uint32_t> ecsIds[kRecentRingSize];
    std::atomic<uint64_t> tickMs[kRecentRingSize];
    std::atomic<uint32_t> cursor{0};

    void record(uint32_t ecsId) {
        if (!ecsId) return;
        const uint64_t now = GetTickCount64();
        for (size_t i = 0; i < kRecentRingSize; ++i) {
            if (ecsIds[i].load(std::memory_order_relaxed) == ecsId) {
                tickMs[i].store(now, std::memory_order_relaxed);
                return;
            }
        }
        const uint32_t idx = cursor.fetch_add(1, std::memory_order_relaxed) % kRecentRingSize;
        ecsIds[idx].store(ecsId, std::memory_order_relaxed);
        tickMs[idx].store(now, std::memory_order_relaxed);
    }

    bool containsRecent(uint32_t ecsId, uint64_t maxAgeMs) const {
        if (!ecsId) return false;
        const uint64_t now = GetTickCount64();
        for (size_t i = 0; i < kRecentRingSize; ++i) {
            if (ecsIds[i].load(std::memory_order_relaxed) == ecsId) {
                const uint64_t ts = tickMs[i].load(std::memory_order_relaxed);
                if (ts != 0 && now >= ts && (now - ts) <= maxAgeMs) return true;
            }
        }
        return false;
    }

    void clear() {
        for (size_t i = 0; i < kRecentRingSize; ++i) {
            ecsIds[i].store(0, std::memory_order_relaxed);
            tickMs[i].store(0, std::memory_order_relaxed);
        }
    }
};

std::atomic<bool> g_live{false};   // the switch is on and no mission runs
std::atomic<int> g_onlyMine{0};    // 0 everyone, 1 only the ones you hit
std::atomic<uint32_t> g_saved{0};  // how many were knocked out instead of killed
RecentPlayerTargetRing g_recentPlayerTargets;

uint64_t g_base = 0;
uint8_t* g_stubPage = nullptr;  // near the game's code; never freed: a thread may still be on its way through
int g_bindState = 0;            // 0 unchecked, 1 fine, -1 not this build
std::atomic<int32_t> g_inHookCount{0};
thread_local bool tls_inHealthBump = false;

GetDeathStateFn g_fnGetDeathState = nullptr;
IsPlayerPedFn g_fnIsPlayerPed = nullptr;
IsHumanModelFn g_fnIsHumanModel = nullptr;
GetPedHealthFn g_fnGetPedHealth = nullptr;
ApplyKnockOutFn g_fnApplyKnockOut = nullptr;
SetPedKnockedOutFn g_fnSetPedKnockedOut = nullptr;
GetVehSeatMgrFn g_fnGetVehSeatMgr = nullptr;
GetVehDriverFn g_fnGetVehDriver = nullptr;

EvalInstantKillFn g_origInstantKill = nullptr;
ApplyHealthFn g_origApplyHealth = nullptr;
SetPedHealthFn g_origSetPedHealth = nullptr;
SetDeathStateFn g_origSetDeathState = nullptr;
OnDeathStateChgFn g_origOnDeathStateChg = nullptr;

// Forward declarations for detours
uint8_t __fastcall detourInstantKill(uint32_t weaponHash, void* victim, void* weaponInfo, void* outResp,
                                     uint64_t* pDamageFlags, void* arg6, float arg7, void* arg8);
void __fastcall detourLethalApplyHealth(void* calc, void* victim, float newHealth, void* outResp, void* p5, void* p6,
                                        void* p7);
void __fastcall detourSubApplyHealth(void* calc, void* victim, float newHealth, void* outResp, void* p5, void* p6,
                                     void* p7);
void __fastcall detourDyingSetHealth0(void* ped, float newHealth, uint8_t bFlag);
void __fastcall detourDyingSetState5(void* ped, int32_t state);
void __fastcall detourOnDeathStateChanged(void* healthComp, int32_t oldState, int32_t newState);

constexpr int kTotalHooks = 6;
CallHookSlot g_hooks[kTotalHooks] = {
    {"InstantKill", kSiteInstantKillRva, kCalleeInstantKillRva, reinterpret_cast<void*>(&detourInstantKill), 0, nullptr,
     false},
    {"LethalApplyHealth", kSiteLethalHealthRva, kCalleeApplyHealthRva,
     reinterpret_cast<void*>(&detourLethalApplyHealth), 0, nullptr, false},
    {"SubApplyHealth", kSiteSubHealthRva, kCalleeApplyHealthRva, reinterpret_cast<void*>(&detourSubApplyHealth), 0,
     nullptr, false},
    {"DyingSetHealth0", kSiteDyingHealth0Rva, kCalleeSetPedHealthRva, reinterpret_cast<void*>(&detourDyingSetHealth0),
     0, nullptr, false},
    {"DyingSetState5", kSiteDyingState5Rva, kCalleeSetDeathStateRva, reinterpret_cast<void*>(&detourDyingSetState5), 0,
     nullptr, false},
    {"OnDeathStateChanged", kSiteOnDeathStateChgRva, kCalleeOnDeathStateChgRva,
     reinterpret_cast<void*>(&detourOnDeathStateChanged), 0, nullptr, false},
};

bool sehPeek(uint64_t addr, void* out, size_t n) {
    if (addr < 0x10000ull || !out || n == 0) return false;
    NC_TRY {
        std::memcpy(out, reinterpret_cast<const void*>(addr), n);
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehWriteRel32(uint64_t siteDispAddr, int32_t rel) {
    void* at = reinterpret_cast<void*>(siteDispAddr);
    DWORD oldProt = 0;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &oldProt)) return false;
    bool ok = true;
    NC_TRY {
        *static_cast<volatile int32_t*>(at) = rel;
    } NC_EXCEPT(0) {
        ok = false;
    }
    DWORD tmp = 0;
    VirtualProtect(at, 4, oldProt, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return ok;
}

void sehWriteStubTarget(uint8_t* stubAddr, uint64_t target) {
    if (!stubAddr) return;
    NC_TRY {
        *reinterpret_cast<volatile uint64_t*>(stubAddr + 8) = target;
    } NC_EXCEPT(0) {
    }
    FlushInstructionCache(GetCurrentProcess(), stubAddr, 16);
}

struct PedProbe {
    bool valid;
    bool isPlayer;
    bool isHuman;
    uint32_t ecsId;
    uint8_t deathState;
};

PedProbe sehProbePed(void* ped) {
    PedProbe out{};
    if (!ped || reinterpret_cast<uintptr_t>(ped) < 0x10000ull) return out;
    NC_TRY {
        const auto* base = static_cast<const uint8_t*>(ped);
        const uint32_t ecsId = *reinterpret_cast<const uint32_t*>(base + 0x9C);
        if (ecsId == 0 || (ecsId & 0x1FFFFu) == 0x1FFFFu) return out;
        out.ecsId = ecsId;

        void* localPlayer = *reinterpret_cast<void* const*>(g_base + kLocalPlayerPedRva);
        if (ped == localPlayer || (g_fnIsPlayerPed && g_fnIsPlayerPed(ecsId) != 0)) {
            out.valid = true;
            out.isPlayer = true;
            return out;
        }

        const void* modelInfo = *reinterpret_cast<void* const*>(base + 0x20);
        if (modelInfo && reinterpret_cast<uintptr_t>(modelInfo) >= 0x10000ull && g_fnIsHumanModel) {
            const uint32_t modelType =
                *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(modelInfo) + 0x264);
            out.isHuman = (g_fnIsHumanModel(modelType) != 0);
        }
        out.deathState = g_fnGetDeathState ? g_fnGetDeathState(ecsId) : 0;
        out.valid = true;
        return out;
    } NC_EXCEPT(0) {
        return PedProbe{};
    }
}

void* sehReadHealthCompPed(void* healthComp) {
    if (!healthComp || reinterpret_cast<uintptr_t>(healthComp) < 0x10000ull) return nullptr;
    NC_TRY {
        return *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(healthComp) + 0xD20);
    } NC_EXCEPT(0) {
        return nullptr;
    }
}

bool sehSetHealthCompState4(void* healthComp) {
    if (!healthComp || reinterpret_cast<uintptr_t>(healthComp) < 0x10000ull) return false;
    NC_TRY {
        *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(healthComp) + 0xA8) = 4;
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

void* sehResolveEntityHandle(uint32_t handle) {
    const uint32_t index = handle & 0x1FFFFu;
    if (index == 0x1FFFFu) return nullptr;
    NC_TRY {
        const uint32_t poolId = (handle >> 17) & 0x1Fu;
        void* const* pools = reinterpret_cast<void* const*>(g_base + kEntityPoolsRva);
        const uint8_t* pool = static_cast<const uint8_t*>(pools[poolId]);
        if (!pool) return nullptr;
        const uint32_t* meta = *reinterpret_cast<const uint32_t* const*>(pool + 0x28);
        const uint32_t mask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (!meta) return nullptr;
        const uint32_t entry = meta[index];
        const uint32_t gen = (entry >> 17) & 0x3FFu;
        if (gen != (handle >> 22)) return nullptr;
        if ((entry & mask) != mask) return nullptr;
        const uint32_t stride = *reinterpret_cast<const uint32_t*>(pool + 0x08);
        uint8_t* items = *reinterpret_cast<uint8_t* const*>(pool + 0x00);
        if (!items) return nullptr;
        return items + static_cast<uint64_t>(stride) * index;
    } NC_EXCEPT(0) {
        return nullptr;
    }
}

bool sehIsCalcAttackerPlayer(void* calc) {
    if (!calc || reinterpret_cast<uintptr_t>(calc) < 0x10000ull) return false;
    NC_TRY {
        const uint32_t attackerHandle = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(calc) + 0x60);
        void* attacker = sehResolveEntityHandle(attackerHandle);
        if (!attacker) return false;

        void* localPlayer = *reinterpret_cast<void* const*>(g_base + kLocalPlayerPedRva);
        if (attacker == localPlayer) return true;

        const auto* ent = static_cast<const uint8_t*>(attacker);
        const uint8_t entType = ent[0x30];
        if (entType == 3) {
            const uint32_t ecsId = *reinterpret_cast<const uint32_t*>(ent + 0x9C);
            return g_fnIsPlayerPed && g_fnIsPlayerPed(ecsId) != 0;
        }
        if (entType == 2 && g_fnGetVehSeatMgr && g_fnGetVehDriver) {
            const uint32_t vehEcsId = *reinterpret_cast<const uint32_t*>(ent + 0x9C);
            void* seatMgr = g_fnGetVehSeatMgr(vehEcsId);
            if (!seatMgr) return false;
            void* driver = g_fnGetVehDriver(static_cast<uint8_t*>(seatMgr) + 0x40);
            if (!driver) return false;
            if (driver == localPlayer) return true;
            const uint32_t drvEcsId = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(driver) + 0x9C);
            return g_fnIsPlayerPed && g_fnIsPlayerPed(drvEcsId) != 0;
        }
        return false;
    } NC_EXCEPT(0) {
        return false;
    }
}

void* sehRecoverCalcFromFlags(uint64_t* pDamageFlags, void* expectedVictim, uint32_t expectedWeaponHash) {
    if (!pDamageFlags || reinterpret_cast<uintptr_t>(pDamageFlags) < 0x10010ull) return nullptr;
    NC_TRY {
        uint8_t* candidate = reinterpret_cast<uint8_t*>(pDamageFlags) - 0x10;
        void* victimField = *reinterpret_cast<void**>(candidate + 0x20);
        uint32_t weaponField = *reinterpret_cast<uint32_t*>(candidate + 0x7C);
        if (victimField == expectedVictim && weaponField == expectedWeaponHash) {
            return candidate;
        }
        return nullptr;
    } NC_EXCEPT(0) {
        return nullptr;
    }
}

bool sehMarkShouldKnockOut(void* outResp, uint64_t* pDamageFlags) {
    if (!outResp) return false;
    NC_TRY {
        auto* r = static_cast<uint8_t*>(outResp);
        r[0x08] = static_cast<uint8_t>((r[0x08] & 0xBBu) | 0x80u);
        r[0x09] = static_cast<uint8_t>(r[0x09] | 0x02u);
        if (pDamageFlags) {
            *pDamageFlags &= ~2ull;
        }
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehExecuteKnockOut(void* calc, void* outResp, void* victim) {
    if (!calc || !outResp || !victim || !g_fnApplyKnockOut || !g_fnGetPedHealth) return false;
    NC_TRY {
        auto* r = static_cast<uint8_t*>(outResp);
        r[0x08] = static_cast<uint8_t>(r[0x08] & 0xBBu);
        r[0x09] = static_cast<uint8_t>(r[0x09] | 0x02u);
        float curHp = g_fnGetPedHealth(victim);
        if (!(curHp > 0.0f) || curHp < 1.0f) curHp = 1.0f;
        g_fnApplyKnockOut(calc, outResp, victim, curHp, 0, nullptr, nullptr);
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehBlockDamagedKnockedOut(void* outResp) {
    if (!outResp) return false;
    NC_TRY {
        auto* r = static_cast<uint8_t*>(outResp);
        r[0x08] = static_cast<uint8_t>((r[0x08] & 0xCBu) | 0x20u);
        *reinterpret_cast<float*>(r + 0x10) = 0.0f;
        *reinterpret_cast<float*>(r + 0x14) = 0.0f;
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehIsResponseLethal(void* outResp) {
    if (!outResp) return false;
    NC_TRY {
        return (static_cast<const uint8_t*>(outResp)[0x08] & 0x44u) != 0;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehKeepPedAliveHealth(void* ped, float minHp, uint8_t bFlag) {
    if (!ped || !g_fnGetPedHealth || !g_origSetPedHealth) return false;
    NC_TRY {
        const float hp = g_fnGetPedHealth(ped);
        if (hp < minHp) {
            g_origSetPedHealth(ped, minHp, bFlag);
        }
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

bool sehForcePedKnockedOutState(void* ped) {
    if (!ped || !g_fnSetPedKnockedOut) return false;
    NC_TRY {
        g_fnSetPedKnockedOut(ped, 1);
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
}

// Scope & eligibility check
bool matchesScope(void* calc, uint32_t victimEcsId) {
    const bool byPlayer = calc ? sehIsCalcAttackerPlayer(calc) : false;
    if (byPlayer) {
        g_recentPlayerTargets.record(victimEcsId);
    }
    if (g_onlyMine.load(std::memory_order_relaxed) == 0) {
        return true;
    }
    return byPlayer || g_recentPlayerTargets.containsRecent(victimEcsId, 30000ull);
}

// The detours
struct InHookGuard {
    InHookGuard() { g_inHookCount.fetch_add(1, std::memory_order_acquire); }
    ~InHookGuard() { g_inHookCount.fetch_sub(1, std::memory_order_release); }
};

uint8_t __fastcall detourInstantKill(uint32_t weaponHash, void* victim, void* weaponInfo, void* outResp,
                                     uint64_t* pDamageFlags, void* arg6, float arg7, void* arg8) {
    InHookGuard guard;
    const uint8_t orig = g_origInstantKill(weaponHash, victim, weaponInfo, outResp, pDamageFlags, arg6, arg7, arg8);
    if (!g_live.load(std::memory_order_relaxed)) {
        return orig;
    }

    const PedProbe p = sehProbePed(victim);
    if (!p.valid || p.isPlayer || !p.isHuman) return orig;

    void* calc = sehRecoverCalcFromFlags(pDamageFlags, victim, weaponHash);
    if (!matchesScope(calc, p.ecsId)) return orig;

    if (orig == 0) return 0;

    if (p.deathState <= 3) {
        if (sehMarkShouldKnockOut(outResp, pDamageFlags)) {
            return 0;
        }
    } else if (p.deathState == 4) {
        return 0;
    }
    return orig;
}

void handleApplyHealthHook(void* calc, void* victim, float newHealth, void* outResp, void* p5, void* p6, void* p7,
                           bool isAlwaysLethalSite) {
    InHookGuard guard;
    if (!g_live.load(std::memory_order_relaxed)) {
        g_origApplyHealth(calc, victim, newHealth, outResp, p5, p6, p7);
        return;
    }

    const PedProbe p = sehProbePed(victim);
    if (!p.valid || p.isPlayer || !p.isHuman) {
        g_origApplyHealth(calc, victim, newHealth, outResp, p5, p6, p7);
        return;
    }

    if (!matchesScope(calc, p.ecsId)) {
        g_origApplyHealth(calc, victim, newHealth, outResp, p5, p6, p7);
        return;
    }

    const bool lethal = isAlwaysLethalSite || !(newHealth > 0.0001f) || sehIsResponseLethal(outResp);

    if (p.deathState == 4) {
        if (sehBlockDamagedKnockedOut(outResp)) {
            return;
        }
        g_origApplyHealth(calc, victim, newHealth, outResp, p5, p6, p7);
        return;
    }

    if (lethal && p.deathState <= 3) {
        if (sehExecuteKnockOut(calc, outResp, victim)) {
            g_saved.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }

    g_origApplyHealth(calc, victim, newHealth, outResp, p5, p6, p7);
}

void __fastcall detourLethalApplyHealth(void* calc, void* victim, float newHealth, void* outResp, void* p5, void* p6,
                                        void* p7) {
    handleApplyHealthHook(calc, victim, newHealth, outResp, p5, p6, p7, true);
}

void __fastcall detourSubApplyHealth(void* calc, void* victim, float newHealth, void* outResp, void* p5, void* p6,
                                     void* p7) {
    handleApplyHealthHook(calc, victim, newHealth, outResp, p5, p6, p7, false);
}

void __fastcall detourDyingSetHealth0(void* ped, float newHealth, uint8_t bFlag) {
    InHookGuard guard;
    if (!g_live.load(std::memory_order_relaxed)) {
        g_origSetPedHealth(ped, newHealth, bFlag);
        return;
    }

    const PedProbe p = sehProbePed(ped);
    if (p.valid && !p.isPlayer && p.isHuman && p.deathState <= 4 && matchesScope(nullptr, p.ecsId)) {
        if (sehKeepPedAliveHealth(ped, 10.0f, bFlag)) {
            return;
        }
    }
    g_origSetPedHealth(ped, newHealth, bFlag);
}

void __fastcall detourDyingSetState5(void* ped, int32_t state) {
    InHookGuard guard;
    if (!g_live.load(std::memory_order_relaxed) || state < 5) {
        g_origSetDeathState(ped, state);
        return;
    }

    const PedProbe p = sehProbePed(ped);
    if (p.valid && !p.isPlayer && p.isHuman && p.deathState <= 4 && matchesScope(nullptr, p.ecsId)) {
        if (sehForcePedKnockedOutState(ped)) {
            return;
        }
    }
    g_origSetDeathState(ped, state);
}

// Master chokepoint: catches EVERY attempt across the entire game to transition an eligible human NPC to DYING(5)/DEAD(6)
void __fastcall detourOnDeathStateChanged(void* healthComp, int32_t oldState, int32_t newState) {
    InHookGuard guard;
    if (!g_live.load(std::memory_order_relaxed) || newState < 5 || oldState >= 5) {
        g_origOnDeathStateChg(healthComp, oldState, newState);
        return;
    }

    void* ped = sehReadHealthCompPed(healthComp);
    const PedProbe p = sehProbePed(ped);
    if (!p.valid || p.isPlayer || !p.isHuman) {
        g_origOnDeathStateChg(healthComp, oldState, newState);
        return;
    }
    if (!matchesScope(nullptr, p.ecsId)) {
        g_origOnDeathStateChg(healthComp, oldState, newState);
        return;
    }

    // Clamp state back to 4 (KNOCKED OUT) before g_PedDeathState[ecsId] or death events see 5/6
    if (sehSetHealthCompState4(healthComp)) {
        if (oldState != 4) {
            g_saved.fetch_add(1, std::memory_order_relaxed);
            g_origOnDeathStateChg(healthComp, oldState, 4);
        }
        if (!tls_inHealthBump) {
            tls_inHealthBump = true;
            sehKeepPedAliveHealth(ped, 10.0f, 0);
            tls_inHealthBump = false;
        }
        return;
    }

    g_origOnDeathStateChg(healthComp, oldState, newState);
}

uint8_t* allocNearPage(uint64_t imageBase, uint64_t imageSize) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000ull;
    const uint64_t belowStart = (imageBase > gran) ? ((imageBase - gran) & ~(gran - 1)) : gran;
    const uint64_t aboveStart = (imageBase + imageSize + gran - 1) & ~(gran - 1);
    constexpr uint64_t kMaxProbe = 0x58000000ull;  // ~1.37 GB, guarantees all sites in rel32 range

    for (uint64_t d = 0; d < kMaxProbe; d += gran) {
        const uint64_t cands[2] = {
            (belowStart > d) ? (belowStart - d) : 0ull,
            aboveStart + d,
        };
        for (uint64_t cand : cands) {
            if (cand < 0x10000ull) continue;
            MEMORY_BASIC_INFORMATION mi{};
            if (!VirtualQuery(reinterpret_cast<void*>(cand), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(cand), 0x1000, MEM_RESERVE | MEM_COMMIT,
                                   PAGE_EXECUTE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    }
    return nullptr;
}

bool bind() {
    if (g_bindState != 0) return g_bindState > 0;
    g_bindState = -1;
    g_base = base();
    uint32_t peOff = 0, imgSize = 0;
    if (!g_base || !sehPeek(g_base + 0x3C, &peOff, 4) || !sehPeek(g_base + peOff + 0x18 + 0x38, &imgSize, 4) || imgSize < kExpectedImageSize) {
        util::log("ported_power: Knock Out is for another build of the game");
        return false;
    }
    for (const ByteSig& s : kRequiredSigs) {
        uint8_t actual[20] = {};
        if (!sehPeek(g_base + s.rva, actual, s.len) || std::memcmp(actual, s.bytes, s.len) != 0) {
            util::log("ported_power: Knock Out stays off, %s isn't what it was at 0x%08X", s.name, uint32_t(s.rva));
            return false;
        }
    }
    g_fnGetDeathState    = reinterpret_cast<GetDeathStateFn>(g_base + kGetDeathStateRva);
    g_fnIsPlayerPed      = reinterpret_cast<IsPlayerPedFn>(g_base + kIsPlayerPedRva);
    g_fnIsHumanModel     = reinterpret_cast<IsHumanModelFn>(g_base + kIsHumanModelRva);
    g_fnGetPedHealth     = reinterpret_cast<GetPedHealthFn>(g_base + kGetPedHealthRva);
    g_fnApplyKnockOut    = reinterpret_cast<ApplyKnockOutFn>(g_base + kApplyKnockOutRva);
    g_fnSetPedKnockedOut = reinterpret_cast<SetPedKnockedOutFn>(g_base + kSetPedKnockedOutRva);
    g_fnGetVehSeatMgr    = reinterpret_cast<GetVehSeatMgrFn>(g_base + kGetVehSeatMgrRva);
    g_fnGetVehDriver     = reinterpret_cast<GetVehDriverFn>(g_base + kGetVehDriverRva);

    g_origInstantKill     = reinterpret_cast<EvalInstantKillFn>(g_base + kCalleeInstantKillRva);
    g_origApplyHealth     = reinterpret_cast<ApplyHealthFn>(g_base + kCalleeApplyHealthRva);
    g_origSetPedHealth    = reinterpret_cast<SetPedHealthFn>(g_base + kCalleeSetPedHealthRva);
    g_origSetDeathState   = reinterpret_cast<SetDeathStateFn>(g_base + kCalleeSetDeathStateRva);
    g_origOnDeathStateChg = reinterpret_cast<OnDeathStateChgFn>(g_base + kCalleeOnDeathStateChgRva);

    g_stubPage = allocNearPage(g_base, imgSize);
    if (!g_stubPage) {
        util::log("ported_power: Knock Out stays off, no room near the game's code");
        return false;
    }
    uint8_t* cursor = g_stubPage;  // 32 bytes each: 90 90, jmp [rip+0], the address on an 8-byte boundary
    for (CallHookSlot& h : g_hooks) {
        if (!sehPeek(g_base + h.callSiteRva + 1, &h.origRel, 4)) return false;
        const int64_t rel = int64_t(reinterpret_cast<uint64_t>(cursor)) - int64_t(g_base + h.callSiteRva + 5);
        if (rel < INT32_MIN || rel > INT32_MAX) {
            util::log("ported_power: Knock Out stays off, %s is out of reach", h.name);
            return false;
        }
        static const uint8_t kNopJmpRip0[8] = {0x90, 0x90, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        std::memcpy(cursor, kNopJmpRip0, sizeof(kNopJmpRip0));
        const uint64_t target = reinterpret_cast<uint64_t>(h.detourFn);
        std::memcpy(cursor + 8, &target, 8);
        h.stubAddr = cursor;
        cursor += 32;
    }
    FlushInstructionCache(GetCurrentProcess(), g_stubPage, 512);
    g_bindState = 1;
    return true;
}
void disarm(bool forShutdown) {
    g_live = false;
    if (g_bindState <= 0) return;
    for (CallHookSlot& h : g_hooks) {
        if (h.patched && sehWriteRel32(g_base + h.callSiteRva + 1, h.origRel)) h.patched = false;
        if (forShutdown && h.stubAddr) sehWriteStubTarget(h.stubAddr, g_base + h.origCalleeRva);
    }
    if (forShutdown) {  // nobody may still be inside when the plugin goes
        const ULONGLONG deadline = GetTickCount64() + 250;
        while (g_inHookCount.load(std::memory_order_acquire) > 0 && GetTickCount64() < deadline) Sleep(1);
    }
    g_recentPlayerTargets.clear();
}
bool arm() {
    if (!bind()) return false;
    for (CallHookSlot& h : g_hooks) {
        if (h.patched) continue;
        sehWriteStubTarget(h.stubAddr, reinterpret_cast<uint64_t>(h.detourFn));
        const int64_t rel = int64_t(reinterpret_cast<uint64_t>(h.stubAddr)) - int64_t(g_base + h.callSiteRva + 5);
        if (!sehWriteRel32(g_base + h.callSiteRva + 1, int32_t(rel))) {
            util::log("ported_power: Knock Out couldn't change %s", h.name);
            disarm(false);
            return false;
        }
        h.patched = true;
    }
    return true;
}

bool g_on = false, g_in = false;
int g_who = 0;
void tick(double now) {
    static double s_next = 0;
    if (!g_on) {
        if (g_in) disarm(false), g_in = false;
        return;
    }
    if (g_in && now < s_next && s_next - now < 1.0) return;
    s_next = now + 0.25;
    if (!g_in) {
        if (!arm()) { g_on = false; return util::notify("Knock Out isn't available in this game build"); }
        g_in = true;
    }
    g_onlyMine = g_who;
    g_live = weatherfix::missionNow() == 0 && !nocat::modes::current();  // someone who must die for the story does; not sure counts as a mission. A game mode counts its dead
}
}  // namespace knock
