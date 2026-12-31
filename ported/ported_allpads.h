// Every controller, for pads.cpp, util.cpp and ui.cpp (in src/): which pad it is, and one press from a pad that is there twice.
// No game and no Windows in here.
#pragma once
#include <cstdint>
#include <cstdlib>

namespace nocat::allpads {

// ---- which pads: USB vendor and product numbers (facts; sources: licenses/ported/allpads.txt) ----
enum Make : uint8_t { kNone, kPs4, kPs4Other, kPs5, kPs5Other, kSwitch, kSwitchOther, kSwitchWired, kJoyLeft, kJoyRight, kNintendoNamed };
struct Known { uint16_t vid, pid; Make make; };
constexpr Known kKnown[] = {
    // Sony
    {0x054C, 0x05C4, kPs4}, {0x054C, 0x09CC, kPs4}, {0x054C, 0x0BA0, kPs4}, {0x054C, 0x05C5, kPs4Other}, {0x054C, 0x0CE6, kPs5}, {0x054C, 0x0DF2, kPs5}, {0x054C, 0x0E5F, kPs5Other},
    // made for the PS4: they send the DualShock 4's report
    {0x0738, 0x8250, kPs4Other}, {0x0738, 0x8384, kPs4Other}, {0x0738, 0x8480, kPs4Other}, {0x0738, 0x8481, kPs4Other}, {0x044F, 0xD00E, kPs4Other},
    {0x0C12, 0x0E10, kPs4Other}, {0x0C12, 0x0E13, kPs4Other}, {0x0C12, 0x0E15, kPs4Other}, {0x0C12, 0x0E20, kPs4Other}, {0x0C12, 0x0EF6, kPs4Other}, {0x0C12, 0x1CF6, kPs4Other},
    {0x0C12, 0x1E10, kPs4Other}, {0x0C12, 0x2E18, kPs4Other}, {0x0E6F, 0x0203, kPs4Other}, {0x0E6F, 0x0207, kPs4Other}, {0x0E6F, 0x020A, kPs4Other},
    {0x0F0D, 0x0055, kPs4Other}, {0x0F0D, 0x005E, kPs4Other}, {0x0F0D, 0x0066, kPs4Other}, {0x0F0D, 0x0084, kPs4Other}, {0x0F0D, 0x0087, kPs4Other}, {0x0F0D, 0x008A, kPs4Other},
    {0x0F0D, 0x00EE, kPs4Other}, {0x0F0D, 0x011C, kPs4Other}, {0x0F0D, 0x0123, kPs4Other}, {0x0F0D, 0x0162, kPs4Other}, {0x11C0, 0x4001, kPs4Other},
    {0x146B, 0x0D01, kPs4Other}, {0x146B, 0x0D02, kPs4Other}, {0x146B, 0x0D06, kPs4Other}, {0x146B, 0x0D08, kPs4Other}, {0x146B, 0x0D09, kPs4Other}, {0x146B, 0x0D10, kPs4Other},
    {0x146B, 0x0D13, kPs4Other}, {0x146B, 0x1103, kPs4Other}, {0x1532, 0x0401, kPs4Other}, {0x1532, 0x1000, kPs4Other}, {0x1532, 0x1004, kPs4Other}, {0x1532, 0x1007, kPs4Other},
    {0x1532, 0x1008, kPs4Other}, {0x1532, 0x1009, kPs4Other}, {0x1532, 0x100A, kPs4Other}, {0x1532, 0x1100, kPs4Other}, {0x20D6, 0x792A, kPs4Other}, {0x2C22, 0x2000, kPs4Other},
    {0x2C22, 0x2300, kPs4Other}, {0x2C22, 0x2500, kPs4Other}, {0x3285, 0x0D16, kPs4Other}, {0x3285, 0x0D17, kPs4Other}, {0x7545, 0x0104, kPs4Other}, {0x9886, 0x0025, kPs4Other},
    // made for the PS5: the DualSense's report as far as we read it
    {0x0E6F, 0x0209, kPs5Other}, {0x0F0D, 0x0163, kPs5Other}, {0x0F0D, 0x0184, kPs5Other}, {0x1532, 0x100B, kPs5Other}, {0x1532, 0x100C, kPs5Other}, {0x1532, 0x1012, kPs5Other},
    {0x1532, 0x1024, kPs5Other}, {0x1532, 0x1026, kPs5Other}, {0x3285, 0x0D18, kPs5Other}, {0x3285, 0x0D19, kPs5Other}, {0x358A, 0x0104, kPs5Other}, {0x358A, 0x0304, kPs5Other},
    // Nintendo, and pads that send what the Switch Pro sends (8BitDo pads in Switch mode say they are one)
    {0x057E, 0x2009, kSwitch}, {0x057E, 0x2006, kJoyLeft}, {0x057E, 0x2007, kJoyRight}, {0x0F0D, 0x00F6, kSwitchOther}, {0x0E6F, 0x0186, kSwitchOther}, {0x0E6F, 0x018C, kSwitchOther},
    {0x33DD, 0x0018, kSwitchOther},
    // with a cable, made for the Switch: a short report of their own
    {0x0F0D, 0x00C1, kSwitchWired}, {0x0F0D, 0x0092, kSwitchWired}, {0x0F0D, 0x00AA, kSwitchWired}, {0x0E6F, 0x0180, kSwitchWired}, {0x0E6F, 0x0181, kSwitchWired},
    {0x0E6F, 0x0184, kSwitchWired}, {0x0E6F, 0x0185, kSwitchWired}, {0x0E6F, 0x0187, kSwitchWired}, {0x0E6F, 0x0188, kSwitchWired}, {0x0E6F, 0x018B, kSwitchWired},
    {0x20D6, 0xA711, kSwitchWired}, {0x20D6, 0xA712, kSwitchWired}, {0x20D6, 0xA713, kSwitchWired}, {0x20D6, 0xA714, kSwitchWired}, {0x20D6, 0xA715, kSwitchWired},
    {0x20D6, 0xA716, kSwitchWired}, {0x20D6, 0xA718, kSwitchWired},
    // only their buttons' names are known here: the Switch 2's pads say nothing over plain HID until they are switched on by a program
    {0x057E, 0x2066, kNintendoNamed}, {0x057E, 0x2067, kNintendoNamed}, {0x057E, 0x2068, kNintendoNamed}, {0x057E, 0x2069, kNintendoNamed}, {0x057E, 0x200E, kNintendoNamed},
    {0x057E, 0x2008, kNintendoNamed}, {0x0E6F, 0x0193, kNintendoNamed}, {0x0E6F, 0x0196, kNintendoNamed}, {0x0E6F, 0x0197, kNintendoNamed}, {0x0E6F, 0x0198, kNintendoNamed},
    {0x33DD, 0x0021, kNintendoNamed},
};
constexpr Make makeOf(uint16_t vid, uint16_t pid) {
    for (const Known& k : kKnown)
        if (k.vid == vid && k.pid == pid) return k.make;
    return kNone;
}

// The wired Switch pads' report, its number first (0): two bytes of buttons, the d-pad, four sticks of one byte. By position, as every pad here:
// the bottom button is A. False: not one of theirs.
struct Wired { uint16_t buttons = 0; uint8_t lt = 0, rt = 0, sticks[4] = {128, 128, 128, 128}, hat = 8; };
inline bool wired(const uint8_t* b, unsigned long n, Wired* out) {
    if (n < 8 || b[0] != 0) return false;
    static const struct { uint8_t at, bit; uint16_t x; } kMap[] = {{1, 1, 0x4000}, {1, 2, 0x1000}, {1, 4, 0x2000}, {1, 8, 0x8000}, {1, 16, 0x0100}, {1, 32, 0x0200},
                                                                    {2, 1, 0x0020}, {2, 2, 0x0010}, {2, 4, 0x0040}, {2, 8, 0x0080}};
    *out = Wired{};
    for (const auto& m : kMap) if (b[m.at] & m.bit) out->buttons = uint16_t(out->buttons | m.x);
    out->lt = b[1] & 64 ? 255 : 0, out->rt = b[1] & 128 ? 255 : 0;
    out->hat = b[3] & 15;
    for (int i = 0; i < 4; ++i) out->sticks[i] = b[4 + i];
    return true;
}
// Half a Joy-Con pair in its full report: what the other half would send is taken out, so the two add up to one pad. Lying on its side (the
// short report) it is no pad for two hands: left out.
inline bool half(uint8_t* b, unsigned long n, bool left) {
    if (n < 12 || (b[0] != 0x30 && b[0] != 0x21 && b[0] != 0x31)) return false;
    if (left) b[3] = 0, b[4] &= 0x01 | 0x08, b[9] = 0x00, b[10] = 0x08, b[11] = 0x80;   // no right side; its stick in the middle (2048, 2048)
    else b[5] = 0, b[4] &= 0x02 | 0x04, b[6] = 0x00, b[7] = 0x08, b[8] = 0x80;
    return true;
}

// ---- the same pad twice ----
// Steam Input, DS4Windows and the launcher show a PlayStation or Switch pad as an Xbox pad too, while we read it ourselves. Then only the shown one
// counts: it has the changes the player made there, and with both, a pad whose A and B are swapped on the way pressed Select and Back at once.
// Two pads that are really there both count.
struct Pads {
    uint16_t shown = 0, own = 0;             // buttons, triggers as 0x400 and 0x800: the ones shown as Xbox pads, and the ones we read ourselves
    bool shownThere = false, ownThere = false;
    int ownFamily = -1;                      // 1 PlayStation, 2 Nintendo: of the pad of ours that is pressed, else of the one that is there; -1 unknown
    int shownFamily = 0;                     // what a pad that only shows itself is called: 0, or that of a pad we know by its number only
};
struct Took { uint16_t own = 0; bool useOwn = true; int family = -1; };  // family -1: as it was

class Twice {
    enum Mode { kUnknown, kSame, kTwo };
    static constexpr uint64_t kPair = 90, kTap = 40;  // ms between the two, and how long a press that was let go meanwhile is given afterwards
    Mode mode_ = kUnknown;
    uint16_t shownWas_ = 0, ownWas_ = 0, ownNew_ = 0, shownNew_ = 0, tap_ = 0;
    uint64_t ownAt_ = 0, shownAt_ = 0, tapUntil_ = 0;
    bool ownOpen_ = false, shownOpen_ = false, swapped_ = false;
    int against_ = 0, family_ = -1;
    bool pressed_ = false;
    static uint16_t swap(uint16_t b) { return uint16_t((b & 0x0FFF) | (b & 0x1000) << 1 | (b & 0x2000) >> 1 | (b & 0x4000) << 1 | (b & 0x8000) >> 1); }

