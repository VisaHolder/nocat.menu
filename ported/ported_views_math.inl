// The sums of the three cameras, nothing of the game in them (tested outside it too).
//   Corners: DriveView, netscaper-74 and contributors, d60cfa8 (MIT), src/camera.h and view.h (Follow, cornerOf, beyond, Camera, widerBy, turnBasis, orbit, SteeringSign, ReturnKeeper).
//   Bodycam: the steadied chest is XS-GTA6-PS5's (XyraL, 41f57da, MIT), misc/bodycam.cpp Steadier.
//   Drone:   the lean, bounce and way of steering from XS-GTA6-PS5 misc/drone.cpp; the small steps, the lagging turn and motors and the frames in between from
//            ViceFPV (Claus, 409d403, MIT), plugin/quad.h and between.h. Holding height and braking by leaning back are ours.
namespace sums {
constexpr float kDeg = 57.29577951f, kG = 9.81f;
struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a) { const float n = length(a); return n > 1e-6f ? a * (1.f / n) : a; }
inline bool finite(Vec a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline float share(float dt, float seconds) { return 1.f - std::exp(-dt / seconds); }  // of the way there in DT: the same at every frame rate
inline float smoothstep(float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }

struct Axes { Vec r, f, u; };
inline bool sound(const Axes& a) {
    if (!finite(a.r) || !finite(a.f) || !finite(a.u)) return false;
    for (const Vec& v : {a.r, a.f, a.u}) if (std::fabs(dot(v, v) - 1) > 0.02f) return false;
    return std::fabs(dot(a.r, a.f)) < 0.02f && std::fabs(dot(a.r, a.u)) < 0.02f && std::fabs(dot(a.f, a.u)) < 0.02f;
}
inline void spin(Vec& a, Vec& b, float degrees) {  // a towards b
    const float c = std::cos(degrees / kDeg), s = std::sin(degrees / kDeg);
    const Vec x = a, y = b;
    a = x * c + y * s;
    b = y * c - x * s;
}
inline float widerBy(float height, float degrees) {  // the game keeps the height of the view; degrees are of its width on a 16:9 screen
    if (!(height > 20.f && height < 110.f) || std::fabs(degrees) < 0.01f) return height;  // scopes and zooms stay as they are
    const float w = 2.f * std::atan(std::tan(height / 2.f / kDeg) * (16.f / 9.f)) * kDeg, to = std::clamp(w + degrees, 30.f, std::max(w, 140.f));
    return 2.f * std::atan(std::tan(to / 2.f / kDeg) * (9.f / 16.f)) * kDeg;
}

// ---- into the corner ----
struct Follow {  // towards a target without a jump or a swing past it. A bigger pace is quicker
    float at = 0, speed = 0;
    void step(float target, float pace, float dt, float most = 1e6f) {
        if (!(dt > 0)) return;
        const float x = pace * dt, e = 1.f / (1.f + x + 0.48f * x * x + 0.235f * x * x * x);
        const float off = at - target, t = (speed + pace * off) * dt;
        speed = (speed - pace * t) * e;
        const float next = std::clamp(target + (off + t) * e, at - most * dt, at + most * dt);
        speed = std::clamp(speed, -most, most);
        if ((target - at > 0) == (next > target)) { at = target; speed = 0; }
        else at = next;
    }
    void set(float v) { at = v; speed = 0; }
};
struct Drive {
    bool live = false, vehicle = false, bike = false, first = false, flying = false;
    bool busy = false;     // looking behind or aiming: the view is the player's
    bool looking = false;  // third person: the player has just moved the camera
    float steer = 0, speed = 0, turning = 0, pushing = 0, glance = 0, away = 0;  // -1..1 + right; km/h; deg/s + left; m/s2; degrees off straight ahead; metres to the vehicle
};
struct Shift { float yaw = 0, pitch = 0, fov = 0, horizon = 0, reach = 0; };
inline float cornerOf(const Drive& d) {  // -1..1, + left: the steering says it first, the turning keeps it up in a long bend
    const float s = std::fabs(d.steer) < 0.04f ? 0.f : d.steer;
    return std::clamp(-0.6f * std::clamp(s, -1.f, 1.f) + 0.6f * std::clamp(d.turning / 40.f, -1.f, 1.f), -1.f, 1.f);
}
inline float beyond(float corner, float still) {
    const float x = (std::fabs(corner) - still) / (1.f - still);
    return x <= 0 ? 0.f : std::copysign(x * x * 1.25f / (x + 0.25f), corner);
}
struct Corner {
    // The source's defaults; third person is off there, so its size (10 of at most 25 degrees) is our choice, and the horizon too.
    static constexpr float kCar = 12, kBike = 8, kThird = 10, kStill = 0.15f, kSmooth = 5, kFrom = 10, kPace = 1.6f + 1.15f * 5, kWide = 8, kWideAt = 180, kClose = 3, kNod = 1, kLevel = 0.8f, kReach = 0.75f;
    Follow yaw, nod, faster, braking, level;
    float corner = 0, reach = 0;
    bool wasFirst = false;
    void reset() { *this = Corner{}; }
    bool still() const { return std::fabs(yaw.at) < 0.01f && std::fabs(nod.at) < 0.01f && std::fabs(faster.at) < 0.01f && std::fabs(braking.at) < 0.01f && level.at < 0.001f; }
    Shift step(const Drive& d, float strength, float dt) {
        dt = std::clamp(dt, 0.f, 0.1f);
        const bool inside = d.live && d.vehicle && d.first, outside = d.live && d.vehicle && !d.first && !d.flying && d.away > 0;
        const float forward = std::max(d.speed, 0.f), most = 90.f / (1.f + 0.4f * kSmooth);
        float look = 0;
        if ((inside || outside) && !d.busy) {
            corner += (cornerOf(d) - corner) * share(dt, 0.06f * kSmooth);  // a quick left-right cancels itself out
            look = (d.first ? d.bike ? kBike : kCar : kThird) * strength * beyond(corner, kStill) * smoothstep(kFrom, kFrom + 35.f, forward);
            if (d.first) look *= 1.f - smoothstep(12.f, 35.f, std::fabs(d.glance));
            else look *= d.looking ? 0.f : 1.f - smoothstep(35.f, 70.f, std::fabs(d.glance));
        } else corner = 0;
        yaw.step(look, kPace, dt, most);
        nod.step(inside && !d.busy ? kNod * strength * std::clamp(d.pushing / 9.f, -1.f, 1.f) : 0.f, 6.f, dt);
        level.step(inside && d.bike && !d.busy ? kLevel : 0.f, 6.f, dt);
        if (d.first != wasFirst) { wasFirst = d.first; yaw.set(0); nod.set(0); level.set(0); reach = 0; }  // the game cuts from one view to the other
        if (outside) reach = reach > 0 ? reach + (d.away * kReach - reach) * share(dt, 0.1f) : d.away * kReach;
        const bool drives = d.live && d.vehicle && !d.busy && !d.flying;
        faster.step(drives ? kWide * strength * smoothstep(30.f, kWideAt, forward) : 0.f, 2.5f, dt);
        const float hard = drives && forward > 3 ? kClose * strength * smoothstep(2.5f, 9.f, -d.pushing) : 0.f;  // letting go of the throttle is not braking
        braking.step(-hard, -hard < braking.at ? 5.f : 2.f, dt);
        return {yaw.at, nod.at, faster.at + braking.at, level.at, d.first ? 0.f : reach};
    }
};
inline void turn(Axes& a, const Shift& s) {
    if (s.horizon > 0.001f && a.u.z > 0.3f) spin(a.r, a.u, -std::atan2(a.r.z, a.u.z) * kDeg * std::clamp(s.horizon, 0.f, 1.f));  // leaning, not upside down
    if (std::fabs(s.yaw) > 0.001f) spin(a.r, a.f, s.yaw);
    if (std::fabs(s.pitch) > 0.001f) spin(a.f, a.u, s.pitch);
}
inline Vec orbit(const Axes& before, const Axes& after, float metres) { return metres > 0 && metres < 40 ? (before.f - after.f) * metres : Vec{}; }  // what is that far ahead stays where it was
struct SteeringSign {  // which way the game counts the steering, checked against how the vehicle really turns
    float sign = 1, sum = 0;
    float learn(float steer, float turning, float speed, float dt) {
        if (speed > 20.f && speed < 90.f && std::fabs(steer) > 0.25f && std::fabs(turning) > 6.f) {
            sum = std::clamp(sum + (steer * turning < 0 ? dt : -dt), -2.f, 2.f);
            if (sum <= -1.5f) sign = -1;
            if (sum >= 1.5f) sign = 1;
        }
        return sign;
    }
};
struct Looking {  // third person: the camera is the player's from the touch until it is back behind the vehicle
    bool turned = false;
    float quiet = 0;
    bool step(bool touched, bool busy, float glance, float dt) {
        if (touched) turned = true, quiet = 0;
        else if (busy) quiet = 0;
        else if (turned && (quiet += dt) >= 0.25f && std::fabs(glance) < 8.f) turned = false;
        return turned && (quiet < 0.6f || std::fabs(glance) > 25.f);
    }
};

// ---- on the chest ----
struct Chest {  // every step moves the chest; a part of that is taken away, and what is left tips the picture a little
    static constexpr float kSee = 0.6f, kFar = 0.6f;
    Vec steady;
    bool begun = false;
    Vec at;
    float roll = 0, pitch = 0;  // degrees
    void step(Vec now, float dt) {  // NOW: along the axes of the person or the vehicle, metres
        if (!begun || length(now - steady) > kFar) steady = now, begun = true;
        steady = steady + (now - steady) * share(dt, 0.25f);
        const Vec off = now - steady;
        at = steady + off * kSee;
        roll = std::clamp(off.x * 60.f, -2.5f, 2.5f);
        pitch = std::clamp(off.z * 40.f, -1.5f, 1.5f);
    }
};
// The chest's view. AIM 0: the way the game's camera looks. AIM 1: at the very spot the game's camera has in its middle, so the crosshair stays true.
inline Axes chestView(const Axes& game, Vec toEye, float far_, float aim, float roll, float pitch) {
    const Vec to = game.f * std::max(far_, dot(toEye, game.f) + 1.5f) - toEye;
    Axes a;
    a.f = unit(game.f * (1 - aim) + unit(to) * aim);
    a.r = unit(game.r - a.f * dot(game.r, a.f));
    a.u = cross(a.r, a.f);
    spin(a.r, a.u, -roll * (1 - aim));
    spin(a.f, a.u, pitch * (1 - aim));
    return a;
}

// ---- the drone ----
struct Sticks { float side = 0, ahead = 0, turn = 0, look = 0, up = 0; };  // -1..1: right, forward, right, up, up
struct Eye { Vec at; float pitch = 0, yaw = 0, roll = 0; };                 // radians, roll + right side down
inline Axes axesOf(const Eye& e) {
    const float cp = std::cos(e.pitch), sp = std::sin(e.pitch), cy = std::cos(e.yaw), sy = std::sin(e.yaw);
    Axes a;
    a.f = {-sy * cp, cy * cp, sp}; a.r = {cy, sy, 0}; a.u = cross(a.r, a.f);
    spin(a.r, a.u, -e.roll * kDeg);
    return a;
}
struct Drone {
    static constexpr float kRange = 400, kCeiling = 150, kSize = 0.35f, kLean = 34 / kDeg;
    Vec home, at, speed;
    float yaw = 0, spinning = 0, nose = 0, lean = 0, look = 0, looking = 0, flown = 0, top = 20;
    void start(Vec from, Vec where, float heading, float pitch, float quick) { *this = Drone{}; home = from; at = where; yaw = heading; look = std::clamp(pitch, -1.4f, 0.6f); top = quick; }
    float range() const { return std::hypot(at.x - home.x, at.y - home.y); }
    void step(Sticks s, float time) {
        if (!(time > 0)) return;
        const float much = std::hypot(s.side, s.ahead);
        if (much > 1) s.side /= much, s.ahead /= much;
        const int n = std::max(1, int(std::ceil(time / 0.004f)));
        const float dt = time / float(n), most = kG * std::tan(kLean), drag = 0.55f * most / (top * top);
        for (int i = 0; i < n; ++i) {
            spinning += (-s.turn * 1.9f - spinning) * share(dt, 0.16f);
            looking += (s.look * 1.3f - looking) * share(dt, 0.12f);
            yaw += spinning * dt;
            look = std::clamp(look + looking * dt, -1.5f, 0.6f);
            const Vec f{-std::sin(yaw), std::cos(yaw), 0}, r{std::cos(yaw), std::sin(yaw), 0};
            Vec want = (f * s.ahead + r * s.side) * top;
            const Vec out{at.x - home.x, at.y - home.y, 0};  // the edge of its range: it is slowed down to a stop there, never thrown back
            const float d = length(out);
            if (d > 1) { const Vec o = out * (1 / d); const float cap = (kRange - d) * 0.5f, over = dot(want, o) - cap; if (over > 0) want = want - o * over; }
            const float v = std::hypot(speed.x, speed.y);
            Vec push = (want - Vec{speed.x, speed.y, 0}) * 1.1f + Vec{speed.x, speed.y, 0} * (drag * v);
            if (const float p = length(push); p > most) push = push * (most / p);
            // It moves because it leans, and leaning takes a moment: that is the weight.
            nose += (std::atan(dot(push, f) / kG) - nose) * share(dt, 0.17f);
            lean += (std::atan(dot(push, r) / kG) - lean) * share(dt, 0.17f);
            const Vec a = f * (kG * std::tan(nose)) + r * (kG * std::tan(lean)) - Vec{speed.x, speed.y, 0} * (drag * v);
            const float climb = std::min(s.up * 0.4f * top, (home.z + kCeiling - at.z) * 0.8f);
            speed.x += a.x * dt; speed.y += a.y * dt;
            speed.z += (climb - speed.z) * share(dt, 0.35f);  // the sticks let go: it holds its height
            at = at + speed * dt;
            flown += dt;
        }
    }
    void bounce(Vec hit, Vec wall, Vec from) {  // back off what it flew into
        const Vec way = unit(speed);
        const float into = dot(speed, wall);
        at = finite(hit) && finite(wall) && into < 0 && length(wall) > 0.5f ? hit + wall * kSize : from;
        speed = into < 0 && length(wall) > 0.5f ? (speed - wall * (1.35f * into)) * 0.7f : way * (-0.35f * length(speed));
    }
    // It keeps off what is around it, so the picture never is one wall: FEEL looks along these, the game's rays say what is there, and keepOff brakes it in time and
    // backs it off softly. Ahead it wants the most room, down the more the further it looks down.
    struct Feeler { Vec way; float room, reach; };
    static constexpr int kFeelers = 9;
    static constexpr float kAhead = 5, kBrake = 14;
    int feel(Feeler* out) const {
        const auto level = [&](float off) { return Vec{-std::sin(yaw + off), std::cos(yaw + off), 0}; };
        int n = 0;
        const auto add = [&](Vec way, float room) { const float v = std::max(0.f, dot(speed, way)); out[n++] = {way, room, room + 1 + v * v / (2 * kBrake) + v * 0.1f}; };
        add(level(0), kAhead);
        add(level(0.6f), 4); add(level(-0.6f), 4);
        add(level(1.5708f), 2); add(level(-1.5708f), 2); add(level(3.1416f), 1.5f);
        add({0, 0, -1}, 1.2f + 3 * std::max(0.f, -std::sin(look)));
        add({0, 0, 1}, 1.2f);
        if (length(speed) > 0.5f) add(unit(speed), 1.5f);
        return n;
    }
    void keepOff(const Feeler& f, float away, Vec wall, float dt) {  // AWAY: how far along it something is; WALL: which way that faces
        Vec in = finite(wall) && length(wall) > 0.5f ? unit(wall) * -1 : f.way;
        float straight = dot(in, f.way);
        if (straight < 0) in = in * -1, straight = -straight;
        if (straight < 0.05f) in = f.way, straight = 1;
        const float gap = (away - f.room) * straight, v = dot(speed, in);
        if (gap > 0) { const float most = std::sqrt(2 * kBrake * gap); if (v > most) speed = speed - in * (v - most); }
        else if (const float back = std::max(-4.f, gap * 2.5f); v > back) speed = speed - in * ((v - back) * share(dt, 0.08f));
    }
    Eye eye() const {  // hung on it: it goes with the lean, less than all of it, and hangs in the air a little
        return {at + Vec{0, 0, 0.025f * std::sin(flown * 1.9f)}, std::clamp(look - nose * 0.3f, -1.55f, 1.2f), yaw, lean * 0.7f};
    }
};

// Everything above against what it has to do. The lab runs it in the game, the test program outside.
inline bool check(std::string* said) {
    char b[400];
    bool good = true;
    std::string all;
    const auto must = [&](bool ok, const char* what) { if (!ok) { good = false; all += std::string(all.empty() ? "" : ", ") + what; } };
    float yaw30 = 0, yaw144 = 0, third = 0;
    for (const int hz : {30, 144}) {
        Corner c;
        Drive d;
        d.live = d.vehicle = d.first = true; d.steer = 1; d.speed = 120; d.turning = -30;
        Shift s;
        for (int i = 0; i < hz * 2; ++i) s = c.step(d, 1, 1.f / float(hz));
        (hz == 30 ? yaw30 : yaw144) = s.yaw;
        must(s.yaw < -8 && s.yaw > -12.1f && s.fov > 2, "first person into a right corner");
        d.pushing = -9; const float wide = s.fov;
        for (int i = 0; i < hz; ++i) s = c.step(d, 1, 1.f / float(hz));
        must(s.fov < wide - 1, "closer while braking");
        d.busy = true;
        for (int i = 0; i < hz * 3; ++i) s = c.step(d, 1, 1.f / float(hz));
        must(std::fabs(s.yaw) < 0.05f && std::fabs(s.fov) < 0.05f, "aiming gives the view back");
    }
    must(std::fabs(yaw30 - yaw144) < 0.4f, "corner at 30 and 144 frames");
    {
        Corner c; Drive d; d.live = d.vehicle = true; d.away = 6; d.steer = -1; d.speed = 90; Shift s;
        for (int i = 0; i < 180; ++i) s = c.step(d, 1, 1 / 60.f);
        third = s.yaw;
        Axes a = axesOf({{}, -0.1f, 0.7f, 0}), t = a;
        turn(t, s);
        const Vec o = orbit(a, t, s.reach), car = a.f * s.reach;
        must(third > 3 && sound(t) && length(car - (o + t.f * s.reach)) < 0.01f, "third person round the car");
        Axes lean = axesOf({{}, 0, 0, 0.6f}); Shift l; l.horizon = 1; turn(lean, l);
        must(std::fabs(lean.r.z) < 0.01f && sound(lean), "level horizon");
    }
    {
        const Axes g = axesOf({{}, -0.12f, 1.1f, 0});
        const Vec eye = g.f * 2.6f + g.r * -0.6f + Vec{0, 0, -0.5f};  // the chest seen from the game's camera
        for (float far_ : {5.f, 40.f}) { const Axes a = chestView(g, eye, far_, 1, 2, 1); must(sound(a) && dot(a.f, unit(g.f * far_ - eye)) > 0.99999f, "crosshair on the same spot"); }
        const Axes a = chestView(g, eye, 40, 0, 0, 0);
        must(dot(a.f, g.f) > 0.99999f, "looks where the game looks");
        Chest c; float lo = 9, hi = -9;
        for (int i = 0; i < 240; ++i) { c.step({0.04f * std::sin(float(i) * 0.2f), 0.05f, 0.35f}, 1 / 60.f); if (i > 120) lo = std::min(lo, c.at.x), hi = std::max(hi, c.at.x); }
        must(hi - lo > 0.02f && hi - lo < 0.07f && c.steady.z > 0.34f, "steps are seen, but calmer");
    }
    Vec end[2]; float stop = 0, bank = 0, fast = 0, far_ = 0, wall_ = 99;
    for (int k = 0; k < 2; ++k) {
        const int hz = k ? 144 : 25;
        Drone d; d.start({0, 0, 0}, {0, 0, 5}, 0, 0, 20);
        Sticks s; s.ahead = 1;
        for (int i = 0; i < hz * 6; ++i) d.step(s, 1.f / float(hz));
        fast = d.speed.y;
        const float z = d.at.z, y = d.at.y;
        s.turn = 0.6f;
        for (int i = 0; i < hz; ++i) d.step(s, 1.f / float(hz));
        bank = d.eye().roll * kDeg;
        s = {};
        const Vec let = d.at;
        for (int i = 0; i < hz * 6; ++i) d.step(s, 1.f / float(hz));
        stop = length(d.at - let);
        must(std::fabs(d.at.z - z) < 0.05f && length(d.speed) < 0.3f && y > 40, "the drone hovers where it was let go");
        end[k] = d.at;
    }
    must(fast > 17.5f && fast < 20.5f, "top speed");
    must(bank > 4, "leans into a right turn");
    must(stop > 6 && stop < 60, "weight: it takes a while to stop");
    must(length(end[0] - end[1]) < 0.6f, "the drone at 25 and 144 frames");
    {
        Drone d; d.start({0, 0, 0}, {0, 0, 5}, 0, 0, 40);
        Sticks s; s.ahead = 1; s.up = 1;
        for (int i = 0; i < 60 * 60; ++i) d.step(s, 1 / 60.f);
        far_ = d.range();
        must(far_ > 385 && far_ < 402 && d.at.z > 140 && d.at.z < 151, "range and ceiling");
        d.start({0, 0, 0}, {0, 0, 5}, 0, 0, 20); d.speed = {0, 10, 0}; d.bounce({0, 3, 5}, {0, -1, 0}, d.at);
        must(d.speed.y < -1 && d.speed.y > -5 && d.at.y < 2.8f, "bounces off a wall");
        for (const int hz : {25, 144}) for (const float quick : {20.f, 50.f}) {  // full stick into a wall 90 m on, then a turn into one right beside it
            Drone w; w.start({0, 0, 0}, {0, 0, 9}, 0, 0, quick);
            Sticks go; go.ahead = 1;
            float least = 99;
            const float dt = 1.f / float(hz);
            const auto fly = [&](float t, Vec n, float at) {  // the wall: n . x = at, seen from the side n points to
                for (int i = 0; i < int(t * float(hz)); ++i) {
                    w.step(go, dt);
                    Drone::Feeler f[Drone::kFeelers];
                    for (int k = 0, m = w.feel(f); k < m; ++k) if (const float to = dot(f[k].way, n); to < -0.001f) if (const float away = (at - dot(w.at, n)) / to; away < f[k].reach) w.keepOff(f[k], away, n, dt);
                    least = std::min(least, dot(w.at, n) - at);
                }
            };
            fly(14, {0, -1, 0}, -90);
            must(least > 4.3f && 90 - w.at.y < 6 && std::fabs(w.at.z - 9) < 0.1f, "stops in front of a wall");
            wall_ = std::min(wall_, least);
            w.start({0, 0, 0}, {0, 0, 9}, 1.5708f, 0, quick); go = {}; go.turn = 1; least = 99;
            fly(0.95f, {0, -1, 0}, -2); go = {}; fly(4, {0, -1, 0}, -2);
            must(least > 1.2f && 2 - w.at.y > 3.5f, "backs off a wall it turns to");
        }
        Eye e = d.eye(); e.roll = 0.3f; const Axes a = axesOf(e);
        must(sound(a) && a.r.z < -0.2f, "right side down");
    }
    snprintf(b, sizeof b, "corner %.1f / %.1f deg, third %.1f deg; drone %.1f m/s, bank %.0f deg, stops in %.0f m, range %.0f m, a wall no nearer than %.1f m, 25 and 144 frames %.2f m apart", yaw30, yaw144, third, fast, bank, stop, far_, wall_, length(end[0] - end[1]));
    *said = good ? b : std::string(b) + "; WRONG: " + all;
    return good;
}
}  // namespace sums
