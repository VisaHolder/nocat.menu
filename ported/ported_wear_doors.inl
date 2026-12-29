// ======== Unlock Doors (unlock-doors, JamesCicada, e2bc5c4, MIT; what the natives and records mean: VISE, letilav0, cc9230f, MIT) ========
// The game knows every real door as a record with layers of flags; the highest layer that sets a flag wins. The layer meant for scripts gets "not locked,
// not barred, not frozen, not stuck" for the one door you stand at. Its old values come back when a mission starts and when this goes off.
// Doors that are only part of a building's model aren't in the list and get no prompt.
bool g_doors = false;
constexpr uint32_t kDoorGroups = 0x7C22880, kDoorData = 0x7C22888, kModels = 0x76D5C98;
constexpr uint32_t kDoorHeld = 0x1 | 0x400 | 0x100000 | 0x200000;  // locked, barred, frozen, stuck
constexpr uint32_t kDoorRecord = 0x130, kDoorMax = 8192;
constexpr uint64_t kDoorFlags = 0x395269F19E3F424Eull, kDoorSwing = 0x47ED6DBD9052004Aull, kDoorSet = 0xD86113579EC79365ull, kDoorRatio = 0x568293CB26F4DBBCull;
struct DoorLayer { bool have = false; uint32_t mask = 0, value = 0; };
struct DoorWas { DoorLayer layer[2]; bool gaveUp = false; };  // the script layers: 7 and 8
std::map<uint64_t, DoorWas> g_doorSaved;
struct Door { uint64_t id = 0; uintptr_t rec = 0; uint32_t object = kNobody; float x = 0, y = 0, z = 0; };  // the place: the middle of the door
std::vector<Door> g_doorsNear;
uintptr_t g_doorFirst = 0, g_doorKind = 0;
int g_doorsKnown = 0;
int g_doorPrompt = 0;
uint64_t g_doorAsked = 0;
struct DoorTry { Door d; float from = 0; int step = 0; double at = 0; } g_doorTry;

