// The dyno's sums, from Maze Dyno, maze179 (rfg533), 93dab93, with 336164b and 1047691 (lifted early, no revs), MIT (licenses/ported/tune.txt): source/Dyno.h word for word, less its records, start lights and
// live meter. No game calls in here: power is how fast the car's energy grows, the air added back.
namespace dyno {

constexpr float KMH = 3.6f, MPH = 2.236936f, HP = 745.7f, RPM = 9.549297f;

struct Sample {
    double time;    // seconds of game time
    float speed;    // m/s
    float height;   // m
    float rpm;      // 0 when the car gives none
    int gear;       // 1 is first, 0 neutral or not known, -1 reverse
    bool shifting;
};

struct Point {
    float rpm, power, torque; // W, Nm
    float speed;              // m/s
};
using Gears = std::vector<std::pair<int, std::vector<Point>>>;

struct Result {
    bool valid = false;
    bool partial = false; // the pull ended before the engine showed all its power
    std::vector<Point> curve; // the engine's: all gears together, with what the air takes added back
    Gears gears; // every pull as measured, at the wheels and without the air
    float mass = 0, redline = 0;
    float peakPower = 0, peakPowerRpm = 0, peakTorque = 0, peakTorqueRpm = 0;
    float to50 = 0, to100 = 0, topSpeed = 0; // seconds and m/s, 0 when not reached
    float from100To200 = 0;                   // seconds
    float quarter = 0, quarterSpeed = 0;      // a quarter mile from standing: seconds, and m/s at its end
    float brakeDistance = 0, brakeTime = 0;   // from 100 km/h to a stop: m and seconds
    float mphTo30 = 0, mphTo60 = 0, mph60To120 = 0, mphBrakeDistance = 0, mphBrakeTime = 0; // the same in mph, braking from 60
};

enum State { IDLE, STOPPING, READY, RUNNING, BRAKING, DONE, TOO_SHORT };

constexpr float BIN = 250;        // rpm
constexpr double HALF_WINDOW = 0.12;
constexpr double SETTLE = 0.12;   // seconds after a gear change that don't count
constexpr float SLIP = 1.12f;     // more revs than this for the speed: the wheels spin or the clutch slips
constexpr int LEAST_POINTS = 4;
constexpr float QUARTER_MILE = 402.336f;
constexpr double BRAKE_LONGEST = 8; // seconds from 60 mph to a stop. Longer is rolling, not braking
constexpr float DRAG = 1.2f;      // W per (m/s)^3, about what the cars of the game gave
constexpr float DRAG_MOST = 0.25f; // no more is added for the air than this share of the measured power

// Power is how fast the car's energy grows, uphill and downhill included. The slope is a straight line fitted through the
// samples around each one, so a jumpy frame changes little.
inline std::vector<Point> CurveOf(const Sample* s, int count, float mass) {
    struct Bin { double power = 0, omega = 0, speed = 0; int n = 0; };
    std::vector<Bin> bins(100);
    for (int i = 0; i < count; i++) {
        double meanT = 0, meanE = 0;
        int a = i, b = i, n = 0;
        while (a > 0 && s[i].time - s[a - 1].time <= HALF_WINDOW) a--;
        while (b < count - 1 && s[b + 1].time - s[i].time <= HALF_WINDOW) b++;
        n = b - a + 1;
        if (n < 5 || s[i].rpm < 1 || s[i].time - s[a].time < HALF_WINDOW / 2 || s[b].time - s[i].time < HALF_WINDOW / 2) continue;
        auto energy = [&](int k) { return 0.5 * s[k].speed * s[k].speed + 9.81 * (s[k].height - s[i].height); };
        for (int k = a; k <= b; k++) meanT += s[k].time - s[i].time, meanE += energy(k);
        meanT /= n, meanE /= n;
        double up = 0, down = 0;
        for (int k = a; k <= b; k++) {
            double t = s[k].time - s[i].time - meanT;
            up += t * (energy(k) - meanE), down += t * t;
        }
        if (down <= 0) continue;
        double power = mass * up / down;
        size_t bin = (size_t)(s[i].rpm / BIN);
        if (power <= 0 || bin >= bins.size()) continue;
        bins[bin].power += power, bins[bin].omega += s[i].rpm / RPM, bins[bin].speed += s[i].speed, bins[bin].n++;
    }
    std::vector<Point> out;
    for (auto& b : bins) {
        if (!b.n) continue;
        float power = (float)(b.power / b.n), omega = (float)(b.omega / b.n);
        out.push_back({omega * RPM, power, power / omega, (float)(b.speed / b.n)});
    }
    return out;
}

// What the air takes from the pull at this speed. The same for every car and run, so it never looks like a change in power.
inline float Air(float speed) { return DRAG * speed * speed * speed; }

// Whether the driver lifted before the engine showed all its power: the gear that gave the most was the last one, and it ended
// well short of the revs where the car changes up. A car that ran out of speed in that gear gave what it has.
inline bool EndedEarly(const Result& r) {
    float best = 0, end = 0, others = 0;
    const std::pair<int, std::vector<Point>>* top = nullptr;
    for (auto& pull : r.gears)
        for (const Point& p : pull.second) {
            float power = p.power + std::min(Air(p.speed), DRAG_MOST * p.power);
            if (power > best) best = power, top = &pull;
        }
    if (!top) return false;
    // Only first gear, as after a false start: that says nothing, unless it is a car with a single gear.
    if (r.gears.back().first == 1 && r.topSpeed < 100 / KMH) return true;
    for (auto& pull : r.gears) {
        if (pull.second.empty()) continue;
        if (pull.first > top->first && pull.second.back().speed > top->second.back().speed) return false;
        if (&pull != top) others = std::max(others, pull.second.back().rpm);
    }
    float full = r.redline > 0 ? r.redline * 0.93f : 1e9f;
    if (others > 0) full = std::min(full, others * 0.95f);
    end = top->second.back().rpm;
    float most = 0;
    for (const Point& p : top->second) most = std::max(most, p.power);
    return full < 1e9f && end < full && top->second.back().power > 0.4f * most;
}

// Makes the curve and the peaks out of the pulls. Where the air takes much of the power, at high speed in a high gear, a small
// error in it would be a big one in the result. Such points are left out, unless the run has too few others.
inline void Build(Result& r, float most = DRAG_MOST) {
    r.curve.clear();
    r.peakPower = r.peakPowerRpm = r.peakTorque = r.peakTorqueRpm = 0;
    // Lost grip only ever lowers what a gear shows. So for each stretch of revs: the average of the gears close to the best.
    std::vector<std::vector<Point>> bins(100);
    for (auto& [gear, curve] : r.gears)
        for (Point p : curve) {
            float air = Air(p.speed);
            if (air > most * p.power) continue;
            p.power += air;
            size_t bin = (size_t)(p.rpm / BIN);
            if (bin < bins.size()) bins[bin].push_back(p);
        }
    std::vector<Point> raw;
    for (auto& bin : bins) {
        float best = 0, n = 0;
        for (auto& p : bin) best = std::max(best, p.power);
        Point sum{};
        for (auto& p : bin) if (p.power >= best * 0.93f) sum.rpm += p.rpm, sum.power += p.power, sum.speed += p.speed, n++;
        if (n) raw.push_back({sum.rpm / n, sum.power / n, 0, sum.speed / n});
    }
    for (size_t i = 0; i < raw.size(); i++) {
        Point p = raw[i];
        if (i > 0 && i + 1 < raw.size()) p.power = (raw[i - 1].power + 2 * raw[i].power + raw[i + 1].power) / 4;
        p.torque = p.power / (p.rpm / RPM);
        if (p.power > r.peakPower) r.peakPower = p.power, r.peakPowerRpm = p.rpm;
        if (p.torque > r.peakTorque) r.peakTorque = p.torque, r.peakTorqueRpm = p.rpm;
        r.curve.push_back(p);
    }
    r.valid = (int)r.curve.size() >= LEAST_POINTS;
    if (!r.valid && most < 0.7f) return Build(r, most + 0.15f);
    r.partial = r.valid && EndedEarly(r);
    if (!r.valid) r.curve.clear(), r.peakPower = r.peakPowerRpm = r.peakTorque = r.peakTorqueRpm = 0;
}

// The same run, not only the same numbers by chance.
inline bool Same(const Result& a, const Result& b) {
    return a.topSpeed == b.topSpeed && a.to50 == b.to50 && a.to100 == b.to100 && a.mass == b.mass && a.gears.size() == b.gears.size();
}

// The last two runs of a car and the one the player keeps as the baseline.
struct Runs {
    Result last, before, base;
    bool hasLast = false, hasBefore = false, hasBase = false;

