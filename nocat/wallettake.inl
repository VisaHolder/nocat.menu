// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat: another part in a garage car's slot. The game's own remove refuses the plain items a parked car is made of (class
// 0x063968E0), so the item stays, with its GUID, owner and slot, and is pointed at the new part's record: the one the
// game's own lookup (0x00B1ED80) gives for it. Everything is checked first, under the inventory's lock.
// 0 done, 1 not found, 2 not a plain item, 3 not the slot or part expected, 4 fault, 5 the game has no such part, -1 unavailable.
namespace {
const Sig kSwapSigs[] = {
    {0x05416470u, {0x48, 0x83, 0x3A, 0x00, 0x74, 0x18, 0x48, 0x83, 0x7A, 0x08, 0x00, 0x49}},
    {0x004E2F40u, {0x48, 0x8D, 0x41, 0x08, 0x48, 0x85, 0xC9, 0x4C, 0x8D, 0x15, 0x82, 0x72}},
};
int swapLocked(int invId, const uint64_t guid[2], uint32_t slot, uint32_t was, uint32_t now, bool car) {
    NC_TRY {
        void* const manager = *reinterpret_cast<void* const*>(g_base + kAddManager); uint8_t* const inventory = manager ? static_cast<uint8_t*>(reinterpret_cast<void* (*)(void*, int)>(g_base + kAddFind)(manager, invId)) : nullptr; if (!inventory) return -1;
        void* const store = *reinterpret_cast<void**>(inventory + 0x10); if (!store) return -1;
        alignas(16) uint64_t key[2] = {swapWords(guid[0]), swapWords(guid[1])}; uint8_t* const it = static_cast<uint8_t*>(reinterpret_cast<void* (*)(void*, void*)>(g_base + 0x05416470)(store, key)); if (!it) return 1;
        if (!car && *reinterpret_cast<uint64_t*>(it) != g_base + 0x063968E0) return 2;
        const uint8_t* const def = *reinterpret_cast<uint8_t**>(it + 0x38); if (*reinterpret_cast<uint32_t*>(it + 0x40) != slot || !def || *reinterpret_cast<const uint32_t*>(def + 8) != was) return 3;
        uint8_t* const items = *reinterpret_cast<uint8_t**>(g_base + 0x09DF78E0); void* const book = items ? *reinterpret_cast<void**>(items + 0xC80) : nullptr; if (!book) return -1;
        auto record = [&](uint32_t h) { return static_cast<uint8_t*>(reinterpret_cast<void* (*)(void*, uint32_t)>(g_base + 0x00B1ED80)(book, h)); };
        if (record(was) != def) return -1;  // the lookup isn't the one we think: nothing is touched
        uint8_t* const next = record(now); if (!next || *reinterpret_cast<uint32_t*>(next + 8) != now) return 5;
        if (car) for (const uint8_t* d : {def, static_cast<const uint8_t*>(next)}) { std::string h; for (int o = 0; o < 0x60; o += 4) h += util::fmt(" %X", *reinterpret_cast<const uint32_t*>(d + o)); util::log("wallet: a car's record:%s", h.c_str()); }
        *reinterpret_cast<uint8_t**>(it + 0x38) = next; return 0;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 4; }
}
int guardedSwap(int invId, const uint64_t guid[2], uint32_t slot, uint32_t was, uint32_t now, bool car) {
    NC_TRY { void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex); reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex); const int r = swapLocked(invId, guid, slot, was, now, car); reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex); return r; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 4; }
}
}  // namespace
int swapPart(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t was, uint32_t now, bool car) {
    if (g_faulted || !check() || !addSigsOk()) return -1;
    for (const Sig& s : kSwapSigs) if (memcmp(reinterpret_cast<const void*>(g_base + s.rva), s.b, sizeof(s.b)) != 0) { util::log("wallet: swapPart off: the bytes at RVA %08X don't match", s.rva); return -1; }
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who); if (inv == 0 || inv == -1 || !was || !now || !(guid[0] | guid[1])) return -1;
    return guardedSwap(inv, guid, slot, was, now, car);
}

