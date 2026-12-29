// The chase camera's rule: ViceUnleashed plugin/chasefx.h, Claus, 8ae93ce, MIT (licenses/ported/stance.txt). Taken over as it is. Included inside a namespace.
namespace chasefx {

// main.lua's numbers, as built. The mod says its own with every word (the menu's, the Developer page's).
struct Settings {
    float swing = 0.9f;                     // cam_swing: how much of the slide the view follows
    float lag = 5.f;                        // cam_lag: the spring's stiffness, 1/s
    float easeAim = 8.f;                    // HAND.EASE_AIM, 1/s
    float dead = 0.13962634f;               // HAND.DEAD: the view rests until its aim is this far off (8 degrees)
    float deadIn = 0.8f;                    // HAND.DEAD_IN: seconds to catch up again
    float deadStill = 0.7f;                 // HAND.DEAD_STILL: seconds the car must be calm before the view rests
    float deadQuiet = 0.04363323f;          // HAND.DEAD_QUIET (2.5 degrees)
    float deadTurn = 0.13962634f;           // HAND.DEAD_TURN (8 degrees a second)
    float deadSlide = 0.10471976f;          // HAND.DEAD_SLIDE (6 degrees)
    float deadStraight = 0.01745329f;       // HAND.DEAD_STRAIGHT (1 degree)
    float deadOff = 0.01745329f;            // HAND.DEAD_OFF (1 degree)
    float farthest = 2.0943951f;            // HAND.FAR: never further behind the aim than this (120 degrees)
};

constexpr float kPi = 3.14159265f, kTurn = 6.2831853f;
inline float wrap(float a) { return std::remainder(a, kTurn); }

// A look: an angle on top of where the rule looks from (0: none, a quarter turn: to a side, half a turn: behind),
// swung round to on every drawn frame and back again, by a spring that is critically damped and solved exactly: it
// starts and ends softly, a long frame can't make it overshoot, and a look let go of half way turns back from where
// it has got to.
class Look {
public:
    float at() const { return at_; }
    void set(float to) { at_ = std::isfinite(to) ? wrap(to) : 0.f, v_ = 0; }
    // TO: the look asked for. SECONDS: about how long the swing takes (to within a twentieth of it; 0: at once, a
    // cut). DT: the frame's length. LEAN: which way round to go when the look is straight across from where the
    // view is and nothing else says (its sign; 0 or more: counter-clockwise).
    float step(float to, float seconds, float dt, float lean = 0) {
        if (!std::isfinite(to)) to = 0;
        if (!(seconds >= 0.02f)) return set(to), at_;
        if (!(dt > 0) || !(dt < 1)) return at_;
        // The short way round. Straight across (behind from ahead, one side from the other) there is none: back
        // the way the look came then, on with a swing that is under way, or by the lean.
        float d = wrap(to - at_);
        if (std::fabs(d) > kPi - 0.05f) {
            const float way = std::fabs(at_) > 0.05f ? -at_ : (std::fabs(v_) > 0.01f ? v_ : lean);
            if ((way >= 0) != (d >= 0)) d += way >= 0 ? kTurn : -kTurn;
        }
        const float k = 4.744f / seconds, x = -d, decay = std::exp(-k * dt), c = v_ + k * x;
        const float left = (x + c * dt) * decay;
        v_ = (v_ - k * c * dt) * decay;
        if (std::fabs(left) < 2e-4f && std::fabs(v_) < 2e-3f) at_ += d, v_ = 0;  // there
        else at_ += d + left;
        if (at_ > kPi + 1e-3f) at_ -= kTurn;
        else if (at_ < -kPi - 1e-3f) at_ += kTurn;
        return at_;
    }

private:
    float at_ = 0, v_ = 0;
};

class Rule {
public:
    // Starts at rest, looking along AIM. TVX, TVY: the car's travel (metres a second in the world), when it is known
    // (KNOWN); otherwise it is taken from the car's next two places.
    void start(float aim, bool known = false, float tvx = 0, float tvy = 0) {
        *this = Rule();
        begun_ = true;
        holdAt_ = holdRef_ = eased_ = y_ = wrap(aim);
        if (known && std::isfinite(tvx) && std::isfinite(tvy)) travel_ = true, tvx_ = tvx, tvy_ = tvy;
    }
    bool begun() const { return begun_; }
    void reset() { *this = Rule(); }
    float yaw() const { return y_; }
    float turning() const { return v_; }