    bool LastIsBase() const { return hasLast && hasBase && Same(last, base); }
    // What the last run is compared with. Nothing for the baseline itself.
    const Result* Other() const { return LastIsBase() ? nullptr : hasBase ? &base : hasBefore ? &before : nullptr; }
    // Keeps the last run as the baseline, or lets go of it when it is that already.
    void ChangeBase() {
        if (LastIsBase()) base = {}, hasBase = false;
        else if (hasLast) base = last, hasBase = true;
    }

    void Add(const Result& r) {
        if (hasLast) before = last, hasBefore = true;
        last = r, hasLast = true;
        Build(last);
    }
};

// Two runs next to each other over the revs that both have. Peaks of different stretches of revs say nothing about the car.
struct Shared {
    bool valid = false;
    float low = 0, high = 0;       // rpm
    float power = 0, torque = 0;   // how much more the first has at its best in there, W and Nm
};

inline Shared Compare(const Result& now, const Result& other) {
    Shared out;
    if (!now.valid || !other.valid || now.partial || other.partial) return out;
    out.low = std::max(now.curve.front().rpm, other.curve.front().rpm), out.high = std::min(now.curve.back().rpm, other.curve.back().rpm);
    if (out.high - out.low < 2 * BIN) return out;
    auto power = [](const Result& r, float rpm) {
        size_t i = 1;
        while (i + 1 < r.curve.size() && r.curve[i].rpm < rpm) i++;
        const Point &a = r.curve[i - 1], &b = r.curve[i];
        return a.power + (b.power - a.power) * (rpm - a.rpm) / std::max(1.0f, b.rpm - a.rpm);
    };
    float most[2] = {}, twist[2] = {};
    for (int i = 0; i <= 60; i++) {
        float rpm = out.low + (out.high - out.low) * i / 60;
        for (int k : {0, 1}) {
            float p = power(k ? other : now, rpm);
            most[k] = std::max(most[k], p), twist[k] = std::max(twist[k], p / (rpm / RPM));
        }
    }
    out.power = most[0] - most[1], out.torque = twist[0] - twist[1], out.valid = true;
    return out;
}

class Run {
public:
    State state = IDLE;
    Result result;
    Result live; // what a run has so far, only the times
    // Why a run gave no graph, for the log: each stretch in one gear, its revs for each m/s, and the gearbox's ratio.
    struct Stretch { int gear, samples; float from, to, low, ratio; };
    std::vector<Stretch> stretches;
    float redline = 0;
    float ratios[12] = {}; // the gearbox's, by gear, 0 when not known

