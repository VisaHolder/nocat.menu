// Better Focus: leonida-senses (senses_core.cpp, pengvin_mod.cpp) of NoAnnoy-Game-Tweaks, ShaneMain, 2c440d7 (MIT).
// The Focus you explore with runs at full speed, without its 30 seconds, its grey or its silence, and sprinting doesn't end it.
// In a fight, while you drive and while you aim it stays the game's own slow motion. Aiming's own meter is Unlimited Focus's, not touched here.
bool g_better = false;

struct Code { uint32_t rva; uint8_t head[12]; };
constexpr Code kFindEffect = {0x28DFD70, {0x85, 0xC9, 0x74, 0x76, 0x44, 0x8B, 0x05, 0xAD, 0x63, 0x29, 0x08, 0x45}};  // (hash) -> its definition's holder
constexpr Code kMixStop = {0x14EA9B0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE}};     // (mix, 0)
constexpr Code kAbilities = {0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE9}};  // (CPed*) -> its abilities
constexpr Code kSpeed = {0xC4AB10, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20}};       // reads kSpeedAt
bool isCode(const Code& c) { uint8_t b[12]; return base() && peek(base() + c.rva, b, sizeof b) && !memcmp(b, c.head, sizeof b); }
bool betterReady() {
    static const bool k = [] {
        const bool ok = isCode(kFindEffect) && isCode(kMixStop) && isCode(kAbilities) && isCode(kSpeed);
        if (!ok) util::log("feel: Focus's code isn't what it should be: Better Focus stays off");
        return ok;
    }();
    return k;
}

constexpr uintptr_t kSpeedAt = 0x78, kFlagsAt = 0xA9, kLeftAt = 0xC4;      // of an ability: 0 or a time scale of ours; bit 2: on; seconds left
constexpr uintptr_t kKind[2] = {0x62F8CA0, 0x62F94E0};                     // its vtable: 0 aiming's Focus, 1 exploring's and driving's

// ---- the three places in the game that end it, slow your feet and silence the music ----
alignas(16) uint8_t g_nothing[0x200];         // an ability that isn't on, with nobody in it
std::atomic<bool> g_keep{false}, g_run{false}, g_music{false};
std::atomic<int> g_kept{0}, g_unhushed{0};
constexpr uintptr_t kReasons = 0x2804C1E;     // where the game looks for a reason to end it, sprinting among them. Your own press ends it elsewhere

// Exploring's Focus comes with a sound that fades the music out. On the game's sound thread.
void hush() {
    const uintptr_t sound = get<uintptr_t>(base() + 0xAAC19D0 + 16);
    if (!sound || get<uintptr_t>(sound) != base() + 0x61DDE60) return;
    const uintptr_t mix = get<uintptr_t>(sound + 0x10);
    if (!mix || !put<uintptr_t>(sound + 0x10, 0)) return;
    NC_TRY { reinterpret_cast<uint64_t (*)(uintptr_t, uint64_t)>(base() + kMixStop.rva)(mix, 0); ++g_unhushed; } NC_EXCEPT(0) {}
}
}  // namespace

// Each stub keeps every register an argument can be in, asks ours, and goes on with the game's own code. c[0]: rcx, c[2]: who called.
extern "C" {
void* nocat_feel_end_go = nullptr;
void* nocat_feel_walk_go = nullptr;
void* nocat_feel_music_go = nullptr;
__attribute__((used)) void nocat_feel_end_ask(uint64_t* c) {
    if (g_keep.load(std::memory_order_relaxed) && c[2] == base() + kReasons) c[0] = reinterpret_cast<uintptr_t>(g_nothing), ++g_kept;
}
__attribute__((used)) void nocat_feel_walk_ask(uint64_t* c) { if (g_run.load(std::memory_order_relaxed)) c[0] = reinterpret_cast<uintptr_t>(g_nothing); }
__attribute__((used)) void nocat_feel_music_ask(uint64_t* c) {
    if (!g_music.load(std::memory_order_relaxed)) return;
    c[0] = 1;  // 0: Focus sounds, 1: it doesn't
    hush();
}
void nocat_feel_end();
void nocat_feel_walk();
void nocat_feel_music();
}
#define NOCAT_FEEL_STUB(name)                                                                                                   \
    asm(".text\n.p2align 4\n.globl " name "\n" name ":\n"                                                                       \
        "pushq %rbp\nmovq %rsp, %rbp\npushq %rcx\npushq %rdx\npushq %r8\npushq %r9\npushq %rax\npushq %r10\npushq %r11\n"       \
        "subq $136, %rsp\nandq $-16, %rsp\n"                                                                                    \
        "movups %xmm0, 32(%rsp)\nmovups %xmm1, 48(%rsp)\nmovups %xmm2, 64(%rsp)\nmovups %xmm3, 80(%rsp)\nmovups %xmm4, 96(%rsp)\nmovups %xmm5, 112(%rsp)\n" \
        "leaq -8(%rbp), %rcx\ncall " name "_ask\n"                                                                              \
        "movups 32(%rsp), %xmm0\nmovups 48(%rsp), %xmm1\nmovups 64(%rsp), %xmm2\nmovups 80(%rsp), %xmm3\nmovups 96(%rsp), %xmm4\nmovups 112(%rsp), %xmm5\n" \
        "movq -8(%rbp), %rcx\nmovq -16(%rbp), %rdx\nmovq -24(%rbp), %r8\nmovq -32(%rbp), %r9\nmovq -40(%rbp), %rax\nmovq -48(%rbp), %r10\nmovq -56(%rbp), %r11\n" \
        "movq %rbp, %rsp\npopq %rbp\njmpq *" name "_go(%rip)\n")
