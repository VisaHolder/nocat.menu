// The sums of the drag wheelie (Vice Drag, Claus, b350909, MIT: mod/drag.lua) and of the stunts in the air (Vice Unleashed, Claus, 5d09133, MIT:
// mod/stuntfly.lua). Licences: licenses/ported/stunts2.txt. No game calls in here, so the off-game test runs these very lines. Needs a V3 with x, y, z and v3().
constexpr float kPi = 3.14159265f, kDeg = kPi / 180.f, kG = 9.81f;
V3 sub(const V3& a, const V3& b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(const V3& a, const V3& b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
bool unit(V3& a) { const float l = std::sqrt(dot(a, a)); if (!(l > 1e-6f)) return false; a = v3(a.x / l, a.y / l, a.z / l); return true; }
float slide(float v, float goal, float most) { return v + std::clamp(goal - v, -most, most); }

struct Axes { V3 at, F, R, U; };          // where it is; ahead, right and up in the world
struct Turn { float p = 0, r = 0, y = 0; };  // turning about its own axes, rad/s: nose up, right side down, nose left
bool axesOf(const V3& at, const V3& ahead, const V3& above, Axes* o) {
    V3 f = sub(ahead, at), u = sub(above, at);
    if (!unit(f) || !unit(u)) return false;
    V3 r = cross(f, u);
    if (!unit(r)) return false;
    *o = Axes{at, f, r, cross(r, f)};
    return true;
}
Turn turned(const Axes& a, const Axes& b, float dt) {
    const auto part = [dt](float x) { return std::asin(std::clamp(x / 2, -1.f, 1.f)) / dt; };
    return {part(dot(b.F, a.U) - dot(b.U, a.F)), part(dot(b.U, a.R) - dot(b.R, a.U)), part(dot(b.R, a.F) - dot(b.F, a.R))};
}

// ======== drag wheelies ========
// Who has the pedals. Gas and the foot brake together, standing, is the drag wheelie's; with the handbrake in it they are Launch Control's (it wants the
// handbrake and no foot brake, so the two can never both be on). Letting the brake go starts it.
struct Pedals {
    double since = 0;
    bool armed = false;
    void clear() { since = 0; armed = false; }
    bool go(double now, float gas, float brake, bool hand, float speed) {  // true once: off
        if (hand) { clear(); return false; }
        if (armed && gas >= 0.5f) {
            if (brake < 0.2f || (speed > 2.f && brake < 0.5f)) { clear(); return true; }  // (a strong car creeps while a trigger is let go slowly)
            if (speed > 5.f) clear();
            return false;
        }
        if (gas <= 0.8f || brake <= 0.5f || speed > 2.f) { clear(); return false; }
        if (since <= 0) since = now;
        else if (now - since >= 0.4) armed = true;
        return false;
    }
};

struct CarNow { float dt = 0, speed = 0, pitch = 0, roll = 0; Turn w; bool air = false, all = true; float gas = 0, brake = 0, back = 0; };  // back: the stick, towards you +

// The front taken to an angle and held there, with a push that says how much each end is moved (m/s, up in front). The share that builds up is what gravity takes.
struct Nose {
    bool on = false;
    float i = 0, target = 0, was = 0, last = 0, bad = 0, rest = 0, more = 1;  // more: a car that doesn't come up is pushed harder
    void let() { on = false; }
    void begin(float pitch, float weight) { *this = Nose{true, weight, pitch, 0, 0, 0, rest}; }
    float to(const CarNow& c, float goal, float rate) {
        if (!on) begin(c.pitch, 0);
        const float dt = c.dt, f = std::min(1.f, 0.28f / (9.f * dt)), kp = 30.f * f * f, kd = 9.f * f, ki = 55.f * f * f;  // softer on very long frames
        target = slide(target, goal, rate * dt);
        const float lead = (std::fabs(c.pitch) > std::fabs(goal) ? 30.f : 12.f) * kDeg;
        target = std::clamp(target, c.pitch - lead, c.pitch + lead);
        const float e = target - c.pitch;
        const bool carried = std::fabs(c.pitch) > std::fabs(target) && std::fabs(e) > 10 * kDeg;
        i = std::clamp(i + ki * (carried ? 0.35f : 1.f) * e * dt, -16.f, 16.f);
        if (was * e < 0) i *= 0.95f;
        was = e;
        rest = std::max(0.f, rest - dt);
        if (rest > 0 || std::fabs(c.roll) > 30 * kDeg) return 0;
        const float alpha = std::clamp(kp * e - kd * c.w.p + i, -22.f, 22.f), most = std::clamp(26.f * dt, 0.1f, 0.8f), u = std::clamp(alpha * dt / 0.85f, -most, most);
        const bool wrong = std::fabs(last) > 6.f * dt && (std::fabs(c.w.r) > 1.5f || (e * c.w.p < 0 && std::fabs(c.w.p) > 1.5f && std::fabs(e) > 10 * kDeg));
        bad = wrong ? bad + dt : std::max(0.f, bad - dt * 0.5f);
        if (bad > 0.2f) { let(); rest = 3; return 0; }  // the pushes aren't holding it: the car is the game's for three seconds
        last = u;
        return u * more;
    }
};

constexpr float kLevels[10][2] = {{1.f, .3f}, {.7f, .3f}, {.45f, .3f}, {.35f, .6f}, {.3f, 1.f}, {.2f, 1.2f}, {.1f, 1.5f}, {.05f, 1.8f}, {0, 2.1f}, {0, 2.5f}};  // help, liveliness
enum End { kNone, kDown, kNoFront, kAir, kOver, kTooFar };
struct Drag {
    enum State { kIdle, kLift, kUp, kSet } state = kIdle;  // coming up, balancing, being set down
    int level = 4;
    float angle = 14 * kDeg;
    Nose nose;
    float t = 0, tm = 0, dist = 0, top = 0, air = 0, all = 0, needle = 0, spot = 0, acc = 0, vWas = -1, hold = -1, lean = 0, seed = 0, lasted = 0, still = 0;
    bool ready = false, felt = false;
    End end = kNone;  // why the last one ended

    float lively() const { return kLevels[std::clamp(level, 1, 10) - 1][1]; }
    float hard() const { return std::clamp((lively() - 0.3f) / 2.2f, 0.f, 1.f); }
    float green() const { return 0.2f - 0.08f * hard(); }
    float span() const { return std::clamp(angle - 5 * kDeg, 4 * kDeg, 16 * kDeg); }
    float spotAt(float v, bool alive) const {  // where it balances: further up the faster
        const float by = -0.4f + 0.8f * std::clamp((v - 6.f) / 20.f, 0.f, 1.f) + 0.15f * std::clamp((v - 26.f) / 14.f, 0.f, 1.f);
        if (!alive) return by;
        const float wander = (0.03f + 0.09f * hard()) * (0.6f * std::sin(tm * 1.1f + seed * 1.9f) + 0.4f * std::sin(tm * 2.7f + seed * 0.6f));
        return std::clamp(by + 0.02f * std::clamp(acc, -4.f, 4.f) + wander, -0.6f, 0.6f);
    }
    float liftTo(float v) const { return angle + std::clamp(spotAt(v, false) - 0.05f - 0.3f * hard(), -0.85f, 0.3f) * span(); }
    void start(float seed_) { const int l = level; const float a = angle; *this = Drag{}; level = l; angle = a; seed = seed_; state = kLift; }
    void stop(End why) { end = why; lasted = state == kUp ? t : 0; state = why == kAir || why == kOver ? kIdle : kSet; t = 0; }

    float step(const CarNow& c) {  // the push for this frame
        float u = 0;
        nose.last = nose.on ? nose.last : 0;
        if (state == kLift) u = lift(c);
        else if (state == kUp) u = ride(c);
        if (state == kSet) {  // set down, not dropped
            t += c.dt;
            if (t > 0.9f || c.all || c.air || c.pitch < 2 * kDeg) { state = kIdle; nose.let(); return 0; }
            u = nose.to(c, 0, 130 * kDeg);
        }
        if (state == kIdle) { nose.let(); return 0; }
        return u;
    }
    float lift(const CarNow& c) {
        t += c.dt;
        if (c.gas < 0.3f || c.brake > 0.5f || t > 3.f) { stop(kNoFront); return 0; }
        if (c.air || c.speed < 1.5f) return 0;
        if (c.pitch > 3.5f * kDeg && !c.all) { state = kUp; t = tm = 0; return ride(c); }
        if (!nose.on) nose.begin(c.pitch, 3.5f);  // about what a car's weight takes: a launch is over before that has built up from nothing
        else if ((still = c.w.p < 8 * kDeg ? still + c.dt : 0) > 0.35f) nose.more = std::min(4.f, nose.more * std::exp(3 * c.dt));
        return nose.to(c, liftTo(c.speed), 50 * kDeg);
    }
    float ride(const CarNow& c) {
        const float dt = c.dt, s = span(), a = c.pitch, h = hard(), diff = lively();
        if (c.air) { air += dt; if (air > 0.25f) stop(kAir); return 0; }
        air = 0;
        all = c.all ? all + dt : 0;
        if ((c.all && a < 2.1f * kDeg) || all > 0.2f || c.speed < 0.8f) { stop(kDown); return 0; }
        if (std::fabs(c.roll) > 45 * kDeg) { stop(kOver); return 0; }
        t += dt; dist += c.speed * dt; top = std::max(top, a);
        if (!ready) {
            const float from = liftTo(c.speed);
            needle = std::clamp((a - angle) / s, -1.f, 1.f);
            spot = std::clamp(spotAt(c.speed, false), needle - 0.15f, needle + 0.15f);
            if (a < from - 3 * kDeg && t <= 0.6f) return c.gas > 0.3f ? nose.to(c, from, 60 * kDeg) : 0;
            ready = true;
            needle = std::clamp(needle, -0.85f, 0.3f);
            spot = std::clamp(spotAt(c.speed, true), needle - 0.15f, needle + 0.15f);
        }
        tm += dt;
        const float ease = std::clamp(tm / (1 - 0.5f * h), 0.25f, 1.f);
        if (vWas >= 0) acc += ((c.speed - vWas) / dt - acc) * std::min(1.f, dt / 0.33f);
        vWas = c.speed;
        spot = slide(spot, spotAt(c.speed, true), 0.35f * ease * dt);
        // The throttle that holds the needle still: at first about what keeps the speed, then what you have been giving.
        const float off = needle - spot, inst = (0.5f + 0.1f * (1 + 0.5f * h) * std::min(tm, 14.f)) * (0.5f + 0.5f * diff) * ease * (1 + 2.5f * h * off * off);
        float k = hold >= 0 ? hold : 0.46f + 0.26f * std::clamp((c.speed - 8.f) / 7.f, 0.f, 1.f);
        const float given = c.gas + 0.35f * std::max(c.back, 0.f) / std::max(2.f, 1.44f / k);
        if (tm > 1.f) k += (std::clamp(given, 0.3f, 0.95f) - k) * std::min(1.f, dt);
        hold = k;
        if (!felt) felt = true, lean = c.back;
        lean += (c.back - lean) * std::min(1.f, dt / 0.4f);
        const float weight = (c.back >= 0 ? 0.35f : 1.6f) * c.back + 0.75f * (c.back - lean), braking = (0.9f + 2.f * std::clamp(off, 0.f, 1.f)) * std::pow(std::clamp(c.brake, 0.f, 1.f), 1.4f);
        const float full = std::max(2.f * (1 - k), 0.85f), shut = std::max(2.f * k, 1.44f), push = c.gas > k ? full * (c.gas - k) / (1 - k) : -shut * (k - c.gas) / k;
        const float help = c.gas <= 0.15f && c.back <= 0.2f ? 0.f : kLevels[std::clamp(level, 1, 10) - 1][0], heard = ease * (1 - 0.5f * help);
        float run = inst * (1 - help) * off;
        if (off < 0) run = std::max(run, -(0.5f + 0.25f * h) * heard * full);
        const float wobble = 0.55f * std::sin(t * 1.7f + seed) + 0.3f * std::sin(t * 3.1f + seed * 2.3f) + 0.15f * std::sin(t * 5.3f + seed * 0.7f);
        needle += (run - 3.f * help * off + 0.28f * diff * ease * (1 - help) * wobble + heard * (push + weight - braking)) * dt;
        if (needle >= 1) { stop(kTooFar); return 0; }
        if (needle <= -1) { stop(kDown); return 0; }
        return nose.to(c, angle + needle * s, 120 * kDeg);
    }
};

// ======== stunts in the air ========
struct Craft { bool heli = true; float weight = 1, big = 1; };  // weight: 1 light, less for one that takes its time. big: how hard it turns
struct AirNow { float dt = 0; Axes o; Turn w; float sx = 0, sy = 0; bool held = false, hit = false; float speed = 0, climb = 0, high = 1000; };  // sx right +, sy nose up +; high: metres over the ground
struct AirDo { float ends = 0, sides = 0, lift = 0; bool spin = false; V3 turning{}; };  // pushes at the nose and the right side (m/s), one straight up; or the turning itself
constexpr float kNoseArm = 2.5f, kSideArm = 1.5f;

struct Stunt {
    enum Phase { kTurn, kFinish, kLevel, kBrake, kTail } phase = kTurn;
    Craft craft;
    float speedOf = 1;     // Stunt Speed, 1 as it is
    bool spin = false, dead = false, on = false;
    int axis = -1;         // 0 nose, 1 roll
    float ref[2] = {0, 0}, up[2] = {0, 0}, f[2] = {0, 0}, was[2] = {0, 0}, turnedBy[2] = {0, 0}, fall = 0, at = 0, dir = 1, tried = 0, got = 0, more[2] = {1, 1}, missed[2] = {0, 0}, calm[2] = {1, 1}, loose = 0;
    bool flew = false, had = false, falling = false, hitWas = false;

    void begin(const Craft& c, const AirNow& n, float faster) {
        const bool s = spin, d = dead;
        *this = Stunt{};
        craft = c; speedOf = faster; spin = s; dead = d; on = true; hitWas = n.hit;
        ref[0] = n.w.p; ref[1] = n.w.r;
    }
    static float over(const Axes& o, int axis) { return axis == 0 ? std::atan2(o.F.z, o.U.z) : std::atan2(-o.R.z, o.U.z); }  // from upright, on the way over
    float heavy() const { return 0.6f + 0.4f * craft.weight; }
    float flipRate(const AirNow& n) const {  // slow over the top, quick at the bottom; one that flies fast needs more room
        if (craft.heli) return 100 * kDeg * speedOf * heavy() * (0.82f + 0.18f * n.o.U.z) * (1 - 0.3f * std::clamp(n.speed / 50, 0.f, 1.f));
        return std::min(75 * kDeg * speedOf * heavy(), 6 * kG / std::max(n.speed, 20.f)) * (0.8f + 0.2f * n.o.U.z);
    }
    float rollRate() const { return (craft.heli ? 90 : 130) * kDeg * speedOf * heavy(); }
    void ease(int a, float want, float dt) {  // as a heavy thing would: gently at first, gently to a stop. Exact for any frame
        const float k = 5 * craft.weight, d = ref[a] - want, m = (up[a] + k * d) * dt, e = std::exp(-k * dt);
        ref[a] = want + (d + m) * e;
        up[a] = (up[a] - k * m) * e;
    }
    void straight(int a, float want, float dt) { const float to = slide(ref[a], want, 1.3f * 2.6f * dt); up[a] = (to - ref[a]) / dt; ref[a] = to; }
    // A plane doesn't come level by itself, so it is taken all the way: on round when it is over already, else back the short way.
    void planeLetGo(const AirNow& n) {
        const float w = axis ? n.w.r : n.w.p, here = over(n.o, axis), soon = here + w * 0.4f;
        const bool past = std::fabs(soon) > 90 * kDeg || n.o.U.z < 0 || (here * w < 0 && std::fabs(w) > 1 && std::fabs(here) > 12 * kDeg);
        const bool clean = axis ? std::fabs(n.o.F.z) < 0.7f : std::fabs(n.o.R.z) < 0.5f;  // both ways at once: the short way finds upright, going round may not
        const float room = std::max(n.speed, 20.f) / flipRate(n) * (1 + std::fabs(n.o.U.z)) + 25;  // what the rest of a loop falls
        dir = std::fabs(w) < 0.5f ? (here >= 0 ? 1.f : -1.f) : w >= 0 ? 1.f : -1.f;
        phase = past && clean && std::fabs(w) > 0.5f && (axis || n.high > room) ? kFinish : kLevel;
    }
    void letGo(const AirNow& n) {
        at = loose = 0;
        phase = kBrake;
        if (axis < 0) return;
        if (!craft.heli) return planeLetGo(n);
        const float w = axis ? n.w.r : n.w.p, here = over(n.o, axis), soon = here + w * 0.4f;
        if (std::fabs(soon) > 90 * kDeg || n.o.U.z < 0 || (here * w < 0 && std::fabs(w) > 1 && std::fabs(here) > 12 * kDeg)) {  // on its back, or on the way up again: on round
            phase = kFinish;
            dir = std::fabs(w) < 0.5f ? (here >= 0 ? 1.f : -1.f) : w >= 0 ? 1.f : -1.f;
        } else if (n.o.U.z < 0.6f) phase = kLevel;
    }
    void watch(const AirNow& n, float dt) {  // neither pushes nor (then) the turning speed turn it: the other way is tried, then none
        const float want = ref[axis], w = axis ? n.w.r : n.w.p;
        if (std::fabs(want) < 0.5f) return;
        tried += dt;
        got = std::max(got, want > 0 ? w : -w);
        if (tried < 1 || got > 0.15f * std::fabs(want) + 0.1f) return;
        tried = got = 0;
        if (spin) dead = true; else spin = true;
    }
    // on goes false when it is over: from then on not one push.
    AirDo step(const AirNow& n) {
        AirDo out;
        const float dt = n.dt;
        turnedBy[0] += n.w.p * dt; turnedBy[1] += n.w.r * dt;
        if (n.hit && !hitWas) { on = false; return out; }
        hitWas = n.hit;
        const bool stick = n.sx != 0 || n.sy != 0;
        if (phase == kTail && !(n.held && stick)) return tail(dt);
        if (n.held && stick) phase = kTurn;
        else if (phase == kTurn) letGo(n);
        else if (!craft.heli && (phase == kFinish || phase == kLevel)) {  // you steer: it is yours. (A thumb may leave the stick a moment after the button.)
            loose = stick ? loose + dt : 1;
            if (stick && loose > 0.3f) { phase = kTail; return tail(dt); }
        }
        float want[2] = {0, 0};
        at += dt;
        if (phase == kTurn) {
            const float ax = std::fabs(n.sx), ay = std::fabs(n.sy);
            if (!craft.heli) axis = ay >= ax ? 0 : 1;
            else if (axis < 0 || (axis == 0 && ax > ay + 0.2f) || (axis == 1 && ay > ax + 0.2f)) axis = ay >= ax ? 0 : 1, tried = got = 0;  // one thing at a time, or a flip ends up sideways
            if (!craft.heli || axis == 0) want[0] = n.sy * flipRate(n);
            if (!craft.heli || axis == 1) want[1] = n.sx * rollRate();
            if (!craft.heli && n.speed < 20 && !flew) want[0] = want[1] = 0;  // too slow to begin one; one begun goes on over the top
            else flew = true;
            watch(n, dt);
            if (dead) { on = false; return out; }
        } else if (phase == kFinish) {  // on round to upright, slowing down in time
            float left = std::fmod(-over(n.o, axis) * dir, 2 * kPi);
            if (left < 0) left += 2 * kPi;
            if (left < 6 * kDeg || left > 300 * kDeg || at > 6) at = 0, phase = !craft.heli || n.o.U.z < 0.6f ? kLevel : kBrake;
            else want[axis] = dir * std::min(axis == 0 ? flipRate(n) : rollRate(), std::sqrt(2 * 2.6f * left));
        }
        if (phase == kLevel) {  // the shortest way to upright
            V3 way = cross(n.o.U, v3(0, 0, 1));
            const float angle = std::acos(std::clamp(n.o.U.z, -1.f, 1.f));
            if (!unit(way)) way = n.o.F;
            if (!craft.heli) {  // all the way and gently; on its back it is rolled over, not pulled at the ground
                if (n.o.U.z < -0.3f) { const float s = n.o.R.z > 0 ? 1.f : -1.f; way = v3(n.o.F.x * s, n.o.F.y * s, n.o.F.z * s); }
                const float rate = std::min({0.7f * rollRate(), std::sqrt(2 * 2.f * angle), 1.6f * craft.weight * angle});
                if ((angle < 4 * kDeg && std::fabs(ref[0]) + std::fabs(ref[1]) < 0.2f) || at > 7) at = 0, phase = kBrake;
                else want[0] = dot(way, n.o.R) * rate, want[1] = dot(way, n.o.F) * rate;
            } else if (angle < 20 * kDeg || at > 3) at = 0, phase = kBrake;
            else { const float rate = std::min(rollRate(), std::sqrt(2 * 2.6f * angle)); want[0] = dot(way, n.o.R) * rate; want[1] = dot(way, n.o.F) * rate; }
        }
        if (phase == kBrake) {
            const float most = std::max(std::fabs(ref[0]), std::fabs(ref[1]));
            if (at > 0.9f || (most < 0.2f && at > 0.1f) || (stick && (!craft.heli || most < 0.6f))) { phase = kTail; return tail(dt); }  // still or flown on by you: the game's
        }
        if ((phase == kTurn || phase == kFinish) && want[0] == 0) want[0] = 0.15f * std::fabs(ref[1]);  // a roll goes round a little barrel, nose up first
        for (int a = 0; a < 2; ++a) if (phase == kFinish && a == axis) straight(a, want[a], dt); else ease(a, want[a], dt);
        turn(n, dt, out);
        hold(n, dt, out);
        return out;
    }
    void pushes(float dt, AirDo& out) const {
        const float most = 300 * (craft.heli ? 1 : std::max(1.f, craft.big / 3)) * dt;  // m/s at each end
        out.ends = std::clamp(f[0] * dt * (craft.heli ? 6.f : 3.f) * craft.big / (2 * kNoseArm), -most, most);
        out.sides = std::clamp(-f[1] * dt * (craft.heli ? 1.5f : 0.8f) * craft.big / (2 * kSideArm), -most, most);
    }
    AirDo tail(float dt) {  // what was pushed runs out in a fifth of a second, so the game takes it over without a jerk
        AirDo out;
        for (float& x : f) x *= std::exp(-14 * dt);
        if (spin || std::max(std::fabs(f[0]), std::fabs(f[1])) < 0.3f) { on = false; return out; }
        pushes(dt, out);
        return out;
    }
    // How strongly it takes a push and how hard it pulls itself level isn't known beforehand: the push is changed by what is missing from the turning it gave.
    void turn(const AirNow& n, float dt, AirDo& out) {
        if (spin) {
            const float p = ref[0], r = ref[1], y = n.w.y;
            const Axes& o = n.o;
            out.spin = true;
            out.turning = v3(o.R.x * p + o.F.x * r + o.U.x * y, o.R.y * p + o.F.y * r + o.U.y * y, o.R.z * p + o.F.z * r + o.U.z * y);
            return;
        }
        const float w[2] = {n.w.p, n.w.r}, settle = std::min(0.35f, 1 - std::pow(0.65f, dt * 60));
        for (int a = 0; a < 2; ++a) {
            const float gave = had ? (w[a] - was[a]) / dt : 0, should = up[a] + 6 * (ref[a] - w[a]);
            if (!craft.heli) {  // the air holds a plane, some of them hard: while it stays behind the push grows faster, until it follows
                const float miss = should - gave;
                calm[a] += dt;
                if (miss * missed[a] < 0 && std::fabs(miss) > 1.5f + 6e-4f / (dt * dt)) more[a] *= 0.6f, calm[a] = 0;  // to and fro: too much (the second part: how finely a place is known)
                else if (calm[a] > 0.3f && std::fabs(ref[a] - w[a]) > 0.08f * std::fabs(ref[a]) + 0.06f) more[a] *= std::exp(6 * std::min(dt, 0.04f));
                more[a] = std::clamp(more[a], 1.f, 10.f);
                missed[a] = miss;
            }
            const float most = craft.heli ? 90.f : 500.f;
            f[a] = std::clamp(f[a] + settle * more[a] * (should - gave), -most, most);
            was[a] = w[a];
        }
        had = true;
        pushes(dt, out);
    }
    // Upside down its rotor pushes a helicopter at the ground: what falls faster than a loop flown well would is pushed back. It never lifts.
    void hold(const AirNow& n, float dt, AirDo& out) {
        if (!craft.heli || n.o.U.z > 0.5f) { falling = false; return; }
        if (!falling) falling = true, fall = std::min(n.climb, 0.f);
        fall = std::max(fall - 0.35f * kG * dt, std::min(fall, -12.f));
        const float past = fall - 1 - n.climb;
        if (past > 0) out.lift = std::min(past * 20, 80.f) * dt;
    }
};
// The left stick as the source takes it: its middle asks for nothing, a little of it is a slow roll.
float stickOf(float v) {
    const float a = (std::fabs(std::clamp(v, -1.f, 1.f)) - 0.25f) / 0.75f;
    return a <= 0 ? 0.f : std::copysign(a * (0.5f + 0.5f * a), v);
}
