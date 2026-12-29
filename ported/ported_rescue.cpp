// Player > Health & Abilities > Ambulance When You Die: you stay down, an ambulance or a helicopter comes, two medics treat you, you ride along
// and wake up at the nearest hospital.
//   RealDeath, Daimy (itzdaimy), e10dc70; the stretcher and Lucia's bed d9d6732 (MIT)   github.com/itzdaimy/RealDeath
// The licence is in licenses/ported/rescue.txt. Changed for this menu: its spawns, prompt, messages and mission check are ours; once you're back alive you are
// never killed again (a skip, or help that can't get to you, goes straight to the hospital); a hard time limit; our own switches are given back as they are.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool loading();
const char* current();
void gone(Entity e);
bool dry(const Vector3& at, float ground);
}  // namespace nocat::modes
namespace nocat::gearhint { void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); }
namespace player { void nocatClearStars(); }  // player.cpp

namespace nocat::ported_rescue {
namespace {
using modes::yes;
uint64_t g_now = 1000;  // milliseconds of play: it stands still while the game does
#include "ported_rescue_world.inl"
#include "ported_rescue_help.inl"
#include "ported_rescue_you.inl"

bool g_on = false, g_hospital = true;
int g_who = 0;          // 0 either, 1 the ambulance, 2 the helicopter
int g_health = 50;      // percent, once you're back up
uint64_t g_limit = 150000;  // ms from the call until you're on the way to the hospital, whatever happens

enum Step { kReady, kReviving, kDown, kRising, kRiding, kWaking, kLeftAlone, kCarried };
const char* const kStepNames[] = {"ready", "coming back to life", "lying there", "getting up", "riding along", "at the hospital", "the game's own respawn", "on the stretcher"};
Step g_step = kLeftAlone;
uint64_t g_since = 0, g_next = 0, g_calledAt = 0, g_heldSince = 0, g_missionAt = 0, g_modeAt = 0, g_nextLook = 0, g_blackSince = 0, g_cutAt = 0;
bool g_released = false, g_hadAmbulance = false, g_hadHelicopter = false, g_byHelicopter = false, g_arrived = false;
Spot g_fell;  // where you lay when the medics came
Ped g_me;  // whose rescue it is
Ambulance g_ambulance;
Helicopter g_helicopter;

void enter(Step s) {
    if (s != g_step) say(util::fmt("%s (+%.1f s)", kStepNames[s], g_calledAt ? double(g_now - g_calledAt) / 1000.0 : 0.0));
    g_step = s;
    g_since = g_now;
}
bool running() { return g_step != kReady && g_step != kLeftAlone; }
bool changing() {  // a save loads, the game switches characters
    return yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) || yes(vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull));  // GET_IS_LOADING_SCREEN_ACTIVE
}
bool helpHere() { return g_byHelicopter ? g_helicopter.here() : g_ambulance.here(); }
bool treated() { return g_byHelicopter ? g_helicopter.treated() : g_ambulance.treated(); }
bool helpOver() { return g_byHelicopter ? g_helicopter.over() : g_ambulance.over(); }

// Everything put back at once, wherever it was. You're on your feet again after it.
void stop(const char* why) {
    if (running()) say(util::fmt("stopped: %s", why));
    if (g_step == kReviving) safe(g_me, false);
    if (g_step == kRiding || g_step == kCarried) safe(g_me, false);
    g_stretcher.stop();
    g_ride.stop();
    g_admission.stop();
    g_down.letGo();
    g_truce.end();
    g_ambulance.dismiss();
    g_helicopter.dismiss();
    g_fade.in(500);
    g_heldSince = g_cutAt = 0;
    g_calledAt = 0;
    enter(kLeftAlone);
}

