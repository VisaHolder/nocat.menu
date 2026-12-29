// Feel the Bass: the car radio in the hands. radio-haptics by davehornik, 172eb0e (MIT), radio_haptics.c and dsp.h, from C.
// The game mixes every station into a channel named "Radio" and hands each channel, 187.5 times a second, to an output step. What a
// DualSense feels is a channel too, "PadHaptics"; the launcher picks it up in front of that step and sends it to the pad. The bass of
// the first is added to the second. Only the step's one call is turned (0x4E59702): the launcher's hook on the step runs after ours.
// PadHaptics falls asleep after a second of silence; then the block is put into it, handed over from here, and taken out again.
// On the game's mixer thread: no locks, no memory asked for, no waiting, no log.
constexpr uint32_t kStepAt = 0x4E596FF, kStep = 0x4E59960, kMixer = 0xA924088, kRadioId = 0xAA36936, kPadId = 0xAA36944, kRadioObj = 0xAB5CDF8, kRadioVt = 0x61DA110;
constexpr uint8_t kStepIs[] = {0x48, 0x89, 0xF1, 0xE8, 0x59, 0x02, 0x00, 0x00, 0x80, 0xBE, 0x06, 0x08, 0x00, 0x00, 0x01};
constexpr uint8_t kStepStart[] = {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00};  // the step as the game has it: nobody listens
constexpr uint32_t kNameRadio = 0x6E24E5B7, kNamePad = 0xEDE2735A;
constexpr int kFrame = 256;
constexpr float kRate = 48000.f;

struct BassSet { float strength, punch, low, high, duck; };
struct Bass { float hp, lp1, lp2, fast, slow, gate, ducked; };
float bassCoef(float seconds) { return 1.f - expf(-1.f / (seconds * kRate)); }
const float kFastUp = bassCoef(0.003f), kFastDown = bassCoef(0.070f), kSlowUp = bassCoef(0.030f), kSlowDown = bassCoef(4.f), kGate = bassCoef(0.040f);  // out here: made when the menu loads, not on the mixer
void bassBlock(Bass* d, const BassSet* s, const float* in, float* out, bool on) {  // one block of the radio into one for the pad
    constexpr float kPeak = 0.25f, kCeil = 0.60f, kQuiet = 0.0006f;
    const float kl = 1.f - expf(-6.2831853f * s->high / kRate), kh = 1.f - expf(-6.2831853f * s->low / kRate);
    const float fa = kFastUp, fr = kFastDown, sa = kSlowUp, sr = kSlowDown, g = kGate;
    for (int i = 0; i < kFrame; ++i) {
        float x = in[i];
        if (!(x > -8.f && x < 8.f)) x = 0;  // NaN too
        d->lp1 += kl * (x - d->lp1);
        d->lp2 += kl * (d->lp1 - d->lp2);
        d->hp += kh * (d->lp2 - d->hp);
        const float b = d->lp2 - d->hp, a = fabsf(b);
        d->fast += (a > d->fast ? fa : fr) * (a - d->fast);
        d->slow += (d->fast > d->slow ? sa : sr) * (d->fast - d->slow);
        d->gate += g * ((on ? 1.f : 0.f) - d->gate);
        float y = 0;
        if (d->slow > kQuiet) y = kCeil * tanhf(b / d->slow * powf(std::min(1.f, d->fast / d->slow), s->punch) * kPeak * s->strength * d->gate / kCeil);
        out[i] = y;
    }
    if (d->fast < 1e-12f) d->fast = 0;
    if (d->slow < 1e-12f) d->slow = 0;
}
void bassMix(Bass* d, const BassSet* s, const float* block, float* l, float* r) {  // steps back while the game itself shakes the pad
    float p = 0;
    for (int i = 0; i < kFrame; ++i) {
        const float a = fabsf(l[i]), b = fabsf(r[i]);
        if (a > p && a < 100) p = a;
        if (b > p && b < 100) p = b;
    }
    const float q = p / 0.05f, want = s->duck * (q * q / (1 + q * q)), from = d->ducked;
    d->ducked += (want > from ? 0.7f : 0.02f) * (want - from);
    for (int i = 0; i < kFrame; ++i) {
        const float k = 1.f - (from + (d->ducked - from) * float(i + 1) / kFrame);
        l[i] += block[i] * k;
        if (r != l) r[i] += block[i] * k;
    }
}

