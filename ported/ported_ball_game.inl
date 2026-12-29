// Rolling Ball, every call into the game: GTAmari's mod/game.lua and the sound maker tools/make-sounds.lua, StackOwOFlow, a68d692 (MIT).
Vector3 out(const V& v) { return game::vec(float(v.x), float(v.y), float(v.z)); }
V in(const Vector3& v) { return {v.x, v.y, v.z}; }
enum Kind { kPed = 1, kCar = 2, kThing = 3 };

bool exists(const Entity& e) { return e.valid() && game::exists(e); }
V posOf(const Entity& e) { return in(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }
V rotOf(const Entity& e) { return in(ENTITY::GET_ENTITY_ROTATION(e, 2)); }
void move(const Entity& e, const V& p) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, out(p), FALSE, FALSE, FALSE, 0.f); }
void turn(const Entity& e, const V& r) { ENTITY::SET_ENTITY_ROTATION(e, out(r), 2, TRUE); }
void solid(const Entity& e, bool on) { ENTITY::SET_ENTITY_COLLISION(e, on, on, FALSE); }
void see(const Entity& e, bool on) { ENTITY::SET_ENTITY_VISIBLE(e, on); }
void show(const Entity& e, bool on) { see(e, on); solid(e, on); }
void freeze(const Entity& e, bool on) { ENTITY::FREEZE_ENTITY_POSITION(e, on); }
bool visible(const Entity& e) { return yes(ENTITY::IS_ENTITY_VISIBLE(e)); }
bool onIt(const Entity& e, const Entity& ball) { return yes(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(e, ball)); }
bool attached(const Entity& e) { return yes(ENTITY::IS_ENTITY_ATTACHED(e)); }
void detach(const Entity& e, bool awake) { if (attached(e)) ENTITY::DETACH_ENTITY(e, awake, TRUE); }  // awake: it falls from there. Else it stays, as a sign on its post must
bool attach(const Entity& e, const Entity& to, const V& off, const V& rot) {  // false: a few things the game can't
    NC_TRY { ENTITY::ATTACH_ENTITY_TO_ENTITY(e, to, 0, out(off), out(rot), FALSE, FALSE, FALSE, FALSE, 2); } NC_EXCEPT(0) { return false; }
    return attached(e);
}
void drop(Entity e) {  // only what this made. Hidden and off the ball first: a piece deleted while it was attached stayed on the screen
    if (!exists(e)) return;
    see(e, false);
    detach(e, true);
    gone(e);
}
// The game's own things are told apart by a number that lasts for one frame. So they are pinned, and held() gives the right one in any later frame.
int pinOf(const Entity& e) { return ENTITY::_PIN_MAP_ENTITY(e); }
Entity held(const Entity& e, int pin) { if (pin > 0) { const Entity now = ENTITY::_GET_PINNED_MAP_ENTITY(pin); if (exists(now)) return now; } return e; }
void letGo(int pin) { if (pin > 0) ENTITY::_UNPIN_MAP_ENTITY(pin); }
bool sameThing(const Entity& a, const Entity& b) { return a == b || (exists(a) && exists(b) && game::modelOf(a) == game::modelOf(b) && dist(posOf(a), posOf(b)) < 0.01); }
void rouse(const Ped& p) { TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, TRUE); detach(p, true); }  // out of the scene they sit, lean or smoke in: it would hold them there

// The box of a thing in its own frame. People all have one size: their model's has room for their arms.
const D* boxOf(const Entity& e, Kind kind, uint64_t* model) {
    static const D kPerson{{-0.3, -0.25, -1.0}, {0.3, 0.25, 0.85}};
    static std::unordered_map<uint64_t, std::pair<bool, D>> known;
    static std::unordered_map<uint64_t, bool> human;
    const uint64_t key = *model = game::modelOf(e);
    if (!key) return nullptr;
    if (kind == kPed) {
        const auto h = human.find(key);
        if (h == human.end() ? (human[key] = yes(PED::IS_PED_HUMAN(e))) : h->second) return &kPerson;
    }
    auto i = known.find(key);
    if (i == known.end()) {
        alignas(16) float lo[4] = {}, hi[4] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));  // GET_MODEL_DIMENSIONS, the whole key
        const D d{{lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}};
        i = known.emplace(key, std::make_pair(sane(d), d)).first;
    }
    return i->second.first ? &i->second.second : nullptr;
}

// What is within a distance, one kind after the other and a bit each frame.
struct Sweep { bool on = false; int set = 0, i = 0, n = 0; Kind kind = kPed; };
Sweep sweep(const V& at, double radius, Kind kind) {
    Sweep s;
    s.on = true;
    s.kind = kind;
    s.set = ITEMSET::CREATE_ITEMSET(TRUE);
    ENTITY::_GET_ENTITIES_NEAR_POINT(out(at), float(radius), s.set, int(kind));
    s.n = ITEMSET::GET_ITEMSET_SIZE(s.set);
    return s;
}
bool next(Sweep* s, Entity* e) {  // false: at the end
    if (s->i >= s->n) return false;
    const int item = ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(s->i++, s->set);
    *e = s->kind == kPed ? MISC::_GET_PED_FROM_INDEXED_ITEM(item) : s->kind == kCar ? MISC::_GET_VEHICLE_FROM_INDEXED_ITEM(item) : MISC::_GET_OBJECT_FROM_INDEXED_ITEM(item);
    return true;
}
void swept(Sweep* s) { if (s->on) ITEMSET::DESTROY_ITEMSET(s->set); *s = Sweep{}; }

