// The skybase: room in the game's list of what scripts own (CScriptEntityExtension). Every prop, person and vehicle a script makes takes one place in it, the
// story's own too, and the game ends itself when it is full. Everything the skybase makes asks here first. Included by ported_skybase.cpp before the rest; it
// needs nothing of it. Build 1.0.2.1 only: elsewhere it can't be read, and then only the number of our own pieces is kept low.
//   scriptRoom()       how many more may be made: what is free less kPoolKeep, which stay for the game itself
//   scriptRoom(n)      true: n more can be made
//   poolSaid("when")   size and places in use into the log
constexpr int kPoolKeep = kFloats ? 60 : 100, kPoolBlind = 450;  // blind: this many of our own at most when the list can't be read
struct ScriptPool { int size = 0, used = 0; };
ScriptPool scriptPool() {  // 0 of 0: it can't be read
    constexpr uint64_t kAt = 0x7BC4FD8;
    ScriptPool r;
    if (uint32_t(getGameVersion()) != 1794606036u) return r;
    const uint64_t base = uint64_t(getGameBase());
    NC_TRY {
        const uint64_t p = base ? *reinterpret_cast<const volatile uint64_t*>(base + kAt) : 0;
        if (p < 0x10000 || p >= (1ull << 47) || (p & 7)) return r;
        const uint32_t size = *reinterpret_cast<const volatile uint32_t*>(p + 0x0C), used = *reinterpret_cast<const volatile uint32_t*>(p + 0x10);
        if (size >= 64 && size <= 65536 && used <= size) r.size = int(size), r.used = int(used);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
// Each of them also takes a place in the game's table of references for as long as it is there (pools.cpp); the last eighth of that is not ours.
int refsRoom() { const int n = nocatRefsRoom(8); return n < 0 ? 4096 : n; }
int scriptRoom() { const ScriptPool s = scriptPool(); return std::min(refsRoom(), s.size ? std::max(0, s.size - s.used - kPoolKeep) : kPoolBlind); }
bool scriptRoom(int more) { const ScriptPool s = scriptPool(); return refsRoom() >= more && (!s.size || s.size - s.used - kPoolKeep >= more); }
void poolSaid(const char* when) {
    const ScriptPool s = scriptPool();
    if (s.size) util::log("skybase: %s: %d of the game's %d places for things of scripts are in use", when, s.used, s.size);
    else util::log("skybase: %s: the game's list of things of scripts can't be read", when);
    int size;
    const int used = nocatRefs(&size);
    if (used >= 0) util::log("skybase: %s: %d of the game's %d references are in use", when, used, size);
    else util::log("skybase: %s: the game's table of references can't be read", when);
}