bool g_bass = false;
int g_bassStrength = 100;
BassSet g_bassSet[2] = {{1.f, 1.f, 30.f, 110.f, 0.8f}, {1.f, 1.f, 30.f, 110.f, 0.8f}};  // written by the tick, taken by the mixer when the number has changed
std::atomic<uint32_t> g_bassSetAt{0}, g_bassBlocks{0}, g_bassMixed{0}, g_bassWoken{0}, g_bassPeak{0}, g_bassOther{0};
std::atomic<int> g_bassInside{0};
std::atomic<bool> g_bassOn{false};
// The mixer thread's own.
Bass g_dsp = {};
float g_bassBlock[kFrame], g_keepL[kFrame], g_keepR[kFrame];
bool g_bassHave = false;
uint32_t g_bassTick = 0;
DWORD g_mixer = 0;

using Step = uintptr_t (*)(uintptr_t);
template <class T> T rd(uintptr_t p) { return *reinterpret_cast<const volatile T*>(p); }
uintptr_t channelOf(uintptr_t man, uint32_t idAt, uint32_t name) {
    const uint32_t id = rd<uint16_t>(base() + idAt);
    const uintptr_t all = rd<uintptr_t>(man + 0x18);
    if (!all || id >= rd<uint32_t>(man + 0x14)) return 0;
    const uintptr_t c = all + uintptr_t(id) * 0x820;
    return rd<uint32_t>(c + 0x810) == name ? c : 0;
}
bool buffersOf(uintptr_t c, float** l, float** r) {
    const uint32_t n = rd<uint32_t>(c + 0x7D0);
    *l = rd<float*>(c + 0x670);
    *r = n >= 2 ? rd<float*>(c + 0x678) : *l;
    return n >= 1 && n <= 16 && *l && *r;
}
const BassSet* bassSet() { return &g_bassSet[g_bassSetAt.load(std::memory_order_acquire) & 1]; }
void radioBlock(uintptr_t man, uintptr_t radio, Step next) {
    float *l, *r;
    const uint32_t tick = rd<uint32_t>(man + 0x1548);
    if (g_bassHave && tick - g_bassTick <= 2) {  // the last block was not taken: PadHaptics sleeps
        const uintptr_t pad = channelOf(man, kPadId, kNamePad);
        if (pad && buffersOf(pad, &l, &r)) {
            memcpy(g_keepL, l, sizeof g_keepL);
            memcpy(g_keepR, r, sizeof g_keepR);
            memset(l, 0, sizeof g_keepL);
            memset(r, 0, sizeof g_keepR);
            bassMix(&g_dsp, bassSet(), g_bassBlock, l, r);
            next(pad);
            memcpy(l, g_keepL, sizeof g_keepL);
            memcpy(r, g_keepR, sizeof g_keepR);
            ++g_bassWoken;
        }
    }
    g_bassHave = false;
    if (!buffersOf(radio, &l, &r)) return;
    bassBlock(&g_dsp, bassSet(), l, g_bassBlock, g_bassOn);
    ++g_bassBlocks;
    float p = 0;
    for (const float v : g_bassBlock) p = std::max(p, fabsf(v));
    if (uint32_t(p * 10000) > g_bassPeak) g_bassPeak = uint32_t(p * 10000);
    g_bassHave = p > 0.0005f;
    g_bassTick = tick;
}
uintptr_t onStep(uintptr_t c) {
    ++g_bassInside;
    const Step next = reinterpret_cast<Step>(base() + kStep);
    const uintptr_t man = rd<uintptr_t>(base() + kMixer);
    if (man && c) {
        const uint32_t name = rd<uint32_t>(c + 0x810);
        if (name == kNameRadio || name == kNamePad) {
            const DWORD me = GetCurrentThreadId();
            if (!g_mixer) g_mixer = me;
            if (me != g_mixer) ++g_bassOther;  // not one thread after all: keep out of it
            else if (name == kNameRadio) { if (c == channelOf(man, kRadioId, kNameRadio)) radioBlock(man, c, next); }
            else if (g_bassHave && c == channelOf(man, kPadId, kNamePad)) {
                float *l, *r;
                if (rd<uint32_t>(man + 0x1548) - g_bassTick <= 2 && buffersOf(c, &l, &r)) { bassMix(&g_dsp, bassSet(), g_bassBlock, l, r); ++g_bassMixed; }
                g_bassHave = false;
            }
        }
    }
    const uintptr_t v = next(c);
    --g_bassInside;
    return v;
}
Call g_bassCall = {0x4E59702, kStep, kStepIs, kStepAt, int(sizeof kStepIs), reinterpret_cast<void*>(&onStep), nullptr, false};