bool doorsReady() {
    if (!base()) return false;
    for (const uint64_t id : {kDoorFlags, kDoorSwing, kDoorSet, kDoorRatio}) if (!game::nativeOk(id)) return util::log("Unlock Doors: off, native 0x%016llX is missing", (unsigned long long)id), false;
    if (!hooks().prompt || !hooks().pressed || !hooks().shown || !hooks().drop) return util::log("Unlock Doors: off, this ViceHook has no prompts"), false;
    return true;
}
// The records are one array: found through any used place of the game's door table, then walked back to its start.
bool doorRecords() {
    if (g_doorFirst && get<uintptr_t>(g_doorFirst) == g_doorKind) return true;
    g_doorFirst = 0;
    static double s_next = 0;
    if (const double now = util::now(); now < s_next && now > s_next - 6) return false; else s_next = now + 5;
    const uint32_t groups = get<uint32_t>(base() + kDoorGroups);
    const uintptr_t data = get<uintptr_t>(base() + kDoorData);
    if (!groups || groups > 65536 || (groups & (groups - 1)) || !data) return false;
    for (uint32_t g = 0; g < std::min(groups, 256u); ++g) {
        uint8_t group[0x110];
        if (!peek(data + g * 0x110ull, group, sizeof group)) return false;
        for (int s = 0; s < 16; ++s) {
            uint64_t slot[2];
            memcpy(slot, group + 0x10 + s * 16, 16);
            if (group[s] >= 0x80 || (slot[0] & 0x7F) != group[s] || get<uint64_t>(slot[1] + 0x10) != slot[0]) continue;
            uintptr_t first = slot[1];
            const uintptr_t kind = get<uintptr_t>(first);
            if (!kind) continue;
            for (uint32_t i = 0; i < kDoorMax && get<uintptr_t>(first - kDoorRecord) == kind; ++i) first -= kDoorRecord;
            g_doorFirst = first;
            g_doorKind = kind;
            return true;
        }
    }
    return false;
}
struct DoorRaw { uint64_t id; uintptr_t rec; uint32_t object, flags; };
int doorWalk(DoorRaw* out, int cap) {  // plain reads in one go; the end of the array is where the kind stops
    volatile int n = 0;
    NC_TRY {
        int missed = 0;
        for (uint32_t i = 0; i < kDoorMax && missed < 13 && n < cap; ++i) {
            const uintptr_t r = g_doorFirst + uintptr_t(i) * kDoorRecord;
            if (*reinterpret_cast<const uintptr_t*>(r) != g_doorKind) { ++missed; continue; }
            missed = 0;
            const uint64_t id = *reinterpret_cast<const uint64_t*>(r + 0x10);
            if (!id) continue;
            out[n] = {id, r, *reinterpret_cast<const uint32_t*>(r + 0x2C), *reinterpret_cast<const uint32_t*>(r + 0x34)};
            n = n + 1;
        }
    } NC_EXCEPT(0) {}
    return n;
}
const std::vector<DoorRaw>& doorsAll() {
    static std::vector<DoorRaw> s_all;
    s_all.resize(kDoorMax);
    s_all.resize(base() && doorRecords() ? size_t(doorWalk(s_all.data(), int(kDoorMax))) : 0);
    g_doorsKnown = int(s_all.size());
    return s_all;
}
// An object's own place is the door's hinge; its model says how wide it is, so the middle can be told.
Vector3 doorMiddle(uintptr_t object, const Vector3& hinge) {
    float right[2], ahead[2], lo[3], hi[3];
    const uintptr_t info = get<uintptr_t>(object + 0x20), list = get<uintptr_t>(base() + kModels);
    if (!info || !list || !peek(object + 0x40, right, 8) || !peek(object + 0x50, ahead, 8)) return hinge;
    const uintptr_t model = get<uintptr_t>(list + uintptr_t(get<uint32_t>(info + 0x5C) & 0x3FFFFF) * get<uint32_t>(base() + kModels + 8));
    if (!model || !peek(model + 0x30, lo, 12) || !peek(model + 0x40, hi, 12)) return hinge;
    const float side = (lo[0] + hi[0]) / 2, front = (lo[1] + hi[1]) / 2;
    if (!(std::fabs(side) < 12.f && std::fabs(front) < 12.f)) return hinge;
    return game::vec(hinge.x + right[0] * side + ahead[0] * front, hinge.y + right[1] * side + ahead[1] * front, hinge.z);
}
void doorsLook(const Vector3& at, bool any) {  // locked doors within 30 m that are there now
    g_doorsNear.clear();
    Pool p;
    if (!poolAt(kObjects, &p)) return;
    for (const DoorRaw& r : doorsAll()) {
        const uint32_t slot = r.object & kNobody;
        if (r.object == kNobody || slot >= p.cap || (!any && !(r.flags & kDoorHeld))) continue;
        const uintptr_t object = p.store + uintptr_t(slot) * p.stride;
        Packed place;
        if (!peek(object + 0x70, &place, sizeof place)) continue;
        const Vector3 hinge = unpack(place);
        if (!(game::dist(hinge, at) <= 30.f)) continue;
        const auto was = g_doorSaved.find(r.id);
        if (!any && was != g_doorSaved.end() && was->second.gaveUp) continue;
        const Vector3 m = doorMiddle(object, hinge);
        g_doorsNear.push_back({r.id, r.rec, r.object, m.x, m.y, m.z});
    }
}
uint32_t doorHeld(const Door& d) { return get<uint64_t>(d.rec + 0x10) == d.id ? get<uint32_t>(d.rec + 0x34) & kDoorHeld : 0; }
bool doorThere(const Door& d) {  // the object is still the one its record names
    Pool p;
    if (!poolAt(kObjects, &p) || (d.object & kNobody) >= p.cap) return false;
    const uint32_t f = get<uint32_t>(p.flags + uintptr_t(d.object & kNobody) * 4);
    return (f & 0x07FE0000u) == (d.object & 0xFFFE0000u) && (f & p.mask) == p.mask;
}
void doorAsk(uint64_t id, int layer, uint32_t mask, uint32_t value, uint32_t clear) { vh::invoke<void>(kDoorFlags, id, layer == 1 ? TRUE : FALSE, int(mask), int(value), int(clear)); }
bool doorUnlock(const Door& d) {
    DoorWas& mine = g_doorSaved[d.id];
    for (int layer = 0; layer < 2; ++layer) {
        uint32_t now[2];
        if (get<uint64_t>(d.rec + 0x10) != d.id || !peek(d.rec + 0x40 + (7 + layer) * 8, now, 8)) return false;
        const uint32_t mask = now[0] & kDoorHeld, value = now[1] & kDoorHeld;
        if (!mine.layer[layer].have || mask != kDoorHeld || value) mine.layer[layer] = {true, mask, value};  // not ours: the game's own
        doorAsk(d.id, layer, kDoorHeld, 0, 0);
        if (!doorHeld(d)) return true;
    }
    return false;
}
void doorNoPrompt() {
    if (g_doorPrompt) hooks().drop(g_doorPrompt);
    g_doorPrompt = 0;
    g_doorAsked = 0;
}
void doorsBack() {
    doorNoPrompt();
    g_doorTry.step = 0;
    g_doorsNear.clear();
    if (g_doorSaved.empty()) return;
    if (game::nativeOk(kDoorFlags))
        for (const DoorRaw& r : doorsAll()) {
            const auto was = g_doorSaved.find(r.id);
            if (was == g_doorSaved.end()) continue;
            for (int layer = 0; layer < 2; ++layer)
                if (const DoorLayer& l = was->second.layer[layer]; l.have) doorAsk(r.id, layer, l.mask, l.value, kDoorHeld & ~l.mask);
        }
    g_doorSaved.clear();
}
float doorOpen(uint64_t id) { return std::fabs(vh::invoke<float>(kDoorRatio, id)); }
void doorUse(const Door& d, double now) {
    if (!doorUnlock(d)) {
        g_doorSaved[d.id].gaveUp = true;
        util::notify("The game keeps this door locked");
        return;
    }
    g_doorTry = {d, doorOpen(d.id), 1, now + 1};
    vh::invoke<void>(kDoorSwing, d.id, 1.0f, FALSE);
}
void doorFollow(double now) {  // a second after each try: did it move?
    DoorTry& t = g_doorTry;
    if (!t.step || now < t.at) return;
    const float open = doorOpen(t.d.id);
    if (std::fabs(open - t.from) > 0.05f || open > 0.9f) { t.step = 0; return; }
    if (t.step == 1) {
        t.step = 2;
        t.at = now + 1;
        vh::invoke<void>(kDoorSet, t.d.id, 1.0f, TRUE, 6);
        return;
    }
    t.step = 0;
    util::notify("It's unlocked, but something else holds it shut");
}
void doorsTick(double now, const Ped& me, bool there) {
    static double s_look = 0, s_mission = 0, s_retry = 0;
    static bool s_busy = false, s_checked = false;
    if (!g_doors) { if (g_doorPrompt || !g_doorSaved.empty()) doorsBack(); return; }
    if (!s_checked) {  // switched on by Remember Options
        s_checked = true;
        if (!doorsReady()) { g_doors = false; return; }
    }
    if (!there) return doorNoPrompt();
    if (now >= s_mission || now < s_mission - 5) {
        s_mission = now + 1;
        s_busy = weatherfix::missionNow() == 1;
        if (s_busy) doorsBack();
    }
    if (s_busy || inCar(me) || cutscene() || ui::isOpen() || ui::textInputActive() || yes(ENTITY::IS_ENTITY_DEAD(me))) { doorNoPrompt(); if (!s_busy) doorFollow(now); return; }
    const Vector3 at = game::coords(me);
    if (now >= s_look || now < s_look - 5) { s_look = now + 0.5; doorsLook(at, false); }
    const Door* best = nullptr;
    float bestD = 0;
    for (const Door& d : g_doorsNear) {
        const float far_ = game::dist(game::vec(d.x, d.y, d.z), at);
        if (far_ > (d.id == g_doorAsked ? 3.0f : 2.5f) || (best && far_ >= bestD) || !doorHeld(d)) continue;
        best = &d;
        bestD = far_;
    }
    if (g_doorPrompt && (!best || best->id != g_doorAsked || !hooks().shown(g_doorPrompt))) doorNoPrompt();
    if (best && !g_doorPrompt && (now >= s_retry || now < s_retry - 5)) {
        s_retry = now + 1;
        if (doorThere(*best)) {
            // Y on a controller, as the source has it; an older ViceHook only knows A
            g_doorPrompt = hooks().promptFor ? hooks().promptFor("Unlock Door", util::joaat("INPUT_CONTEXT_Y")) : 0;
            if (!g_doorPrompt) g_doorPrompt = hooks().prompt("Unlock Door");
            g_doorAsked = g_doorPrompt ? best->id : 0;
        }
    }
    if (g_doorPrompt && best && hooks().pressed(g_doorPrompt)) {
        const Door d = *best;
        doorNoPrompt();
        doorUse(d, now);
    }
    doorFollow(now);
}