    void Arm() { state = STOPPING, samples.clear(), result = live = {}; }
    void Cancel() { state = IDLE, samples.clear(); }
    bool Active() const { return state == STOPPING || state == READY || state == RUNNING || state == BRAKING; }
    // Ends the braking part early and keeps what the pull gave.
    void EndBraking() { if (state == BRAKING) state = DONE; }
    double Seconds() const { return seconds; }
    size_t Count() const { return samples.size(); }

    // Every frame while active. True when the run has just ended.
    bool Feed(const Sample& s, float mass) {
        if (state == STOPPING && s.speed < 0.3f) state = READY;
        else if (state == READY && s.speed > 0.5f) {
            state = RUNNING, start = s.time, best = mark = s.speed, bestTime = s.time, crashed = false;
            live = {}, twice = mphTwice = distance = 0, seconds = 0, last = s;
            for (Stop& stop : stops) stop.since = -1;
        }
        if (state == BRAKING) return Brake(s);
        if (state != RUNNING) return false;
        seconds = s.time - start;
        samples.push_back(s);
        float t = (float)(s.time - start);
        float went = Went(s);
        if (!live.to50) live.to50 = Passed(s, 50 / KMH);
        if (!live.to100) live.to100 = Passed(s, 100 / KMH);
        if (!live.mphTo30) live.mphTo30 = Passed(s, 30 / MPH);
        if (!live.mphTo60) live.mphTo60 = Passed(s, 60 / MPH);
        if (!twice && (twice = Passed(s, 200 / KMH)) > 0) live.from100To200 = twice - live.to100;
        if (!mphTwice && (mphTwice = Passed(s, 120 / MPH)) > 0) live.mph60To120 = mphTwice - live.mphTo60;
        if (!live.quarter && distance + went >= QUARTER_MILE) {
            float part = went > 0 ? (QUARTER_MILE - distance) / went : 1;
            live.quarter = (float)(last.time - start + (s.time - last.time) * part), live.quarterSpeed = last.speed + (s.speed - last.speed) * part;
        }
        distance += went;
        Slowing(s, went);
        last = s;
        if (s.speed > mark + 0.3f) mark = s.speed, bestTime = s.time;
        if (s.speed > best) best = s.speed;
        // Braking or a crash, no more speed to gain, or long enough.
        if (s.speed > best - 2 && (s.time - bestTime < 3 || (s.speed > 15 && distance < QUARTER_MILE)) && t < 60) return false;
        Finish(mass);
        if (state != DONE || best < 60 / MPH) return true;
        // The same run goes on into the braking.
        state = BRAKING, lowest = s.speed, pullEnd = s.time;
        return false;
    }

private:
    std::vector<Sample> samples;
    double start = 0, bestTime = 0;
    float best = 0, mark = 0, twice = 0, mphTwice = 0, distance = 0;
    double seconds = 0, pullEnd = 0;
    float lowest = 0; // speed since the pull
    // Braking from a speed: when the car last fell through it, and how far it went since.
    struct Stop { float from; double since; float went; } stops[2] = {{100 / KMH, -1, 0}, {60 / MPH, -1, 0}};
    Sample last{};