// The first thing between two points.
constexpr int kWorld = 1, kCars = 2, kThings = 16;
struct Struck { V point, normal; Entity e; };
bool ray(const V& from, const V& to, int flags, const Entity& me, Struck* s) {
    const int id = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(out(from), out(to), flags, me, 7);
    if (id <= 0) return false;
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, id, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    Vector3 p, n;
    memcpy(&p, end, sizeof p);
    memcpy(&n, normal, sizeof n);
    s->point = in(p);
    s->normal = in(n);
    s->e = Entity{};
    s->e.a = ent[0];
    s->e.b = ent[1];
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
bool water(const V& at, double* top) {
    alignas(16) float h[4] = {};
    if (!yes(WATER::GET_WATER_HEIGHT(out(at), reinterpret_cast<Any>(h))) || !std::isfinite(h[0])) return false;
    *top = h[0];
    return true;
}

// The game keeps a table of what scripts made (400 places) and one of the numbers scripts know things by (1,850), and ends itself when one runs out.
constexpr uint64_t kPlaces = 0x07BC4FD8, kHandles = 0x098F84A0;
bool tableOf(uint64_t rva, uint32_t least, uint32_t most, uint32_t* all, uint32_t* used) {
    uint64_t at = 0;
    uint32_t t[5] = {};
    if (!city::base() || !city::peek(city::base() + rva, &at, 8) || !city::peek(at, t, sizeof t)) return false;
    *all = t[3];
    *used = t[4];
    return *all >= least && *all <= most && *used <= *all;
}
int g_made = 0;  // copies of ours that are there
bool room(int n, int spare) {
    uint32_t all = 0, used = 0;
    if (!tableOf(kPlaces, 100, 4000, &all, &used)) return g_made + n + spare <= 160;  // it can't be read: few enough either way
    return int(used) + n + spare <= int(all);
}
int handles() {
    static int s_left = 0;
    static double s_at = 0;
    const double now = util::now();
    if (s_left > 700 && now - s_at < 0.1) return s_left;
    uint32_t all = 0, used = 0;
    s_left = tableOf(kHandles, 500, 100000, &all, &used) ? int(all - used) : 1000;
    s_at = now;
    return s_left;
}

// Copies are made on the worker, as the game takes some frames for each: the ball rolls on meanwhile.
struct Copy { int id = 0; bool done = false; Entity e; double since = 0; };
std::vector<Copy> g_copies;
uint32_t g_epoch = 0;  // goes up with every start and stop
int askCopy(uint64_t key, const V& at) {  // 0: not now
    static int s_id = 0;
    if (jobs::queued() >= 6) return 0;
    const int id = ++s_id;
    const uint32_t epoch = g_epoch;
    if (!jobs::post("Rolling Ball", [id, epoch, key, at] {
            Copy* mine = nullptr;
            const auto find = [&]() -> Copy* { for (Copy& c : g_copies) if (c.id == id) return &c; return nullptr; };
            if (epoch != g_epoch || !find()) return;
            Object o;
            const bool made = spawnObject(key, out(at), &o) && o.valid() && game::exists(o);
            if (made) { freeze(o, true); solid(o, false); see(o, true); }
            mine = epoch == g_epoch ? find() : nullptr;
            if (!mine) { if (made) drop(o); return; }  // nobody waits for it any more
            mine->done = true;
            if (made) { mine->e = o; ++g_made; }
        })) return 0;
    g_copies.push_back({id, false, Entity{}, util::now()});
    return id;
}
int copyDone(int id, Entity* e) {  // 0 still on its way, 1 there it is, -1 the game refused
    for (size_t i = 0; i < g_copies.size(); ++i) {
        if (g_copies[i].id != id) continue;
        if (!g_copies[i].done && util::now() - g_copies[i].since < 5.0) return 0;
        *e = g_copies[i].e;
        g_copies.erase(g_copies.begin() + long(i));
        return exists(*e) ? 1 : -1;
    }
    return -1;
}
void dropCopy(const Entity& e) { if (e.valid()) { --g_made; drop(e); } }

// ---- the sounds: struck wooden bars, worked out here as the original's own script does. Nothing in them is anyone else's ----
bool g_sound = true;
namespace sounds {
constexpr int kRate = 22050;
struct Part { double at, len, from, to, loud; bool noise; };
void bar(std::vector<Part>* p, double at, double steps, double len, double loud) {  // its note, two overtones that aren't in tune with it, and the knock of the mallet
    const double f = 261.63 * std::pow(2.0, steps / 12);
    p->push_back({at, len, f, f, loud, false});
    p->push_back({at, len * 0.35, f * 3.93, f * 3.93, loud * 0.35, false});
    p->push_back({at, len * 0.15, f * 9.2, f * 9.2, loud * 0.12, false});
    p->push_back({at, 0.02, 0, 0, loud * 0.5, true});
}
std::vector<uint8_t> wav(const std::vector<Part>& parts, double volume) {
    double last = 0;
    for (const Part& p : parts) last = std::max(last, p.at + p.len);
    const size_t n = size_t(std::ceil(last * kRate));
    std::vector<double> mix(n, 0.0);
    uint64_t seed = 1;
    for (const Part& p : parts) {
        double phase = 0, low = 0;
        const int long_ = int(p.len * kRate);
        for (int i = 0; i < long_; ++i) {
            const double t = i / (p.len * kRate);
            double s;
            if (p.noise) { seed = (seed * 1103515245 + 12345) % 2147483648ull; low += 0.2 * (double(seed) / 1073741824.0 - 1 - low); s = low * 2; }
            else { phase += (p.from + (p.to - p.from) * t) / kRate; s = std::sin(2 * kPi * phase) + 0.25 * std::sin(4 * kPi * phase); }
            const size_t at = size_t(p.at * kRate) + size_t(i);
            if (at < n) mix[at] += s * std::min(1.0, i / (0.004 * kRate)) * (1 - t) * (1 - t) * p.loud;
        }
    }
    const uint32_t bytes = uint32_t(n * 2);
    std::vector<uint8_t> f(44 + bytes);
    const auto u32 = [&](size_t at, uint32_t v) { memcpy(&f[at], &v, 4); };
    const auto u16 = [&](size_t at, uint16_t v) { memcpy(&f[at], &v, 2); };
    memcpy(&f[0], "RIFF", 4); u32(4, 36 + bytes); memcpy(&f[8], "WAVEfmt ", 8); u32(16, 16); u16(20, 1); u16(22, 1);
    u32(24, kRate); u32(28, kRate * 2); u16(32, 2); u16(34, 16); memcpy(&f[36], "data", 4); u32(40, bytes);
    for (size_t i = 0; i < n; ++i) { const int16_t v = int16_t(std::clamp(mix[i] * volume, -1.0, 1.0) * 32767); memcpy(&f[44 + i * 2], &v, 2); }
    return f;
}
enum What { kPop = 0, kThud = 6, kCrash = 12, kGoal, kOver, kAll };
std::vector<uint8_t> make(int what) {
    static const int kScale[] = {0, 3, 5, 7, 10, 12};  // a scale without wrong notes
    std::vector<Part> p;
    if (what < kThud) { bar(&p, 0, kScale[what] + 7, 0.28, 0.5); return wav(p, 0.35); }
    if (what < kCrash) { bar(&p, 0, kScale[what - kThud] - 12, 0.4, 0.3); p.push_back({0, 0.3, 110, 42, 0.42, false}); p.push_back({0.02, 0.22, 0, 0, 0.3, true}); return wav(p, 0.5); }
    if (what == kCrash) { p = {{0, 0.5, 0, 0, 0.5, true}, {0, 0.35, 140, 45, 0.5, false}, {0.05, 0.3, 330, 190, 0.2, false}, {0.2, 0.35, 260, 130, 0.2, false}}; return wav(p, 0.6); }
    if (what == kGoal) for (const auto& b : {std::array<double, 4>{0, 5, 0.3, 0.35}, {0.1, 12, 0.3, 0.35}, {0.2, 10, 0.3, 0.35}, {0.3, 15, 0.3, 0.35}, {0.48, 17, 1.1, 0.28}, {0.48, 5, 1.1, 0.22}, {0.5, 12, 1.1, 0.2}}) bar(&p, b[0], b[1], b[2], b[3]);
    else for (const auto& b : {std::array<double, 4>{0, 7, 0.4, 0.35}, {0.28, 3, 0.4, 0.35}, {0.56, 1, 0.4, 0.35}, {0.9, -5, 1.2, 0.4}, {0.9, -12, 1.2, 0.3}}) bar(&p, b[0], b[1], b[2], b[3]);
    return wav(p, 0.6);
}
std::vector<uint8_t> g_waves[kAll];
bool g_playing = false;
double g_keep = 0;  // a goal's tune isn't cut off by the next thing that sticks
void play(int what) {
    static double s_last = -10;
    static int s_note = 0;
    const double now = util::now();
    if (!g_sound) return;
    if (what == kPop || what == kThud) {  // one after the other: each a note higher
        s_note = now - s_last <= 0.7 ? std::min(s_note + 1, 5) : 0;
        if (now - s_last < 0.05) return;
        s_last = now;
        what += s_note;
        if (now < g_keep) return;
    } else if (what != kCrash) g_keep = now + 1.0;
    else if (now < g_keep) return;
    std::vector<uint8_t>& w = g_waves[what];
    if (w.empty()) w = make(what);
    g_playing = PlaySoundA(reinterpret_cast<const char*>(w.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT) != 0;
}
void quiet() { if (g_playing) PlaySoundA(nullptr, nullptr, 0); g_playing = false; }  // before the plugin goes: it plays from our memory
}  // namespace sounds
