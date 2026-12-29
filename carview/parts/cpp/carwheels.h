// carwheels.h: how a car stands. The size of each wheel, where it goes with the car's ride height, spacing and camber,
// how the suspension follows it, and the body's height and tilt over the ground. In glTF's axes (carmodel.h).
// A port of our wheels.py, linkage.py and scene.py; the size rules are vicerpf's (src/vehicle.rs,
// MIT). Which part goes on which wheel (rear-only slots by Priority) is carbuild.h's `better`, owned by render/parts.
// To change a measured rule, change its function here: rideHeight, heightSteps, tuneMetres, sizeWheel, Linkage, place, stand, follow.
#pragma once
#include "carmodel.h"
#include "vehmeta.h"

namespace carwheels {
using carmodel::Placement; using vehmeta::Hash; using vehmeta::joaat;

struct Stance {  // what a car's parts say about its wheels
    std::vector<vehmeta::Record> sizes; double rimFront = 0, rimRear = 0, rimMiddle = 0, discPart = 0.7;  // discPart: the disc's radius as a part of the rim's
    double lowerFront = 0, lowerRear = 0, tuneLower = 0;                                                    // steps of the height slots (14: 'Height 14', -4: 'Height 34'), and metres the tuning slot adds
};
struct Wheel {
    std::string corner; bool front = false, middle = false, left = false;                                   // corner: lf, rr, lm1...
    double tyreRadius = 0, rimRadius = 0, width = 0, rimWidth = 0, out = 0, camber = 0, rimOffset = 0;      // metres, radians (the top in)
    double lean = 0, restCamber = 0, rise = 0;                                                             // what the suspension adds, what the model has, metres above its place in the model
    Placement hub;                                                                                         // the wheel's centre and lean, in the body's space
    Placement brakes;                                                                                      // from the hub to where the disc and caliper sit
};

// ---- Ride height ----
// Measured in the game at a stock Sultan's wheel bones: metres the wheel's centre stands above its place in the model
// file, for so many steps lower. It ends on the bump stops.
inline double between(const double* x, const double* y, int n, double at) {
    if (at <= x[0]) return y[0];
    for (int i = 1; i < n; ++i) if (at <= x[i]) return y[i - 1] + (y[i] - y[i - 1]) * (at - x[i - 1]) / (x[i] - x[i - 1]);
    return y[n - 1];
}
inline double rideHeight(const Stance& s, bool front) {
    static const double steps[] = {-30, -28, -25, -22, -19, -16, -13, -10, -7, -4, -1, 0, 1, 4, 7, 10, 13, 16, 19, 22, 25, 28, 30};
    static const double ahead[] = {-.225, -.219, -.207, -.193, -.177, -.158, -.140, -.121, -.100, -.074, -.052, -.021, -.007, .022, .057, .095, .117, .149, .174, .187, .189, .192, .193};
    static const double behind[] = {-.230, -.222, -.210, -.197, -.181, -.163, -.143, -.119, -.093, -.064, -.028, -.021, -.011, .023, .058, .091, .122, .144, .147, .150, .154, .155, .155};
    // the tuning slot's metres go on after the height slot's (measured, so already held by the bump stops): checked on the
    // user's Raiden (Height 24 + Engine Tune 36), whose wheels stood 8.6 cm too high with the metres taken as height steps
    return between(steps, front ? ahead : behind, 23, front ? s.lowerFront : s.lowerRear) + s.tuneLower;
}
// The height slots hold 60 parts in order: 'Height 1' to 30 lower the car, 31 to 60 lift it.
inline double heightSteps(int place) { return place < 0 ? 0 : place < 30 ? place + 1 : -(place - 29); }
// The tuning slot moves the car too; metres lower, measured at some of its 60 parts, by their place in the slot. Parts
// between two measured ones are taken between; the first eight and the last twenty-nine were measured, the rest not.
inline double tuneMetres(int place) {
    static const double low[] = {0, 2, 7}, lowBy[] = {.010, .032, .087}, high[] = {31, 37, 44, 59}, highBy[] = {-.022, -.077, -.131, -.205};
    return place >= 0 && place <= 7 ? between(low, lowBy, 3, place) : place >= 31 ? between(high, highBy, 4, place) : 0;
}

// ---- Sizes ----
// The game starts from the car's rim and the wheel's bound and takes each size record for the axle in turn: `adds` ones
// add to what is there, the others replace it.
inline bool sizeWheel(const Stance& s, const carmodel::Bound& bound, Wheel* w) {
    enum : Hash { mFor = 0xBA434B0E, mAxle = 0xA12D16C3, mAdds = 0x0341FF8F, mRim = 0xAF61C6DA, mRimPart = 0x3D37E0DF, mTyre = 0x50A76E0E, mWidth = 0x96BEECA0, mOut = 0x161B797E, mOut2 = 0x534C819F, mCamber = 0x9C11C059, mRimOffset = 0x44028028 };
    double rim = w->middle && s.rimMiddle > 0 ? s.rimMiddle : w->front ? s.rimFront : s.rimRear, tyre = bound.radius, width = 2.0 * bound.halfWidth, rimWidth = width, part = 0, more = 0;
    for (const vehmeta::Record& q : s.sizes) {
        const uint32_t axle = q.u32(mAxle); const bool ours = axle == 3 || (axle == 0 && w->front) || (axle == 1 && w->middle) || (axle == 2 && !w->front && !w->middle);
        if (!ours || q.u32(mFor)) continue;
        const bool adds = q.flag(mAdds);
        auto step = [&](double have, Hash m) { const double v = q.f32(m), n = adds ? have + v : v; return n ? n : have; };  // a size never becomes 0
        auto shift = [&](double have, Hash m) { const double v = q.f32(m); return adds ? have + v : v ? v : have; };
        rim = step(rim, mRim); tyre = step(tyre, mTyre);
        if (const double v = q.f32(mRimPart); adds) more += v; else if (v > 0) part = v;
        if (const double n = step(width, mWidth); n != width) { rimWidth = width > 0 ? n * rimWidth / width : 0; width = n; }
        w->out = shift(shift(w->out, mOut), mOut2); w->camber = shift(w->camber, mCamber); w->rimOffset = shift(w->rimOffset, mRimOffset);
    }
    if (part > 0) rim = part * tyre;
    if (more) rim = (std::max)(more * tyre + rim, 0.0);
    auto clamp = [](double v, double lo, double hi) { return (std::min)((std::max)(v, lo), hi); };
    w->rimRadius = clamp((std::min)(rim, .99 * tyre), .04, 4.99); w->tyreRadius = clamp(tyre, .05, 5); w->width = width; w->rimWidth = rimWidth;
    return width > 0 && rimWidth > 0 && std::isfinite(rim + tyre + width);
}

// ---- Suspension ----
// Across the car, an arm turns about its inner end and carries the upright, whose top follows a second arm or points at
// a fixed strut top. Where the wheel's centre goes, and how far it leans in, when it stands at the height `y`.
class Linkage {
    struct P { double x, y; }; P arm{}, foot{}, top{}, upper{}, centre{}; bool twoArms = false;
    static double angle(P a, P b) { return std::atan2(b.y - a.y, b.x - a.x); }
    static double distance(P a, P b) { return std::hypot(b.x - a.x, b.y - a.y); }
    bool pose(double swing, P* c, double* lean) const {
        const double length = distance(arm, foot), h = distance(foot, top); const P b{arm.x + length * std::cos(swing), arm.y + length * std::sin(swing)}; P t = top;
        if (twoArms) {  // where the upright's circle meets the upper arm's, on the side it starts on
            const double r = distance(upper, top), d = distance(b, upper), a = d > 0 ? (h * h - r * r + d * d) / (2 * d) : 0, k = h * h - a * a; if (d <= 0 || k <= 0) return false;
            const P e{(upper.x - b.x) / d, (upper.y - b.y) / d}; double best = 1e9;
            for (const double side : {1.0, -1.0}) { const P q{b.x + a * e.x - side * std::sqrt(k) * e.y, b.y + a * e.y + side * std::sqrt(k) * e.x}; if (const double off = std::hypot(q.x - b.x - top.x + foot.x, q.y - b.y - top.y + foot.y); off < best) best = off, t = q; }
        }
        *lean = angle(b, t) - angle(foot, top); const double x = centre.x - foot.x, y = centre.y - foot.y;
        *c = {b.x + std::cos(*lean) * x - std::sin(*lean) * y, b.y + std::sin(*lean) * x + std::cos(*lean) * y}; return true;
    }
public:
    bool found = false;
    bool strut() const { return found && !twoArms; }  // an upright that points at a fixed strut top: no upper arm
    Linkage(const carmodel::Model& body, const std::string& corner, bool left) {
        auto at = [&](const char* name, P* p) { const int i = body.bone(joaat((name + corner).c_str())); if (i < 0) return false; const Placement& q = body.bones[i].place; *p = {left ? -q.t[0] : q.t[0], q.t[1]}; return true; };
        found = at("link_lwr_lookat_", &arm) && at("link_mid_lookat_", &foot) && at("link_mid_target_", &top) && at("camber_", &centre); twoArms = at("link_upr_lookat_", &upper);
    }
    bool place(double y, double* x, double* lean) const {
        if (!found) return false;
        const double start = angle(arm, foot); double off = 1e9;
        for (int i = 0; i <= 2200; ++i) { P c; double l; if (pose(start - .95 + 1.9 * i / 2200, &c, &l) && std::fabs(l) < .7 && std::fabs(c.y - y) < off) { off = std::fabs(c.y - y); *x = c.x; *lean = l; } }
        return off < .004;
    }
};

// ---- Every wheel of the body ----
inline std::vector<Wheel> place(const carmodel::Model& body, const Stance& s) {
    struct Known { Hash bone; bool front, middle; };  // the executable's table of wheels (vicerpf); the second ones of a pair are beside the first
    static const Known known[] = {{0xC5632281, true, false}, {0x07F7A965, true, false}, {0x65A722CD, false, true}, {0xAD5C9421, false, true}, {0x545B8036, false, true}, {0xA9030B6E, false, true}, {0xCA346BE2, false, true}, {0xF73DA7E2, false, true},
        {0x6512E1D6, false, false}, {0x638BE088, false, false}, {0x88B5E8A1, true, false}, {0xA958D516, true, false}, {0xB4E550F6, false, true}, {0xEE7AEA12, false, true}, {0xDC019F9E, false, true}, {0xFC09D10A, false, true}, {0xDEED17E0, false, true}, {0x9F170E47, false, true},
        {0x8E1FD1C6, false, false}, {0xBB2CA178, false, false}, {0x3A629B75, false, false}, {0x931BA397, false, false}};
    std::vector<Wheel> out;
    for (const Known& k : known) {
        const int bone = body.bone(k.bone); const auto bound = body.bounds.find(k.bone); if (bone < 0 || bound == body.bounds.end()) continue;
        const Placement& rest = body.bones[bone].place; const std::string& name = body.bones[bone].name; Wheel w;
        w.corner = name.size() > 6 ? name.substr(6) : name; w.front = k.front; w.middle = k.middle; w.left = rest.t[0] < 0; if (!sizeWheel(s, bound->second, &w)) continue;
        const double side = w.left ? -1 : 1; double x = std::fabs(rest.t[0]);
        w.rise = rideHeight(s, w.front); const double y = rest.t[1] + w.rise; const Linkage link(body, w.corner, w.left);
        if (!link.place(y, &x, &w.lean)) x = std::fabs(rest.t[0]), w.lean = 0;
        if (link.strut()) w.lean = 0;  // measured in the game: a strut wheel keeps the parts' camber as it goes down (wheels.py); the rear's arms do lean it
        w.restCamber = std::asin((std::min)((std::max)(-side * rest.m[0][1], -1.0), 1.0));
        Placement turn = rest; turn.t[0] = turn.t[1] = turn.t[2] = 0;
        w.hub = carmodel::moved(side * (x + w.out), y, rest.t[2]) * carmodel::turnedAbout(0, 0, 1, side * (w.camber + w.lean)) * turn;
        if (const int hub = body.bone(joaat(("hub_" + w.corner).c_str())); hub >= 0) {
            double back[3][3]; rest.inverse3(back); double d[3]; for (int i = 0; i < 3; ++i) d[i] = body.bones[hub].place.t[i] - rest.t[i];
            w.brakes = carmodel::moved(back[0][0] * d[0] + back[0][1] * d[1] + back[0][2] * d[2], back[1][0] * d[0] + back[1][1] * d[1] + back[1][2] * d[2], back[2][0] * d[0] + back[2][1] * d[1] + back[2][2] * d[2]);
        }
        out.push_back(std::move(w));
    }
    return out;
}
// The body over the ground (y = 0): lifted and tilted so that every tyre stands on it. As the game does, a wheel stands
// as a thin disc, so a cambered tyre's inner shoulder is in the ground.
inline Placement stand(const std::vector<Wheel>& wheels) {
    double y[2] = {}, z[2] = {}, most = 0; int n[2] = {};
    for (const Wheel& w : wheels) { const double foot = w.tyreRadius * std::cos(w.camber + w.lean + w.restCamber); const int k = w.front ? 0 : 1; y[k] += w.hub.t[1] - foot; z[k] += w.hub.t[2]; ++n[k]; most = (std::max)(most, foot - w.hub.t[1]); }
    if (!n[0] || !n[1]) return carmodel::moved(0, most, 0);
    for (int k = 0; k < 2; ++k) y[k] /= n[k], z[k] /= n[k];
    const double pitch = std::atan2(y[0] - y[1], z[1] - z[0]); Placement p = carmodel::turnedAbout(1, 0, 0, -pitch);
    p.t[1] = -(p.m[1][1] * y[0] + p.m[1][2] * z[0]); return p;
}
// How each of the body's bones moves with the wheels (identity for all but the suspension's): the hub follows its wheel,
// the arms turn from their inner ends to where their outer ends went.
inline std::vector<Placement> follow(const carmodel::Model& body, const std::vector<Wheel>& wheels) {
    std::vector<Placement> move(body.bones.size());
    auto lower = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; };
    auto find = [&](const std::string& name) { return body.bone(joaat(name.c_str())); };
    for (const Wheel& w : wheels) {
        const std::string tail = "_" + w.corner; const int camber = find("camber" + tail); if (camber < 0) continue;
        const Placement& at = body.bones[camber].place; const Placement up = carmodel::moved(w.hub.t[0] - at.t[0], w.hub.t[1] - at.t[1], w.hub.t[2] - at.t[2]);
        const Placement hub = carmodel::moved(w.hub.t[0], w.hub.t[1], w.hub.t[2]) * carmodel::turnedAbout(0, 0, 1, (w.left ? -1 : 1) * (w.camber + w.lean)) * carmodel::moved(-at.t[0], -at.t[1], -at.t[2]);
        std::vector<char> under(body.bones.size()); std::vector<std::string> names; for (const auto& b : body.bones) names.push_back(lower(b.name));
        auto ends = [&](const std::string& s) { return s.size() > tail.size() && !s.compare(s.size() - tail.size(), tail.size(), tail); };
        for (size_t i = 0; i < names.size(); ++i) {
            if (ends(names[i])) for (const char* k : {"link_lwr_target", "link_upr_target", "link_01_target", "link_02_target", "driveshaft_target", "shock_01_female_target", "shock_02_female_target", "wheel_turn"}) if (!names[i].compare(0, strlen(k), k)) move[i] = up;
            under[i] = int(i) == camber || (body.bones[i].parent >= 0 && under[body.bones[i].parent]); if (under[i]) move[i] = hub;
        }
        for (const char* k : {"link_lwr", "link_upr", "link_01", "link_02", "driveshaft"}) {
            const int a = find(k + ("_lookat" + tail)), b = find(k + ("_target" + tail)); if (a < 0 || b < 0) continue;
            const double* o = body.bones[a].place.t; double from[3], to[3], moved[3], l0 = 0, l1 = 0; move[b].apply(body.bones[b].place.t, moved);
            for (int i = 0; i < 3; ++i) { from[i] = body.bones[b].place.t[i] - o[i]; to[i] = moved[i] - o[i]; l0 += from[i] * from[i]; l1 += to[i] * to[i]; }
            l0 = std::sqrt(l0); l1 = std::sqrt(l1); if (l0 < 1e-4 || l1 < 1e-4) continue;
            for (int i = 0; i < 3; ++i) from[i] /= l0, to[i] /= l1;
            const double axis[3] = {from[1] * to[2] - from[2] * to[1], from[2] * to[0] - from[0] * to[2], from[0] * to[1] - from[1] * to[0]}, s = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]), c = from[0] * to[0] + from[1] * to[1] + from[2] * to[2];
            const Placement turn = s > 1e-9 ? carmodel::turnedAbout(axis[0] / s, axis[1] / s, axis[2] / s, std::atan2(s, c)) : Placement{}; Placement stretch;
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) stretch.m[i][j] = (i == j) + (l1 / l0 - 1) * from[i] * from[j];
            move[a] = carmodel::moved(o[0], o[1], o[2]) * turn * stretch * carmodel::moved(-o[0], -o[1], -o[2]);
        }
        for (const char* k : {"link_mid_lookat", "wheel_turn", "shock_01_male_lookat", "shock_02_male_lookat", "spacer_driveshaft", "anti_roll_bar_link_lookat", "steer_male_lookat"}) if (const int i = find(k + tail); i >= 0) move[i] = up;
    }
    return move;
}
}  // namespace carwheels