    float Went(const Sample& s) const { return (float)(s.time - last.time) * (s.speed + last.speed) / 2; }

    // When the speed got to this one, between the last two samples. 0 when it hasn't.
    float Passed(const Sample& s, float speed) const {
        if (s.speed < speed) return 0;
        float part = s.speed > last.speed ? std::clamp((speed - last.speed) / (s.speed - last.speed), 0.0f, 1.0f) : 1;
        return (float)(last.time - start + (s.time - last.time) * part);
    }

    void Slowing(const Sample& s, float went) {
        for (Stop& stop : stops) {
            if (s.speed >= stop.from) stop.since = -1;
            else if (last.speed >= stop.from) {
                float part = (last.speed - stop.from) / (last.speed - s.speed);
                stop.since = last.time + (s.time - last.time) * part, stop.went = went * (1 - part);
            } else stop.went += went;
        }
        // No tyre does this: the car hit something.
        if (last.speed - s.speed > 45 * (float)(s.time - last.time) + 0.5f) crashed = true;
    }

    // True when the car stands, or isn't braking to a stop.
    bool Brake(const Sample& s) {
        seconds = s.time - start;
        Slowing(s, Went(s));
        last = s;
        lowest = std::min(lowest, s.speed);
        bool stands = s.speed < 0.5f;
        if (!stands && !crashed && s.speed < lowest + 1.5f && s.time - pullEnd < 25 && (stops[1].since < 0 || s.time - stops[1].since < BRAKE_LONGEST)) return false;
        if (stands && !crashed) {
            if (stops[0].since >= 0) result.brakeDistance = stops[0].went, result.brakeTime = (float)(s.time - stops[0].since);
            if (stops[1].since >= 0) result.mphBrakeDistance = stops[1].went, result.mphBrakeTime = (float)(s.time - stops[1].since);
        }
        state = DONE;
        return true;
    }
    bool crashed = false;