const char* whyNot(const Ped& me) {
    if (weatherfix::missionNow() < 0) return "missions can't be told apart on this game version";
    if (weatherfix::missionNow() == 1 || (g_missionAt && g_now - g_missionAt < 3000)) return "a mission is running";
    if (modes::current() || (g_modeAt && g_now - g_modeAt < 3000)) return "a game mode is running";
    if (::player::state().god) return "God Mode is on";
    if (noclip::active() || freecam::active() || spooner::active() || teleport::busy()) return "you're flying around";
    if (game::transformed() || animals::controlling()) return "you're someone else";
    if (changing() || modes::loading()) return "a loading screen";
    if (ENTITY::GET_ENTITY_SUBMERGED_LEVEL(me) > 0.5f || yes(PED::IS_PED_SWIMMING(me))) return "you're in water";
    return nullptr;
}
bool callAmbulance(bool anyway = false) {  // anyway: the one you picked can't come
    if ((g_who == 2 && !anyway) || std::exchange(g_hadAmbulance, true) || !g_ambulance.call(g_me)) return false;
    g_byHelicopter = g_arrived = false;
    return true;
}
bool callHelicopter(bool anyway = false) {
    if ((g_who == 1 && !anyway) || std::exchange(g_hadHelicopter, true) || !g_helicopter.call(g_me)) return false;
    g_byHelicopter = true;
    g_arrived = false;
    return true;
}
bool callHelp() {
    g_hadAmbulance = g_hadHelicopter = false;
    if (roadWithin(at(g_me), 100.f)) return callAmbulance() || callHelicopter() || callHelicopter(true);
    return callHelicopter() || callAmbulance() || callHelicopter(true);
}
void bringBack() {
    PED::RESURRECT_PED(g_me);
    safe(g_me, true);
    g_next = g_now + 500;
}
void begin(const Ped& me) {
    g_me = me;
    if (const char* why = whyNot(me)) { say(util::fmt("the game's own respawn: %s", why)); return enter(kLeftAlone); }
    g_stretcher.stop();
    g_admission.stop();
    g_truce.end();
    g_ambulance.dismiss();
    g_helicopter.dismiss();
    g_made.clear();
    if (!callHelp()) say("nobody can come here");  // you still wake up at the hospital (lying, helpOver)
    g_calledAt = g_now;
    g_cutAt = 0;
    enter(kReviving);
    bringBack();
}
void toHospital(const char* why) {
    say(why);
    const Spot fell = g_arrived ? g_fell : Spot{at(g_me), game::heading(g_me), false};
    g_stretcher.stop(true);
    g_ride.finish();
    g_down.letGo(true);
    g_truce.until = 0;
    g_admission.start(g_me, nearest(fell.p), fell, g_health, [] { g_ambulance.dismiss(); g_helicopter.dismiss(); });
    enter(kWaking);
}
bool skipHeld() {
    if (ui::isOpen() || ui::textInputActive()) return false;
    util::Pad p{};
    return (util::padState(&p) && (p.buttons & 0x2000)) || ui::keyDown(VK_BACK);
}
bool skipped() {  // held for a second; what was held when you went down doesn't count
    if (!skipHeld()) { g_heldSince = 0; g_released = true; return false; }
    if (!g_released) return false;
    if (!g_heldSince) g_heldSince = g_now;
    if (g_now - g_heldSince < 1000) return false;
    g_heldSince = 0;
    g_released = false;
    return true;
}
void draw() {
    if ((g_step != kDown && g_step != kRiding && g_step != kCarried) || g_now - g_since < 600 || ui::hidden() || ui::isOpen()) return;
    static const char* const kCircle_[3] = {"B", "CIRCLE", "A"};
    const char* what = g_step == kRiding ? "On the way to the hospital" : g_step == kCarried ? (g_byHelicopter ? "The medics take you to the helicopter" : "The medics take you to the ambulance") : helpHere() ? "The medics are here" : g_byHelicopter ? "A helicopter is on its way" : "An ambulance is on its way";
    gearhint::bar(what, {{ui::usingPad() ? kCircle_[std::clamp(util::padFamily(), 0, 2)] : "BACKSPACE", "Hold to skip"}});
    if (!g_heldSince) return;
    const float w = ui::PX(220.f), y = 1.f - ui::PY(88.f);
    ui::rect(0.5f - w / 2, y, w, ui::PY(5.f), 0x0B0B10D8u);
    ui::rect(0.5f - w / 2, y, w * std::clamp(float(g_now - g_heldSince) / 1000.f, 0.f, 1.f), ui::PY(5.f), ui::accent());
}
void rideAlong() {
    g_ride.start(g_me, [](const Ped& p, int seat) { return g_byHelicopter ? g_helicopter.takeAlong(p, seat) : g_ambulance.takeAlong(p, seat); });
    enter(kRiding);
}
// A medic found no way to you: the screen goes black for a moment, and they and the stretcher are with you when it's back.
bool cut() {
    const Crew c = g_byHelicopter ? g_helicopter.crewNow() : g_ambulance.crewNow();
    if (!helpHere()) { if (std::exchange(g_cutAt, 0)) g_fade.in(500); return false; }
    if (!g_cutAt) {
        if ((!c.pusher->lost && !c.helper->lost) || g_stretcher.arriving()) return false;
        g_cutAt = g_now;
        g_fade.out(300);
    }
    if (!Fade::black() && g_now - g_cutAt < 1500) return true;
    const bool stretcher = g_stretcher.busy();
    const float way = stretcher ? g_stretcher.beThere() : headingTo(at(g_me), at(c.car));
    if (!stretcher) c.pusher->bringTo(g_me, way - kPi / 2);
    c.helper->bringTo(g_me, way + kPi / 2);
    say("the medics are with you after a moment of black");
    g_cutAt = 0;
    g_fade.in(500);
    return true;
}
void lying() {
    if (dead(g_me)) return stop("you died again");
    if (skipped()) return toHospital("skipped");
    if ((helpHere() || treated()) && !std::exchange(g_arrived, true)) {
        g_fell = {at(g_me), game::heading(g_me), false};
        if (g_hospital) g_stretcher.start(g_byHelicopter ? g_helicopter.crewNow() : g_ambulance.crewNow(), g_me);
    }
    if (g_now - g_calledAt <= g_limit && cut()) return g_truce.update();
    if (treated()) {
        if (!g_hospital) { g_stretcher.stop(); g_down.getUp(g_health); return enter(kRising); }
        if (g_stretcher.ready()) { g_stretcher.carry(); return enter(kCarried); }
        if (!g_stretcher.busy()) return rideAlong();  // it didn't come: straight into the back
    }
    if (g_now - g_calledAt > g_limit) return toHospital("it took too long");
    if (!g_byHelicopter && g_who != 1 && g_ambulance.takingLong() && !std::exchange(g_hadHelicopter, true)) g_helicopter.call(g_me);  // the ambulance goes on trying until a place to land is found
    if (!g_byHelicopter && (g_helicopter.looking() || g_helicopter.coming_())) {
        if (g_ambulance.here()) g_helicopter.dismiss();
        else if (g_helicopter.coming_()) {
            say("the ambulance takes too long, a helicopter comes instead");
            g_byHelicopter = true;
            g_arrived = false;
            return g_ambulance.callOff();
        } else if (helpOver()) return g_truce.update();
    }
    if (helpOver()) {
        g_stretcher.stop();
        if (g_byHelicopter ? !g_helicopter.flew && callAmbulance(true) : callHelicopter(true)) return;
        util::toast(g_byHelicopter ? "The helicopter couldn't get to you" : "The ambulance couldn't get to you");
        return toHospital("nobody could get to you");
    }
    g_truce.update();
}
void step() {
    switch (g_step) {
    case kReady: {
        const Ped me = game::me();
        if (g_on && me.valid() && dead(me)) begin(me);
        return;
    }
    case kReviving:
        if (!dead(g_me)) {
            if (seated(g_me)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g_me, FALSE, FALSE);
            setHealth(g_me, g_health);
            g_down.start(g_me);
            g_truce.start(g_me);
            g_heldSince = 0;
            g_released = false;
            return enter(kDown);
        }
        if (g_now - g_since > 4000) return stop("coming back to life didn't work");
        if (g_now >= g_next) bringBack();
        return;
    case kDown: return lying();
    case kCarried:
        if (dead(g_me)) return stop("you died again");
        if (skipped()) g_stretcher.hurry = true;
        g_truce.update();
        if (g_stretcher.step == Stretcher::kAway) return stop("the stretcher is gone");
        if (g_now - g_since > 45000) return toHospital("the stretcher took too long");
        if (g_stretcher.step != Stretcher::kOver) return;
        if (g_stretcher.hurry) return toHospital("skipped");
        g_stretcher.finish();
        return rideAlong();
    case kRiding:
        if (skipped()) g_ride.hurry = true;
        g_ride.update();
        g_truce.update();
        if (g_ride.step == Ride::kOver) return toHospital("the ride is over");
        if (g_now - g_since > 30000) return toHospital("the ride took too long");
        return;
    case kWaking:
        g_truce.update();
        if (g_admission.step >= Admission::kLying && !g_truce.until) g_truce.until = g_now + 20000;  // left alone a little longer
        if (g_now - g_since > 60000) g_admission.stop();
        if (g_admission.busy()) return;
        if (!g_truce.until) g_truce.until = g_now + 20000;
        g_down.letGo();
        g_blackSince = g_now;
        return enter(kReady);
    case kRising:
        if (g_down.busy()) return;
        g_truce.end();
        return enter(kReady);
    case kLeftAlone: {
        const Ped me = game::me();
        if (me.valid() && game::exists(me) && !dead(me) && !modes::loading()) enter(kReady);
        return;
    }
    }
}
}  // namespace