    void pair(const Pads& p) {
        const uint16_t face = ownNew_ & 0xF000;
        if (face && (face & (face - 1)) == 0) swapped_ = shownNew_ == swap(ownNew_) && shownNew_ != ownNew_;
        ownOpen_ = shownOpen_ = false;
        if (mode_ == kTwo && ++against_ < 2) return;  // two people can press at once
        mode_ = kSame, against_ = 0;
        family_ = p.ownFamily == 2 && swapped_ ? 0 : p.ownFamily;  // A is where the pad says A: the names as the shown pad has them
    }

public:
    bool same() const { return mode_ == kSame; }
    bool swapped() const { return mode_ == kSame && swapped_; }

    Took step(const Pads& p, uint64_t now) {
        if (!p.shownThere || !p.ownThere) mode_ = kUnknown, against_ = 0, ownOpen_ = false, swapped_ = false;
        const uint16_t ownFresh = p.own & ~ownWas_, shownFresh = p.shown & ~shownWas_;
        ownWas_ = p.own, shownWas_ = p.shown;
        if (ownFresh || shownFresh) pressed_ = true;
        if (ownFresh) {
            ownNew_ = ownFresh, ownAt_ = now, ownOpen_ = p.shownThere;
            if (mode_ != kSame || !swapped_ || p.ownFamily != 2) family_ = p.ownFamily;
        }
        if (shownFresh) shownNew_ = shownFresh, shownAt_ = now, shownOpen_ = true;
        if (ownOpen_ && shownOpen_ && (ownAt_ > shownAt_ ? ownAt_ - shownAt_ : shownAt_ - ownAt_) <= kPair) pair(p);
        if (ownOpen_ && now - ownAt_ > kPair) {  // ours alone
            ownOpen_ = false;
            if (mode_ == kUnknown) {
                mode_ = kTwo;
                if (!(p.own & ownNew_)) tap_ = ownNew_, tapUntil_ = now + kTap;  // it waited for this and was let go meanwhile
            } else if (mode_ == kSame && ++against_ >= 3) mode_ = kTwo, against_ = 0;  // a button that is taken off in Steam doesn't show up either
        }
        if (shownOpen_ && now - shownAt_ > kPair) shownOpen_ = false, family_ = p.shownFamily;  // the shown one alone: another pad
        if (!pressed_) family_ = p.ownThere ? p.ownFamily : p.shownFamily;  // nothing pressed yet: the pad that is there

        Took t;
        t.useOwn = mode_ != kSame;
        const bool wait = mode_ == kUnknown && p.shownThere;  // the first press with both there tells which it is
        t.own = t.useOwn && !wait ? p.own : 0;
        if (now < tapUntil_) t.own |= tap_;
        t.family = family_;
        return t;
    }
};

// ---- the pad or the keyboard: which is in the hands ----
// Not every key is somebody at the keyboard: Alt and Windows, the volume and media keys, Print Screen, and codes no keyboard sends (a program's own).
constexpr bool handKey(int vk) { return vk != 0x12 && vk != 0x2C && !(vk >= 0x5B && vk <= 0x5D) && vk != 0xA4 && vk != 0xA5 && !(vk >= 0xA6 && vk <= 0xB7) && vk < 0xE8; }
static_assert(handKey('E') && handKey(0x20) && !handKey(0xFC) && !handKey(0xAF));
// A new press of any button or trigger, or a stick that is pushed, is the pad at once. A pad that lies there is not: a stick that rests off its middle, or
// trembles there, has to move away from where it rests. A mouse button is the keyboard and mouse (keys are told by the menu's own key handler).
class Hands {
    static constexpr int kOut = 14000, kFrom = 10000, kStill = 3000;  // of 32767: how far out, how far from its rest, what counts as the same place
    static constexpr uint64_t kRest = 500, kGone = 700, kSame = 200;  // ms
    struct Axis { int rest = 0, about = 0; uint64_t since = 0; bool out = false; } axis_[4];
    uint16_t was_ = 0;
    uint64_t seen_ = 0, padAt_ = 0;
    bool there_ = false, mouse_ = false, click_ = false;

public:
    // 1: the pad now, -1: the keyboard now, 0: as it was. Buttons as in Pads; sticks: left x, y, right x, y.
    int step(bool there, uint16_t buttons, const int (&sticks)[4], bool mouse, uint64_t now) {
        if (mouse && !mouse_) click_ = true;
        if (!mouse) click_ = false;
        mouse_ = mouse;
        if (!there) {
            if (there_ && now - seen_ > kGone) { there_ = false; return -1; }  // unplugged; a moment without it is none
            return click_ ? click_ = false, -1 : 0;
        }
        seen_ = now;
        if (!there_) {  // as it comes is how it rests
            there_ = true;
            was_ = buttons;
            for (int i = 0; i < 4; ++i) axis_[i] = Axis{sticks[i], sticks[i], now, false};
            return buttons ? padAt_ = now, 1 : 0;
        }
        bool pad = (buttons & ~was_) != 0;
        was_ = buttons;
        for (int i = 0; i < 4; ++i) {
            Axis& a = axis_[i];
            const int v = sticks[i];
            if (std::abs(v - a.about) > kStill) a.about = v, a.since = now;
            else if (now - a.since > kRest) a.rest = a.about;
            if (std::abs(v) < std::abs(a.rest)) a.rest = v;  // let go after it was held
            const bool out = std::abs(v) > kOut && std::abs(v - a.rest) > kFrom;
            pad = pad || (out && !a.out);
            a.out = out;
        }
        if (pad) { padAt_ = now; return 1; }
        if (!click_ || buttons || now - padAt_ <= kSame) return 0;  // Steam can make a click of a button too
        click_ = false;
        return -1;
    }
};
}  // namespace nocat::allpads
