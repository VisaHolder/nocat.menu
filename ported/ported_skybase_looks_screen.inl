// The skybase's barber and tattooist: the game's own menus of the barber, the nail salon and the tattoo parlour, opened where you stand. Appended to
// native_wardrobe.cpp after _store.inl. Opening them is Barber Here / Nails Here / Tattoo Here as they are (setHereKind, barberHere): the game's own screens with
// its camera, its preview outfit and its lists, prices 0 while one is open. New here is only: what state it is in, and closing it from outside.
namespace nativeWardrobe {
bool looksOpen(int what, std::string* why) {  // worker fiber, on foot. what: 0 hair, beard and makeup, 1 nails, 2 tattoos, piercings and grills
    if (vmUncertain) return *why = "restart the game first", false;
    if (nocatShopUp() || g_standThen || wardrobe::shopHolds()) return *why = "a menu is still open", false;
    if (what == 1 && game::lead() != 0) return *why = "the nail salon only serves Lucia", false;
    setHereKind(what == 1 ? 1 : what == 2 ? kTattooKind : kBarberKind);
    barberHere();  // says itself what is in the way
    if (g_bCtl || g_again > 0 || g_standThen) return true;
    return *why = "the game did not open it", false;
}
int looksUp() {  // 0 none, 1 it is coming, 2 it is there, 3 it goes, or your clothes are on their way back
    if (g_bCtl) return (hereFlags() & 0x20) ? 3 : (hereFlags() & 0x10) ? 2 : 1;
    if (g_again > 0 || g_standThen == &hereStart) return 1;
    return g_dressOwed || wardrobe::shopHolds() ? 3 : 0;
}
bool looksShut() {  // worker fiber: closed as its own back button does it. false: not yet, ask again
    g_again = 0;  // no second try
    if (g_standThen == &hereStart) g_standThen = nullptr;
    if (!g_bCtl) return true;
    const auto s = read<uintptr_t>(g_bCtl + 0x108);
    const uint32_t flags = hereFlags();
    if (!s || !(flags & 8)) return false;   // not ready: barberTick ends one that never gets there
    if (flags & 0x20) return true;          // on its way out
    if (!(flags & 0x10)) return false;      // ready but not shown yet: it is in the middle of coming
    g_bLeft = true;
    const bool ok = callShared(0x89FB3E, {s});  // the session's End: what comes after it is the same as after the button
    util::log("looks: the menu is closed from outside: %s", ok ? "asked" : "FAILED");
    return ok;
}
}  // namespace nativeWardrobe
