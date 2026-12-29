// Per-wheel surface grip: every tyre contact of the car you drive uses the ground you picked. Build 1.0.2.1 only.
// By Daniel210191 (Kerosene pull request #302, MIT). Its hook goes in through our own midhook here.
#include "kerosene.h"
#include "surface_grip.h"
#if defined(_WIN32) && defined(NOCAT_SEH) && !defined(KEROSENE_NO_VEHICLE_AUDIO)
#include "../nocat/midhook.h"
#include <atomic>
#include <cstring>

namespace surfaceGrip {
int mode = 0;
namespace {
constexpr uintptr_t site = 0x52995ba;
constexpr uintptr_t managerSlot = 0xa9b33c0;
uintptr_t image = 0;
std::atomic<uint64_t> request{0};
std::atomic<bool> attached{false}, stopping{false}, fault{false};
std::atomic<uint32_t> samples{0}, overrides{0}, rejected{0}, lastOther{0};
bool supported = false;

bool compatible() {
    // The lookup consumes the contact material. Only its per-call return
    // value is substituted before the game calculates the tyre coefficients.
    NC_TRY {
        return !std::memcmp((void*)(image+0x529954f), "\x48\x8b\x81\x60\x11\x00\x00\x48\x89\xce\x4c\x89\xc3\x48\x89\xd7\x8b\x88\x9c\x00\x00\x00",22)
            && !std::memcmp((void*)(image+0x52995a7), "\x48\x8b\x0d\x12\x9e\x71\x05\x48\x8b\x96\x28\x01\x00\x00\xe8\xd6\x4b\xef\xff",19)
            && !std::memcmp((void*)(image+site), "\xc5\xfa\x10\x57\x10\x4c\x8b\x8e\x78\x11\x00\x00\x48\x81\xc6\xe0\x0a\x00\x00\x48\x89\xc2\xc7\x44\x24\x20\x00\x00\x80\xbf\x48\x89\xf1\xe8\xd0\x9b\x1d\xfb",38)
            && !std::memcmp((void*)(image+0x518e1ad), "\x48\x8b\x81\xc0\x03\x00\x00\x3b\x91\xbc\x03\x00\x00\x73\x0a\x89\xd1\x48\x6b\xc9\x5c\x48\x01\xc8\xc3",25)
            && !std::memcmp((void*)(image+0x4731ce), "\x80\x7a\x58\x01\x8a\x42\x59\xc5\xf8\x28\xf2\x48\x89\xd6\x48\x89",16);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void contact(nocat::mid::Context& v) {
    const auto key = request.load(std::memory_order_acquire);
    if (!key || stopping || fault) return;
    const auto driver = ownerOf(key, GetTickCount());
    if (!driver) return;
    NC_TRY {
        const auto c = select(driver, v.rsi, readAt<uintptr_t>(image + managerSlot), v.rax, modeOf(key));
        if (!c.matched || !sameTarget(key,request.load())) return;
        if (!c.profile) { ++rejected; return; }
        ++samples;
        if (c.profile == v.rax) return;
        lastOther.store(c.source, std::memory_order_relaxed);
        ++overrides;
        v.rax = c.profile;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        request = 0;
    }
}

// nocat.menu: put in from the script thread when first asked for and left in, passing straight through, until the plugin is
// unloaded (midhook.h). Then the game's own bytes go back.
nocat::mid::Hook hook;
bool tried = false;
void install() {
    static uint64_t s_at = 0;
    static int s_failed = 0;
    if (!tried) {
        tried = true;
        if (compatible()) hook = nocat::mid::prepare(image + site, contact);
        if (!hook) { fault = true; return; }
    }
    if (GetTickCount64() < s_at) return;
    const int r = nocat::mid::waiting() ? nocat::mid::install() : 1;  // the sound's may have gone in with it
    if (r > 0) { attached = true; return; }
    if (++s_failed >= 5) fault = true;
    s_at = GetTickCount64() + 1000;
}
void shutdown() {
    request = 0;
    stopping = true;
    if (!hook) return;
    hook.reset();
    const int r = nocat::mid::restore();
    attached = false;
    util::log("Surface grip: the game's own code back (%d)", r);
}
} // namespace

void init(HMODULE) {
    if (getGameVersion()!=KEROSENE_GAME_BUILD || !getGameBase()) return;
    image = uintptr_t(getGameBase());
    supported = util::onPluginUnload(shutdown);
}
void cancel() {
    if (request.exchange(0)) {
        util::log("Surface grip: stopped. contacts=%u changed=%u rejected=%u", samples.load(), overrides.load(), rejected.load());
    }
}
void tick(const Vehicle& car) {
    if (!active(mode) || stopping) { if (request.load()) cancel(); return; }
    if (!supported || fault) {
        cancel();
        mode = 0;
        util::log("Surface grip: unsupported vehicle code or unavailable listener. Disabled.");
        util::notify("Surface Grip isn't available on this game version");
        return;
    }
    if (!car.valid() || !game::driverSeat() || game::vehicle()!=car ||
        STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT() ||
        noclip::active() || teleport::busy() || spooner::active() || vautodrive::active()) return cancel();
    const auto ecs = vmods::vehicleEcs(car);
    if (!ecs) return cancel();
    const auto now = GetTickCount();
    static uint32_t started=0, previous=0, diagnostic=0;
    const auto target=stamp(ecs,now,mode);
    if (!sameTarget(request.load(),target)) {
        cancel();
        samples=0; overrides=0; rejected=0; lastOther=0;
        started=now; previous=0; diagnostic=0;
        util::log("Surface grip: listening for driver wheel contacts (%s)",profiles[mode].label);
    }
    request.store(target,std::memory_order_release);
    if (!attached) install();
    const auto count = samples.load(), changed = overrides.load(), invalid = rejected.load();
    if (!previous && count) {
        previous = count;
        util::log("Surface grip: confirmed local tyre contact");
    }
    if (!(diagnostic&1) && changed) {
        diagnostic |= 1;
        util::log("Surface grip: first profile change %08X -> %08X",lastOther.load(),profiles[mode].hash);
    }
    if (!count && invalid>=8 && now-started>=500) {
        util::log("Surface grip: incompatible profile %s, restoring original",profiles[mode].label);
        mode=0;
        cancel();
        util::notify("Surface Grip can't use that ground here");
        return;
    }
    if (!(diagnostic&2) && attached && !count && now-started>4000) {
        diagnostic |= 2;
        util::log("Surface grip: no confirmed contact yet. Rejected=%u",invalid);
    }
}
} // namespace surfaceGrip
#endif