void unload() {  // no frame comes after this one
    stop("the menu goes away");
    g_fade.in(0);
    allNow();
}

void install() {
    util::onPluginUnload(&unload);
    int page = -1;
    for (int m = 0; m < ui::menuCount() && page < 0; ++m) if (ui::get(m).title == "Health & Abilities") page = m;
    if (page < 0) return util::log("ported_rescue: no page Health & Abilities");
    ui::get(page)
        .toggle("Ambulance When You Die", &g_on, "Medics come for you and you wake up at the hospital. Off during missions and game modes, and with God Mode on.", [] { if (!g_on) stop("switched off"); })
        .list("Who Comes", &g_who, {"Ambulance or Helicopter", "Ambulance", "Helicopter"}, "The first one sends a helicopter when you're far from a road or the ambulance is stuck. If the one you pick can't come, the other does.")
        .toggle("Ride to the Hospital", &g_hospital, "The medics push you to the ambulance on a stretcher and you ride along. Off: you get up where you died.")
        .integer("Health After", &g_health, 10, 100, 10, "%d%%", "How much health you have when you're back up.");
}

void tick(double now) {
    static double s_last = 0;
    const double dt = std::clamp(now - s_last, 0.0, 0.25);
    s_last = now;
    if (!g_on && !running() && g_things.empty() && !g_truce.on()) return;
    g_now += uint64_t(dt * 1000.0 + 0.5);
    thingsTick();
    const Ped me = game::me();
    const bool mode = modes::current() != nullptr;
    if (mode) g_modeAt = g_now;
    if (g_now >= g_nextLook) { g_nextLook = g_now + 500; if (weatherfix::missionNow() == 1) g_missionAt = g_now; }
    if (running() || g_truce.on() || g_ambulance.car().valid() || g_helicopter.car().valid()) {
        const char* why = !me.valid() || !game::exists(me) || ((running() || g_truce.on()) && !(me == g_me)) ? "you're someone else now" : changing() ? "the game loads"
                          : g_missionAt == g_now ? "a mission began" : mode ? "a game mode began" : teleport::busy() && running() ? "you teleported away" : nullptr;
        if (why) return stop(why);
    }
    if (g_blackSince && g_now - g_blackSince > 4000) {  // still black well after we asked for the picture: the game's own fade is on it
        g_blackSince = 0;
        if (Fade::black()) say("the screen is still black, and not by us");
    }
    g_ambulance.update();
    g_helicopter.update();
    g_down.update();
    g_stretcher.update();
    g_admission.update();
    if (!running()) g_truce.update();
    step();
    draw();
}

void off() {
    g_on = false;
    stop("everything off");
}
}  // namespace nocat::ported_rescue