    // The view's direction for this frame. NOSE: where the car's nose points. MX, MY: how far the car moved since the
    // frame before, metres. DT: how long that took.
    float step(float nose, float mx, float my, float dt, const Settings& s) {
        if (!(dt > 0) || !(dt < 1) || !std::isfinite(nose)) return begun_ ? y_ : (std::isfinite(nose) ? nose : 0.f);
        // The car's travel, a twentieth of a second behind (main.lua's S.tvx, S.tvy). A move further than the car
        // could have gone in a quarter of a second (it was put somewhere else) is no travel: left as it was. Two
        // such frames on end are travel after all (a car faster than the travel known so far), taken as it is.
        const float moved = std::hypot(mx, my), tv0 = std::hypot(tvx_, tvy_);
        const bool odd = travel_ && !(moved < (tv0 + 5.f) * 0.25f);
        if (std::isfinite(moved) && moved < 200.f * dt && (!odd || oddBefore_)) {
            const float vx = mx / dt, vy = my / dt;
            if (!travel_ || odd) {
                tvx_ = vx, tvy_ = vy, travel_ = true;
            } else {
                const float a = std::min(1.f, dt * 20.f);
                tvx_ += (vx - tvx_) * a, tvy_ += (vy - tvy_) * a;
            }
            oddBefore_ = false;
        } else {
            oddBefore_ = odd;
        }
        // how fast the nose turns (S.noseRate)
        if (nosed_) {
            const float rate = std::clamp(wrap(nose - noseWas_) / dt, -6.f, 6.f);
            noseRate_ += (rate - noseRate_) * std::min(1.f, dt * 10.f);
        }
        noseWas_ = nose, nosed_ = true;

        // swingTarget: behind where the car goes. All of the swing from 43 km/h, none under 14; all of it to 80
        // degrees of slide, none past 150 (a spin, backing up).
        const float tv = std::hypot(tvx_, tvy_);
        float aim = nose, slide = 0;
        if (tv >= 0.5f) {
            slide = wrap(std::atan2(tvy_, tvx_) - nose);
            float ws = std::clamp((tv - 4.f) / 8.f, 0.f, 1.f);
            ws = ws * ws * (3 - 2 * ws);
            const float wd = std::clamp((2.62f - std::fabs(slide)) / 1.22f, 0.f, 1.f);
            aim = wrap(nose + std::clamp(slide, -1.4f, 1.4f) * s.swing * ws * wd);
        }
        // HAND.dead: the view holds still while the car swivels, up to a dead point
        float to = held(aim, dt, std::fabs(slide) < s.deadSlide && std::fabs(noseRate_) < s.deadTurn, s);
        if (!begun_) {
            begun_ = true, eased_ = y_ = to, v_ = 0;
            return y_;
        }
        // the aim eased into the spring at drift speeds (an eighth of a second), not at a crawl
        eased_ = wrap(eased_ + wrap(to - eased_) * (1 - std::exp(-dt * s.easeAim)));
        float e = std::clamp((tv - 4.f) / 8.f, 0.f, 1.f);
        e = e * e * (3 - 2 * e);
        to = wrap(to + wrap(eased_ - to) * e);
        // the spring, critically damped and solved exactly: a long frame can't make it overshoot
        const float x = wrap(y_ - to), k = std::max(s.lag, 0.1f), decay = std::exp(-k * dt), c = v_ + k * x;
        y_ = wrap(to + (x + c * dt) * decay), v_ = (v_ - k * c * dt) * decay;
        const float behind = wrap(to - y_);
        if (std::fabs(behind) > s.farthest) y_ = wrap(to - std::copysign(s.farthest, behind));
        return y_;
    }

private:
    float held(float aim, float dt, bool settled, const Settings& s) {
        if (!begun_) holdAt_ = holdRef_ = aim, catching_ = false, holdStill_ = 0;
        if (!catching_) {
            const float off = wrap(aim - holdAt_);
            if (std::fabs(off) <= s.dead) {
                if (!settled || std::fabs(off) <= s.deadOff || std::fabs(wrap(aim - holdRef_)) > s.deadStraight) {
                    holdRef_ = aim, holdStill_ = 0;
                    return holdAt_;
                }
                holdStill_ += dt;
                if (holdStill_ < s.deadStill) return holdAt_;
            }
            catching_ = true, holdT_ = 0, holdOff_ = off, holdRef_ = aim, holdStill_ = 0;
        }
        holdT_ += dt;
        if (!settled || std::fabs(wrap(aim - holdRef_)) > s.deadQuiet) holdRef_ = aim, holdStill_ = 0;
        else holdStill_ += dt;
        const float u = std::clamp(holdT_ / std::max(s.deadIn, 0.01f), 0.f, 1.f);
        if (u >= 1 && holdStill_ >= s.deadStill) {
            holdAt_ = aim, catching_ = false;
            return aim;
        }
        return wrap(aim - holdOff_ * (1 - u * u * (3 - 2 * u)));
    }

    bool begun_ = false, travel_ = false, oddBefore_ = false, nosed_ = false, catching_ = false;
    float tvx_ = 0, tvy_ = 0, noseWas_ = 0, noseRate_ = 0;
    float holdAt_ = 0, holdRef_ = 0, holdStill_ = 0, holdT_ = 0, holdOff_ = 0;
    float eased_ = 0, y_ = 0, v_ = 0;
};

}  // namespace chasefx
