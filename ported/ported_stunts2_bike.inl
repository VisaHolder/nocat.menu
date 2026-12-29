// The sums of a wheelie that balances itself. From Vice Wheelie, Claus, cffb52f, MIT (licenses/ported/stunts2.txt): mod/wheelie.lua, WH.hold, WH.pulled, WH.autoRate,
// PC.AUTO and DRIVE. The stick held back keeps the front at one angle; the triggers only set the speed. Included by ported_drive.cpp; no game calls in here.
namespace selfw {
constexpr float kDeg = 3.14159265f / 180.f;
struct Gains { float p, d, i; };
// Held twice as firmly as by hand, but on long frames only as firmly as pushes that far apart can: past that the bike shakes (0.28 in the source; tried off-game from 20 frames a second).
inline Gains firm(float dt) { const float f = std::min(1.f, 0.45f / (15.f * std::max(dt, 1e-4f))); return {70.f * f * f, 15.f * f, 180.f * f * f}; }
// The angle asked for slows as it nears the one to hold, so the bike doesn't swing past it.
inline float rate(float goal, float target, float most) { return std::clamp(5.f * std::fabs(goal - target), 6.f * kDeg, most); }

// Is the front asked for? On a little gas after 0.2 s of the stick back, so a flick for a hop lifts nothing.
struct Pull {
    double since = 0;
    bool again = false;  // one was lost to a bump: it comes up again without the gas while the stick is still back
    bool asked(double now, float gas, float brake, float back) {
        if (back <= 0.f) again = false;
        if (back < 0.4f || (gas < 0.2f && !again) || brake > 0.3f) { since = 0; return false; }
        if (since <= 0) since = now;
        return gas > 0.8f || now - since >= 0.2;
    }
};

// The triggers' speed. With its nose up a bike has little drive left: where the engine falls short of what the gas asks for it is pushed on along its way, and
// where the brake falls short, back. What does as much by itself is left alone; with both triggers out it rolls as in the game.
struct Drive {
    bool live = false, on = true;
    float ref = 0, i = 0;
    float step(float dt, float v, float top, float gas, float brake) {  // m/s to add along the way it goes, this frame
        float want = 0;
        if (brake > 0.05f) want = -7.f * brake;
        else if (gas > 0.05f) want = std::clamp(0.1f * (top * gas - v), 0.f, 5.f);
        if (v < 1.5f || dt <= 0.f || want == 0.f) { live = false; return 0; }
        if (!live || on != (want > 0.f)) { live = true; on = want > 0.f; ref = v; i = 0; }
        ref += want * dt;
        ref = on ? std::clamp(ref, v, v + 1.f) : std::clamp(ref, v - 1.f, v);  // never behind a bike that gets there by itself
        const float least = on ? 0.f : -7.f, most = on ? 7.f : 0.f, e = ref - v;
        i = e == 0.f ? i * std::max(0.f, 1.f - 3.f * dt) : std::clamp(i + 6.f * e * dt, least, most);
        return std::clamp(std::clamp(4.f * e + i, least, most) * dt, -0.6f, 0.6f);
    }
};
}  // namespace selfw