    void Finish(float mass) {
        result = live;
        result.mass = mass, result.redline = redline;
        result.topSpeed = best;
        // Without the slip check when that leaves nothing, as for a gearbox without fixed gears.
        for (bool check : {true, false}) {
            Pulls(mass, check);
            Build(result);
            if (result.valid || !result.gears.empty()) break;
        }
        if (!result.valid) result.gears.clear();
        // Wheels that spun on the spot aren't a run.
        state = live.to50 ? DONE : TOO_SHORT;
        stretches.clear();
        for (size_t i = 0; !result.valid && i < samples.size();) {
            size_t j = i;
            while (j < samples.size() && samples[j].gear == samples[i].gear && samples[j].shifting == samples[i].shifting) j++;
            int gear = samples[i].gear;
            if (!samples[i].shifting) stretches.push_back({gear, (int)(j - i), samples[i].speed, samples[j - 1].speed, LowRatio(i, j), gear > 0 && gear < 12 ? ratios[gear] : 0});
            i = j;
        }
        samples.clear();
    }

    // The revs for each m/s of these samples, near the lowest. 0 when there are too few.
    float LowRatio(size_t from, size_t to) const {
        std::vector<float> all;
        for (size_t k = from; k < to; k++) if (samples[k].speed > 3 && samples[k].rpm > 0) all.push_back(samples[k].rpm / samples[k].speed);
        if (all.size() < 5) return 0;
        std::sort(all.begin(), all.end());
        return all[all.size() / 10];
    }

    // Each gear's pull, up to the highest speed: what comes after is lifting off.
    void Pulls(float mass, bool checkSlip) {
        result.gears.clear();
        // Revs for each m/s without slip, by gear. The wheels can spin all through a low gear, so with the gearbox's ratios
        // known, the gear that slips least tells it for all.
        float grip[12] = {}, least = 0;
        for (size_t i = 0; checkSlip && i < samples.size();) {
            size_t j = i;
            while (j < samples.size() && samples[j].gear == samples[i].gear && !samples[j].shifting) j++;
            if (j == i) { i++; continue; }
            int gear = samples[i].gear;
            float low = LowRatio(i, j);
            if (gear > 0 && gear < 12 && ratios[gear] > 0 && low > 0 && (!least || low / ratios[gear] < least)) least = low / ratios[gear];
            i = j;
        }
        for (int gear = 1; gear < 12; gear++) grip[gear] = least * std::max(0.0f, ratios[gear]);
        for (size_t i = 0; i < samples.size();) {
            size_t j = i;
            while (j < samples.size() && samples[j].gear == samples[i].gear && !samples[j].shifting) j++;
            if (j == i) { i++; continue; }
            size_t from = i, to = j;
            i = j;
            int gear = samples[from].gear;
            if (gear < 1 || gear > 11) continue;
            double settled = samples[from].time + (from ? SETTLE : 0.0);
            while (from < to && samples[from].time < settled) from++;
            size_t peak = from;
            for (size_t k = from; k < to; k++) if (samples[k].speed > samples[peak].speed) peak = k;
            if (to <= from || peak <= from) continue;
            to = peak + 1;
            if (checkSlip) {
                // Only the last stretch without slip is kept.
                float most = (grip[gear] > 0 ? grip[gear] : LowRatio(from, to)) * SLIP;
                if (most <= 0) continue;
                size_t start = to;
                while (start > from && samples[start - 1].speed > 1 && samples[start - 1].rpm / samples[start - 1].speed <= most) start--;
                from = start;
            }
            if (to - from < 5) continue;
            auto curve = CurveOf(&samples[from], (int)(to - from), mass);
            if (curve.size() >= 2) result.gears.push_back({gear, curve});
        }
    }
};

} // namespace dyno