// Does the launcher send PadHaptics to the pad? 0 yes, 1 it's switched off there, 2 nobody picks it up. The launcher puts its jump at the
// start of the step also with the haptics off (LARP_DS_HAPTICS=0, its setting "DualSense haptics"), so both are asked.
int launcherSends() {
    if (GetModuleHandleW(L"dualsense-ps5.dll") || GetModuleHandleW(L"dualsense_ps5.dll")) return 0;
    char v[16] = "";
    const DWORD n = GetEnvironmentVariableA("LARP_DS_HAPTICS", v, sizeof v);
    if (n && n < sizeof v) {
        const std::string s = util::lower(util::trim(v));
        if (s == "0" || s == "off" || s == "false" || s == "no") return 1;
    }
    return codeIs(kStep, kStepStart, sizeof kStepStart) ? 2 : 0;
}
bool radioPlays() {  // in a vehicle with its radio on, as the game keeps it
    const uintptr_t r = get<uintptr_t>(base() + kRadioObj);
    return r && get<uintptr_t>(r) == base() + kRadioVt && get<uintptr_t>(r + 0xF90) && get<uint8_t>(r + 0x1000) == 1;
}
void bassPicked() {  // said when you switch it on, never by itself
    if (!g_bass) return;
    const int sends = launcherSends();
    if (sends == 1) util::notify("DualSense haptics are off in your launcher. Turn them on there and restart to feel the bass");
    else if (sends == 2) util::notify("Your launcher doesn't send this to the controller, so you won't feel it");
    else if (!ui::usingPad() || util::padFamily() != 1) util::notify("Only a PS5 controller can play the bass");
}
void bassOut() { g_bassOn = false; callOut(g_bassCall); }
void bassTick(double now) {
    static double s_look = 0, s_offAt = -1;
    static int s_strength = 100;
    if (!g_bass) {
        if (!g_bassCall.in) return;
        if (g_bassOn.exchange(false) || s_offAt < 0) s_offAt = now;  // it fades out first
        if (now - s_offAt > 0.3) { bassOut(); s_offAt = -1; }
        return;
    }
    s_offAt = -1;
    if (!g_bassCall.in) {
        g_dsp = Bass{};
        g_bassHave = false;
        g_mixer = 0;
        if (!callIn(g_bassCall)) { g_bass = false; util::notify("Feel the Bass doesn't work in this game version"); return; }
        util::log("padhud: bass on, the launcher %s", std::initializer_list<const char*>{"sends it", "has it switched off", "doesn't pick it up"}.begin()[launcherSends()]);
    }
    if (s_strength != g_bassStrength) {
        s_strength = g_bassStrength;
        const uint32_t at = g_bassSetAt + 1;
        g_bassSet[at & 1] = g_bassSet[(at + 1) & 1];
        g_bassSet[at & 1].strength = float(g_bassStrength) / 100.f;
        g_bassSetAt.store(at, std::memory_order_release);
    }
    if (now >= s_look || now < s_look - 1) { s_look = now + 0.1; g_bassOn = radioPlays(); }
}
