// The skybase: Cal on the sofa with the pad in both hands. The game has somebody play a console himself (the dealer's flat, its scene dealer_activities): these are
// its clips that begin and end in the same pose, the whole body in them, sitting. No scenario runs beside them: its own pose would cover them. The clip's own seat
// is 0.36 m over the point the game puts somebody on: measured on his bones (skybase_cal), taken off in calStarts, and its pad lies in PH_R_Hand without any offset, between the two hands. Played as Nails Here plays its clip
// (native_wardrobe.cpp, clipPlay). When the game doesn't play them he sits without the pad. Included by ported_skybase_lounge2.inl.
struct PadClip { uint32_t clip; float secs; const char* what; };
constexpr PadClip kPadClips[] = {{0x18F46F29u, 10.f, "back"}, {0x7980986Bu, 7.5f, "forward"}, {0x1A70702Au, 10.f, "aside"}};
struct CalPlays { Object pad{}; double next = 0, since = 0, seen = 0, again = 0, began = 0; int at = 0, forced = -1, failed = 0; bool on = false; } g_cal;
uint32_t padDict() { static const uint32_t s = util::joaat("scripted@contact@deal_aprt@ig1_activity_gaming"); return s; }
bool padClipsOk() { return game::nativeOk(0xB818030E885E113Aull) && game::nativeOk(0x54F86920946442C7ull) && g_cal.failed < 3; }
bool padIn() { return !padClipsOk() || yes(STREAMING::HAS_ANIM_DICT_LOADED(int(padDict()))); }
void padAsk() { if (!padIn()) STREAMING::REQUEST_ANIM_DICT(int(padDict())); }
void padClip(const Ped& p, uint32_t clip, float blend) {
    alignas(16) static uint8_t s_blocks[4][0x100];
    static int s_next = 0;
    uint8_t* b = s_blocks[s_next++ & 3];
    memset(b, 0, 0x100);
    const auto put = [b](int at, auto v) { memcpy(b + at, &v, sizeof v); };
    put(0x08, padDict()), put(0x0C, clip), put(0x14, 1.0f), put(0x18, 1.0f), put(0x20, blend), put(0x24, blend);
    put(0x28, int32_t(-1)), put(0x50, -1.0f);
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<uint64_t>(b));
}
void padBackDown() {  // onto the table
    if (!g_cal.pad.valid()) return;
    if (game::exists(g_cal.pad)) {
        ENTITY::DETACH_ENTITY(g_cal.pad, FALSE, TRUE), ENTITY::FREEZE_ENTITY_POSITION(g_cal.pad, TRUE);
        for (const ThingRow& t : kThings) if (t.part == kCalPad) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_cal.pad, toWorld(from(t.place, t.x, t.y, 0.45f)), FALSE, FALSE, FALSE, -1.0f);
    }
    g_cal.pad = Object{};
}
void calGone() { padBackDown(), g_cal = CalPlays{}; }
bool calPlays() { return g_cal.on; }
bool padOn(const Ped& p) {  // whichever of them: one blends into the next
    for (const PadClip& c : kPadClips) if (yes(ENTITY::IS_ENTITY_PLAYING_ANIM(p, int(padDict()), int(c.clip), 3))) return true;
    return false;
}
void calNext(const Ped& p, double now, float blend) {
    g_cal.at = g_cal.forced >= 0 ? g_cal.forced : g_l2.busy == kGames ? 1 : 0;  // you play: he leans in
    padClip(p, kPadClips[g_cal.at].clip, blend);
    g_cal.next = now + kPadClips[g_cal.at].secs - blend;
}
bool calStarts(double now) {
    g_cal.on = false;
    const Guest& g = g_guests[kCal];
    if (!g.p.valid() || !padClipsOk() || g.step > 0) return false;
    if (!padIn()) { padAsk(); return false; }
    const GuestRow& row = rowOf(g);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.p, toWorld(from(row.place, row.seat[0], row.seat[1] - 0.04f, row.seat[2] - 0.34f)), FALSE, FALSE, FALSE, -1.0f), ENTITY::SET_ENTITY_HEADING(g.p, facing(yawOf(g, true)));
    ENTITY::FREEZE_ENTITY_POSITION(g.p, TRUE);
    calNext(g.p, now, 0.f);
    g_cal.on = true, g_cal.since = g_cal.began = now, g_cal.seen = 0;
    return true;
}
void calTick(double now) {
    Guest& g = g_guests[kCal];
    if (!calHere()) { if (g_cal.pad.valid()) padBackDown(); g_cal.on = false; return; }
    if (!g_cal.on) {  // the clips came after him: once they are in, he takes the pad
        if (g_cal.pad.valid()) padBackDown();
        if (!padClipsOk() || g.step > 0) return;
        if (padIn()) { if (now - g.began > 1.0) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.p, FALSE, FALSE), calm(g.p), guestDoes(g, now); }
        else { static double s_ask = 0; if (now > s_ask || s_ask - now > 2.0) s_ask = now + 0.5, padAsk(); }
        return;
    }
    if (padOn(g.p)) g_cal.seen = now;
    else if (now - g_cal.since > 0.6 && now - g_cal.seen < 4.0) { if (now - g_cal.again > 0.6) g_cal.again = now, calNext(g.p, now, 0.1f); }  // a round of it didn't take: again at once
    if (now - g_cal.since > 1.0 && now - std::max(g_cal.seen, g_cal.began) > 4.0) {  // not in the pose at all: no pad in the air then
        util::log("skybase: Cal: the clip %08X doesn't play, time %d", kPadClips[g_cal.at].clip, ++g_cal.failed);
        padBackDown(), g_cal.on = false;
        ENTITY::FREEZE_ENTITY_POSITION(g.p, FALSE), TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.p, FALSE, FALSE), calm(g.p), guestDoes(g, now);
        return;
    }
    if (!g_cal.pad.valid() && padOn(g.p)) if (const Object o = piece2(kCalPad); o.valid() && game::exists(o)) {
        const int bone = PED::GET_PED_BONE_INDEX(g.p, int(util::joaat("PH_R_Hand")));
        ENTITY::ATTACH_ENTITY_TO_ENTITY(o, g.p, bone, v3(0, 0, 0), v3(0, 0, 0), FALSE, FALSE, FALSE, FALSE, 2);
        g_cal.pad = o;
        util::log("skybase: Cal has the pad (hand %d, on it %d)", bone, yes(ENTITY::IS_ENTITY_ATTACHED(o)));
    }
    const bool other = g_cal.forced < 0 && g_cal.at != (g_l2.busy == kGames ? 1 : 0);  // you begin or stop: at once
    if (other || now > g_cal.next || g_cal.next - now > 11.0) calNext(g.p, now, 0.5f), g_cal.since = now;
}