// A part taken off a parked car, by the game's own "remove" change inside its own transaction (how a sale takes an item out). Only
// a plain item with nothing under it, in the slot and of the type expected. The game does it a moment later: look again.
// 0 asked for, 1 not found, 2 not a plain item, 3 not the slot or part expected, 4 fault, 5 refused, -1 unavailable.
namespace {
const Sig kTakeSig = {0x01D82990u, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x68, 0x48, 0x8D, 0x44}};
constexpr uint32_t kTakeReason = 0x3B8F078Au;
uint8_t* plainItem(int invId, const uint64_t guid[2], uint32_t slot, uint32_t was, int* r, bool car = false) {
    void* const manager = *reinterpret_cast<void* const*>(g_base + kAddManager);
    uint8_t* const inventory = manager ? static_cast<uint8_t*>(reinterpret_cast<void* (*)(void*, int)>(g_base + kAddFind)(manager, invId)) : nullptr;
    void* const store = inventory ? *reinterpret_cast<void**>(inventory + 0x10) : nullptr;
    if (!store) return *r = -1, nullptr;
    alignas(16) uint64_t key[2] = {swapWords(guid[0]), swapWords(guid[1])};
    uint8_t* const it = static_cast<uint8_t*>(reinterpret_cast<void* (*)(void*, void*)>(g_base + 0x05416470)(store, key));
    if (!it) return *r = 1, nullptr;
    if ((*reinterpret_cast<uint64_t*>(it) != g_base + 0x063968E0) != car) return *r = 2, nullptr;
    const uint8_t* const def = *reinterpret_cast<uint8_t**>(it + 0x38);
    if (*reinterpret_cast<uint32_t*>(it + 0x40) != slot || !def || *reinterpret_cast<const uint32_t*>(def + 8) != was) return *r = 3, nullptr;
    return *r = 0, it;
}
int guardedTake(uint64_t query, int invId, const uint64_t guid[2], uint32_t slot, uint32_t was, bool car = false) {
    NC_TRY {
        void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex);
        alignas(16) uint8_t change[0x40] = {};
        int r = -1;
        reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex);
        NC_TRY {
            if (const uint8_t* const it = plainItem(invId, guid, slot, was, &r, car)) {
                memcpy(change + 0x10, &kTakeReason, 4); memcpy(change + 0x18, it + 0x20, 16); memcpy(change + 0x28, it + 0x18, 8); memcpy(change + 0x30, &was, 4);
            }
        } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { r = 4; }
        reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex);
        if (r) return r;
        uint32_t id = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint64_t tx = reinterpret_cast<NewTransactionFn>(g_base + kNewTransactionRva)(query, kTakeReason, 0, 0);
        if (!tx) return 5;
        const bool ok = reinterpret_cast<uint8_t (*)(uint64_t, void*, uint8_t)>(g_base + kTakeSig.rva)(tx, change, 0) != 0;
        if (*reinterpret_cast<const uint32_t*>(tx + kTxChangesOff)) reinterpret_cast<CommitFn>(g_base + kCommitRva)(query, &id, &tx);
        else (*reinterpret_cast<DeleteTransactionFn**>(tx))[3](tx, 1);
        return ok ? 0 : 5;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 4; }
}
// What a parked car's own item says beside its parts: +0x5C the number its car goes by, +0x68 the game's record of how it looks,
// +0x7C the factory version it is. A 0 leaves that one as it is; was: what they were
int guardedStamp(int invId, const uint64_t guid[2], uint32_t slot, uint32_t is, uint32_t number, uint32_t look, uint32_t version, uint32_t was[3]) {
    NC_TRY {
        void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex);
        int r = -1;
        reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex);
        NC_TRY {
            if (uint8_t* const it = plainItem(invId, guid, slot, is, &r, true)) {
                const uint32_t off[3] = {0x5C, 0x68, 0x7C}, now[3] = {number, look, version};
                for (int k = 0; k < 3; ++k) { memcpy(&was[k], it + off[k], 4); if (now[k]) memcpy(it + off[k], &now[k], 4); }
            }
        } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { r = 4; }
        reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex);
        return r;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 4; }
}
// Where a parked car says it stands: +0x54 its spot (the slot it's in), +0x58 whose it is (0: both of you), +0x6C its state (32: parked),
// +0x70 the property (its item), +0x80 a 1 that every car the game parked has. The game writes these when you drive one in, and parks a car only from them. all: the item's words before
int guardedPlace(int invId, const uint64_t guid[2], uint32_t slot, uint32_t is, uint32_t prop, uint32_t all[40]) {
    NC_TRY {
        void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex);
        int r = -1;
        reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex);
        NC_TRY {
            if (uint8_t* const it = plainItem(invId, guid, slot, is, &r, true)) {
                memcpy(all, it, 0x90);
                if (prop) { const uint32_t none = 0, parked = 32; const uint8_t one = 1; memcpy(it + 0x54, &slot, 4); memcpy(it + 0x58, &none, 4); memcpy(it + 0x6C, &parked, 4); memcpy(it + 0x70, &prop, 4); memcpy(it + 0x80, &one, 1); }
            }
        } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { r = 4; }
        reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex);
        return r;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 4; }
}
bool takeReady() { return !g_faulted && check() && addSigsOk() && bankCreditSupported(nullptr) && memcmp(reinterpret_cast<const void*>(g_base + kTakeSig.rva), kTakeSig.b, sizeof(kTakeSig.b)) == 0; }
}  // namespace
int takePart(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t was) {
    if (!takeReady()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who); Purse p;
    if (inv == 0 || inv == -1 || !was || !(guid[0] | guid[1]) || !guardedPurse(who, &p) || !p.query) return -1;
    return guardedTake(p.query, inv, guid, slot, was);
}
int takeCar(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t is) {  // the parked car's own item, the same way: only once its parts are off
    if (!takeReady()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who); Purse p;
    if (inv == 0 || inv == -1 || !is || !(guid[0] | guid[1]) || !guardedPurse(who, &p) || !p.query) return -1;
    return guardedTake(p.query, inv, guid, slot, is, true);
}
int stampCar(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t is, uint32_t number, uint32_t look, uint32_t version, uint32_t was[3]) {
    if (!takeReady()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who); if (inv == 0 || inv == -1) return -1;
    return guardedStamp(inv, guid, slot, is, number, look, version, was);
}
int placeCar(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t is, uint32_t prop, uint32_t all[40]) {  // prop 0: only reads
    if (!takeReady()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who); if (inv == 0 || inv == -1) return -1;
    return guardedPlace(inv, guid, slot, is, prop, all);
}