NOCAT_FEEL_STUB("nocat_feel_end");
NOCAT_FEEL_STUB("nocat_feel_walk");
NOCAT_FEEL_STUB("nocat_feel_music");
#undef NOCAT_FEEL_STUB

namespace {
int g_hookEnd = 0, g_hookWalk = 0, g_hookMusic = 0;
bool g_hooksAsked = false;
bool endAsked() {  // the call that ends at kReasons is "call [rax+80h]", and there an exploring Focus has the function below
    static const uint8_t call[] = {0xFF, 0x90, 0x80, 0x00, 0x00, 0x00};
    uint8_t now[sizeof call] = {};
    return peek(base() + kReasons - sizeof call, now, sizeof now) && !memcmp(now, call, sizeof call) && get<uintptr_t>(base() + kKind[1] + 0x80) == base() + 0x27FB790;
}
void hooksIn() {
    if (g_hooksAsked || !hooks().hook || !hooks().unhook) return;
    g_hooksAsked = true;
    static const uint8_t end[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20}, walk[] = {0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x81, 0x08, 0x01, 0x00, 0x00},
                         music[] = {0xE8, 0xDE, 0x00, 0x00, 0x00};
    const auto in = [](uint32_t rva, void (*stub)(), void** go, const uint8_t* head, int n) {
        return hooks().hook(g_module, reinterpret_cast<void*>(base() + rva), reinterpret_cast<void*>(stub), go, head, n);
    };
    if (endAsked()) g_hookEnd = in(0x27FB790, &nocat_feel_end, &nocat_feel_end_go, end, sizeof end);
    g_hookWalk = in(0x27FD3E0, &nocat_feel_walk, &nocat_feel_walk_go, walk, sizeof walk);
    g_hookMusic = in(0x35B6ED, &nocat_feel_music, &nocat_feel_music_go, music, sizeof music);
    if (g_hookEnd <= 0) util::log("feel: Focus's end isn't ours (%d): sprinting ends it, as usual", g_hookEnd);
    if (g_hookWalk <= 0) util::log("feel: Focus's walking speed isn't ours (%d): no running in it, as usual", g_hookWalk);
    if (g_hookMusic <= 0) util::log("feel: Focus's silence isn't ours (%d): no music in it, as usual", g_hookMusic);
}
void hooksOut() {
    g_keep = g_run = g_music = false;
    if (!hooks().unhook) return;
    for (int* h : {&g_hookEnd, &g_hookWalk, &g_hookMusic}) { if (*h > 0) hooks().unhook(*h); *h = 0; }
    g_hooksAsked = false;
}

// ---- Focus itself ----
struct Focus {
    Ped ped;
    uintptr_t ability[2] = {};
    bool active[2] = {}, driving = false, fight = false, there = false, cutscene = false, grey = false;
    double poll = 0, fought = -9, sprint = -9, aim = -9;
    float limit = 0;
} g_f;
bool stillIs(int s) { return g_f.ability[s] && get<uintptr_t>(g_f.ability[s]) == base() + kKind[s]; }

// The screen effect of exploring's Focus: seven layers, two of them its grey, each led by curves. Without grey those lead nowhere.
int grey(bool wanted) {
    constexpr uint32_t kEffect = 0x0CCBB65B;
    uintptr_t holder = 0;
    NC_TRY { holder = reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + kFindEffect.rva)(kEffect); } NC_EXCEPT(0) { return 0; }
    const uintptr_t def = holder ? get<uintptr_t>(holder) : 0;
    if (!def || get<uint32_t>(def) != kEffect || get<uint32_t>(def + 0x28) != 7) return 0;
    const uintptr_t layers = get<uintptr_t>(def + 0x30), curves = get<uintptr_t>(def + 0x120);
    const uint32_t most = get<uint32_t>(def + 0x118);
    if (!layers || !curves || most > 32 || get<uint32_t>(layers + 2 * 0x38 + 8) != 1 || get<uint32_t>(layers + 3 * 0x38 + 8) != 2) return 0;
    const float want = wanted ? 1.f : 0.f;
    int n = 0;
    for (uint32_t i = 0; i < most; ++i) {
        const uintptr_t c = curves + i * 0x80;
        const uint32_t layer = get<uint32_t>(c + 0x68);
        if (layer != 2 && layer != 3) continue;
        float to = -1.f;
        if (!peek(c + 0x24, &to, 4) || (to != 0.f && to != 1.f)) continue;
        if (to != want) put(c + 0x24, want);
        ++n;
    }
    return n;
}
void ownSpeed(const bool fast[2]) {  // 0 is the game's own speed. Anything but our 1 belongs to someone else
    for (int s = 0; s < 2; ++s) {
        if (!stillIs(s)) continue;
        const float want = fast[s] ? 1.f : 0.f;
        float v = 0;
        if (peek(g_f.ability[s] + kSpeedAt, &v, 4) && v != want && (v == 0.f || v == 1.f)) put(g_f.ability[s] + kSpeedAt, want);
    }
}
void slowAgain() {
    constexpr bool kNone2[2] = {false, false};
    ownSpeed(kNone2);
    g_f.ability[0] = g_f.ability[1] = 0;
    g_keep = false;
}
bool fighting(const Ped& me, double now) {
    bool fight = yes(PED::IS_PED_IN_COMBAT(me, Entity{}));
    for (const uint32_t filter : {0u, 1u << 29}) fight = fight || vh::invoke<int>(0x72FB8748ABF848D7ull, Entity(me), filter) > 0;  // COUNT_PEDS_IN_COMBAT_WITH_TARGET
    if (fight) g_f.fought = now;
    return now - g_f.fought < 3.0;
}
void focusPoll(double now, const Ped& me) {
    if (g_f.ped != me) { slowAgain(); g_f = Focus{}; g_f.ped = me; }
    g_f.there = !yes(ENTITY::IS_ENTITY_DEAD(me)) && !yes(CAM::IS_SCREEN_FADED_OUT()) && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    if (!g_f.there) return slowAgain();
    g_f.cutscene = cutscene();
    g_f.driving = inCar(me);
    g_f.fight = fighting(me, now);
    const uintptr_t ped = metaped::pedObject(me);
    uintptr_t all = 0;
    if (ped) { NC_TRY { all = reinterpret_cast<uintptr_t (*)(uintptr_t)>(base() + kAbilities.rva)(ped); } NC_EXCEPT(0) { all = 0; } }
    for (int s = 0; s < 2; ++s) {
        const uintptr_t a = all ? get<uintptr_t>(all + 0x70 + s * 8) : 0;
        g_f.ability[s] = a && get<uintptr_t>(a) == base() + kKind[s] ? a : 0;  // only the two kinds of Focus
    }
    if (grey(false) > 0) g_f.grey = true;
}
void focusOut() {
    slowAgain();
    if (g_f.grey) grey(true);
    hooksOut();
    g_f = Focus{};
}
void focusTick(double now, const Ped& me) {
    hooksIn();
    if (now >= g_f.poll || g_f.ped != me) { focusPoll(now, me); g_f.poll = now + 0.25; }
    g_run = g_music = g_f.there;
    if (!g_f.there) return;
    for (int s = 0; s < 2; ++s) g_f.active[s] = stillIs(s) && (get<uint8_t>(g_f.ability[s] + kFlagsAt) & 2);

    // What you hold. The game may act on it before this tick, so moving is enough to count as about to sprint.
    util::Pad pad{};
    const bool has = util::padState(&pad), typing = ui::textInputActive();
    const auto down = [&](int vk) { return !typing && ui::keyDown(vk); };
    const float lx = float(pad.lx) / 32767.f, ly = float(pad.ly) / 32767.f;
    const bool sprint = down(VK_SHIFT) || down('W') || down('A') || down('S') || down('D') || (has && (lx * lx + ly * ly > 0.1f || (pad.buttons & (0x1000 | 0x0040))));
    const bool aim = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) || (has && pad.leftTrigger > 51);
    const bool stop = down(VK_CAPITAL) || (has && (pad.buttons & 0x0080));  // the game's own buttons that end it
    if (g_f.active[1] && (sprint || yes(vh::invoke<BOOL>(0xD3F03E97A81BA832ull, Entity(me))))) g_f.sprint = now;
    g_keep = g_f.active[1] && now - g_f.sprint < 0.5 && !stop && !aim && !g_f.driving && !g_f.cutscene;

    // Speed. Aiming in it is the other Focus: slow, so it begins with its slow motion. That one can stay on once the gun is
    // lowered, so while it runs the button decides.
    if (aim) g_f.aim = now;
    const bool full = !g_f.fight && !g_f.driving, slowAim = !g_f.driving;
    const bool lowered = g_f.active[0] && now - g_f.aim > 0.15;
    const bool aiming = slowAim && ((g_f.active[0] && !lowered) || (g_f.active[1] && aim && yes(PLAYER::IS_PLAYER_FREE_AIMING(PLAYER::GET_PLAYER_INDEX()))));
    const bool fast[2] = {full && (!slowAim || (lowered && !aiming)), full && !aiming};
    ownSpeed(fast);

    // Its time: held where it was when it began, except where the slow motion stays.
    if (!stillIs(1)) return;
    const float left = get<float>(g_f.ability[1] + kLeftAt);
    if (!(left > 0 && left < 600)) return;
    if (!g_f.active[1] || left > g_f.limit) g_f.limit = std::max(g_f.limit, left);
    else if (full && left < g_f.limit) put(g_f.ability[1] + kLeftAt, g_f.limit);
}
