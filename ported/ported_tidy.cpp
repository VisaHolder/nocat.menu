// The last touch on the menu: which row is on which page, in what order, under which heading and by what name (ported_tidy_tables.inl).
// Our own work, no code from anyone else. Runs after every other set ("tidy" is the last line of ported/READY), so what it can't find is simply
// not there: nothing breaks when a row was renamed or left out. Rows keep the name they are saved under, and favorites, key bindings and
// presets that point to a row's old place are led to its new one (the changes in src/, extras_unique.cpp eachPresetRow).
#include "kerosene.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace ui { extern std::string (*g_words)(const std::string& text, bool label, const std::string& page); std::string pageName(int id); }
namespace remember { std::string pageNameOf(int id); void moveKept(const std::string& from, const std::string& to); }
namespace keybinds { void eachRow(const std::function<void(std::string& page, std::string& row, std::string& title)>& fn); }
namespace favorites { void eachRef(const std::function<void(ui::RowRef&)>& fn); }
namespace nocat::extrasu { void eachPresetRow(const std::function<void(std::string& page, std::string& key, int& nth)>& fn); }
namespace vshop { int nocatShop(); }

namespace nocat::ported_tidy {
namespace {
#include "ported_tidy_tables.inl"

using Rows = std::vector<ui::Item>;
struct Place { int page = -1; std::string key; };

std::map<std::string, int> g_ids;                             // page by its first title
std::map<int, std::string> g_was;                             // ... and back
std::map<std::pair<int, std::string>, Place> g_moved;         // a row's old place -> its new one
std::map<int, std::map<std::string, int>> g_oldLinks;         // the links as they were: page -> row -> page
std::map<int, std::map<std::string, int>> g_newLinks;         // links on pages that build themselves: not there yet when the menu starts
std::map<int, Rows> g_adds;                                   // rows other pages gave to a page that builds itself
std::map<int, std::set<std::string>> g_came;                  // rows that came from another page
std::set<std::string> g_names;                                // names a row points to for good
std::map<int, size_t> g_size;                                 // rows on each page once this was done: two sets add theirs later
bool g_done = false;
int g_lost = 0;

const char* keep(const std::string& s) { return g_names.insert(s).first->c_str(); }
int idOf(const char* title) {
    const auto at = g_ids.find(title);
    return at == g_ids.end() ? -1 : at->second;
}
bool is(const ui::Item& it, const char* key) { return it.key.empty() ? it.label == key : it.key == key; }
int at(const Rows& rows, const char* key) {
    for (size_t i = 0; i < rows.size(); ++i) if (is(rows[i], key)) return int(i);
    return -1;
}
bool english() { return i18n::language() == "en-US"; }

// ---- words ------------------------------------------------------------------------------------------------------------------
// American spelling, no names of makers or versions. English only: another language has its own text.
struct Word { const char *was, *now; };
const Word kWords[] = {
    {"colour", "color"}, {"colours", "colors"}, {"coloured", "colored"}, {"armour", "armor"}, {"armoured", "armored"}, {"tyre", "tire"}, {"tyres", "tires"}, {"metre", "meter"}, {"metres", "meters"},
    {"kilometre", "kilometer"}, {"kilometres", "kilometers"}, {"behaviour", "behavior"}, {"centre", "center"}, {"centred", "centered"}, {"grey", "gray"}, {"greyed", "grayed"}, {"offence", "offense"}, {"jewellery", "jewelry"},
    {"jewellers", "jewelers"}, {"honours", "honors"}, {"neighbour", "neighbor"}, {"neighbours", "neighbors"}, {"neighbourhood", "neighborhood"}, {"licence", "license"}, {"licences", "licenses"}, {"favourite", "favorite"}, {"favourites", "favorites"},
};
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
void swapAll(std::string& s, const char* was, const char* now) {
    for (size_t p = 0; (p = s.find(was, p)) != std::string::npos; p += strlen(now)) s.replace(p, strlen(was), now);
}
std::string spelled(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (!letter(s[i])) { out += s[i++]; continue; }
        size_t e = i;
        while (e < s.size() && letter(s[e])) ++e;
        std::string w = s.substr(i, e - i);
        const bool name = (i && (s[i - 1] == '_' || s[i - 1] == '\\')) || (e < s.size() && (s[e] == '_' || s[e] == '\\' || (s[e] == '.' && e + 1 < s.size() && letter(s[e + 1]))));  // a file
        if (!name && w.size() >= 4) {
            const std::string low = util::lower(w);
            for (const Word& k : kWords)
                if (low == k.was) {
                    std::string n = k.now;
                    if (w[0] != low[0]) n[0] = char(toupper(static_cast<unsigned char>(n[0])));
                    w = n;
                    break;
                }
        }
        out += w;
        i = e;
    }
    return out;
}
bool worth(const std::string& s) {  // anything in it to change? Pages with hundreds of rows come through here
    for (size_t i = 0; i + 2 < s.size(); ++i) {
        const char b = s[i + 1], c = s[i + 2];
        switch (s[i]) {
        case 'o': case 'O': if (b == 'u' && c == 'r') return true; break;  // colour, armour, neighbour, honours
        case 'y': if (b == 'r' && c == 'e') return true; break;            // tyre
        case 't': if (b == 'r' && c == 'e') return true; break;            // metre, centre
        case 'r': if (b == 'e' && c == 'y') return true; break;            // grey
        case 'e': if ((b == 'n' && c == 'c') || (b == 'w' && c == 'e')) return true; break;  // offence, licence, jewellery
        case 'K': if (b == 'e' && c == 'r') return true; break;
        case '1': if (b == '.' && c == '0') return true; break;
        case '(': if (b == 'P' && c == 'R') return true; break;
        case '_': if (b == 'p' && c == 'u') return true; break;            // ..._pulse_forever
        }
    }
    return false;
}
std::string text(std::string s) {
    if (!worth(s)) return s;
    for (const char* tail : {" By Kyuhl (PR #106).", " By Gamen0ut (PR #174).", " By Gamen0ut (PR #242).", " Game build 1.0.2.1 only.", " Build 1.0.2.1 only."}) swapAll(s, tail, "");
    swapAll(s, "The blip pulses (the game's blip_modifier_pulse_forever; not yet tested in game).", "The blip pulses.");
    swapAll(s, "weather is stuck on 1.0.2.1:", "weather is stuck:");
    if (s.find("Kerosene") != std::string::npos) {
        swapAll(s, "Kerosene\\", "nocat\\");
        swapAll(s, "the Kerosene menu", "the menu");
        swapAll(s, "the Kerosene folder", "the nocat folder");
        swapAll(s, "every Kerosene effect", "every effect of the menu");
        for (size_t p = 0; (p = s.find("Kerosene", p)) != std::string::npos; ++p) {
            if (p + 8 < s.size() && (s[p + 8] == '.' && p + 9 < s.size() && letter(s[p + 9]))) continue;  // a file
            const bool first = p == 0 || (p >= 2 && s[p - 1] == ' ' && (s[p - 2] == '.' || s[p - 2] == ':'));
            s.replace(p, 8, first ? "The menu" : "the menu");
        }
    }
    return spelled(s);
}
// For ui.cpp: every row as it's made. Names only from this list: a page that builds itself also shows names you gave.
std::string words(const std::string& s, bool label, const std::string& page) {
    if (s.empty() || !english() || page == "About" || page == "Diagnostics") return s;
    if (!label) return text(s);
    static const std::set<std::string> kLabels = {"Behaviour", "Coke Colours", "Bad Coke Colours", "Strong Colours", "No Colours", "Vehicle Armour", "Full Armour", "Body Armour", "Remove Armour", "Tyre Armour",
                                                  "Jacket Back After Armour", "Infinite Armour", "Colour", "Primary Colour", "Secondary Colour", "Paint Colour", "Armour"};
    if (kLabels.count(s)) return spelled(s);
    // "Layer 0A10293E", "Gloves piece 0A10293E": numbered instead, the same number for the same one until the game closes
    if (s.size() < 14 || s[s.size() - 9] != ' ' || s.find_first_not_of("0123456789ABCDEF", s.size() - 8) != std::string::npos) return s;
    const std::string name = s.substr(0, s.size() - 9);
    static std::map<std::string, std::map<std::string, int>> s_seen;
    for (const auto& [end, now] : {std::pair<const char*, const char*>{"Layer", "Body Layer"}, {" layer", " Layer"}, {" piece", " Piece"}}) {
        const size_t n = strlen(end);
        if (name.size() < n || name.compare(name.size() - n, n, end) != 0 || (*end != ' ' && name.size() != n)) continue;
        std::map<std::string, int>& of = s_seen[name];
        const int number = of.emplace(s, int(of.size()) + 1).first->second;
        return name.substr(0, name.size() - n) + now + util::fmt(" %d", number);
    }
    return s;
}

// ---- one page ---------------------------------------------------------------------------------------------------------------
bool heading(const ui::Item& it) { return it.type == ui::Type::Info && it.key.empty() && it.label.rfind("---- ", 0) == 0; }
ui::Item headingRow(const char* name) {
    ui::Item it;
    it.type = ui::Type::Info;
    it.label = "---- " + i18n::tr(name) + " ----";  // no key: never saved, searched or a favorite
    it.remember = false;
    return it;
}
void arrange(int id, Rows& rows, const std::vector<const char*>& order) {
    rows.erase(std::remove_if(rows.begin(), rows.end(), heading), rows.end());
    enum { Unknown = -1 };
    size_t end = order.size();
    for (size_t i = 0; i < order.size(); ++i) if (!strcmp(order[i], "<")) end = i;
    std::vector<int> slot(rows.size(), Unknown);
    std::vector<int> has(order.size(), -1);
    for (size_t i = 0; i < order.size(); ++i) {
        if (order[i][0] == '>' || order[i][0] == '*' || order[i][0] == '<') continue;
        for (size_t r = 0; r < rows.size(); ++r) if (slot[r] == Unknown && is(rows[r], order[i])) { slot[r] = int(i); has[i] = int(r); break; }
    }
    // Rows the table doesn't know: after the one they stood behind; new ones at the page's end stay at the end of it, above what is always last.
    std::map<int, std::vector<int>> after;  // row before -> them (-1: the page's top, -2: its end)
    int lastKnown = -1;
    const auto came = g_came.find(id);
    for (size_t r = 0; r < rows.size(); ++r) if (slot[r] != Unknown && (came == g_came.end() || !came->second.count(rows[r].key))) lastKnown = int(r);
    for (size_t r = 0; r < rows.size(); ++r) {
        if (slot[r] != Unknown) continue;
        int before = -1;
        for (int b = int(r) - 1; b >= 0 && before < 0; --b) if (slot[size_t(b)] != Unknown) before = b;
        const bool last = int(r) > lastKnown || (before >= 0 && size_t(slot[size_t(before)]) > end);
        after[last ? -2 : before].push_back(int(r));
    }
    bool star = false;
    for (const char* o : order) star = star || o[0] == '*';
    Rows out;
    const char* waiting = nullptr;
    auto put = [&](int r) {
        if (waiting && !out.empty()) out.push_back(headingRow(waiting));
        waiting = nullptr;
        out.push_back(rows[size_t(r)]);
    };
    auto rest = [&](int key) {
        const auto a = after.find(key);
        if (a == after.end()) return;
        for (int r : a->second) put(r);
        after.erase(a);
    };
    if (!star) rest(-1);
    for (size_t i = 0; i < order.size(); ++i) {
        if (order[i][0] == '>') waiting = order[i] + 2;
        else if (order[i][0] == '*') { for (size_t r = 0; r < rows.size(); ++r) if (slot[r] == Unknown) put(int(r)); after.clear(); }
        else if (order[i][0] == '<') { waiting = nullptr; rest(-2); }
        else if (has[i] >= 0) { put(has[i]); if (!star) rest(has[i]); }
    }
    rest(-2);
    rows.swap(out);
}
void change(int id, Rows& rows) {  // names, texts, order: the same for a page built once and one that builds itself
    const auto was = g_was.find(id);
    if (was == g_was.end()) return;
    const std::string& page = was->second;
    if (english()) for (const Name& n : kNames) if (page == n.page) if (const int i = at(rows, n.key); i >= 0) rows[size_t(i)].label = n.name;
    if (english()) for (const Text& t : kTexts) if (page == t.page) if (const int i = at(rows, t.key); i >= 0) rows[size_t(i)].desc = t.desc;
    for (const Layout& l : layouts()) if (page == l.page) arrange(id, rows, l.rows);
}
void rebuilt(int id, ui::Menu& m) {  // a page that builds itself, just built
    const auto was = g_was.find(id);
    if (was == g_was.end()) return;
    for (const Drop& d : kDrops) if (was->second == d.page) if (const int i = at(m.items, d.key); i >= 0) m.items.erase(m.items.begin() + i);
    if (const auto a = g_adds.find(id); a != g_adds.end()) for (const ui::Item& it : a->second) if (at(m.items, it.key.c_str()) < 0) m.items.push_back(it);
    change(id, m.items);
}

// ---- the wardrobe -----------------------------------------------------------------------------------------------------------
// Its rebuild also fills Undress, Fix Character and Wardrobe Options. Rows added to it from outside while the menu was made were lost on its first
// rebuild (Keep Hat and Glasses and its two neighbors): kept here and put on Wardrobe Options.
Rows g_stray;
const char* const kToOptions[] = {"Keep Hat and Glasses", "Hat, Mask and Glasses Together", "Jacket Back After Armour"};
void wardrobePage(int id, ui::Menu& m) {
    const int opts = idOf("Wardrobe Options"), fix = idOf("Fix Character");
    if (opts >= 0 && at(m.items, "Wardrobe Options") >= 0) {  // not while you are another model: then the page is that ped's
        Rows& o = ui::get(opts).items;
        if (const int i = at(o, "Wardrobe Anywhere"); i >= 0) { m.items.push_back(o[size_t(i)]); o.erase(o.begin() + i); }
        for (const char* k : kToOptions) {
            const int here = at(m.items, k);
            if (at(o, k) < 0) {
                if (here >= 0) o.push_back(m.items[size_t(here)]);
                else if (const int s = at(g_stray, k); s >= 0) o.push_back(g_stray[size_t(s)]);
            }
            if (here >= 0) m.items.erase(m.items.begin() + here);
        }
        for (const char* k : kToOptions) if (const int i = at(o, k); i >= 0) o[size_t(i)].label = words(o[size_t(i)].label, true, ""), o[size_t(i)].desc = words(o[size_t(i)].desc, false, "");
        rebuilt(opts, ui::get(opts));
        for (ui::Item& it : o) it.rememberAs = "wardrobe";  // this page is empty when Remember Options looks: Wardrobe is what it builds
        if (fix >= 0) rebuilt(fix, ui::get(fix));
    } else for (const char* k : kToOptions) if (const int i = at(m.items, k); i >= 0) m.items.erase(m.items.begin() + i);
    if (const int f = at(m.items, "Face & Hair"); f >= 0) m.items.erase(m.items.begin() + f);  // on Hair & Body
    rebuilt(id, m);
}
void spawnerPage(int id, ui::Menu& m) {
    rebuilt(id, m);
    if (const int opts = idOf("Spawn Options"); opts >= 0) {
        rebuilt(opts, ui::get(opts));
        for (ui::Item& it : ui::get(opts).items) it.rememberAs = "vehicle_spawner";  // filled by Vehicle Spawner, as above
    }
}

// ---- the way to a row's new place -------------------------------------------------------------------------------------------
int linkIn(int page, const std::string& key) {
    for (const ui::Item& it : ui::get(page).items) if (it.type == ui::Type::Link && it.key == key) return it.target;
    if (const auto n = g_newLinks.find(page); n != g_newLinks.end()) if (const auto k = n->second.find(key); k != n->second.end()) return k->second;
    return -1;
}
bool pathTo(int page, std::vector<std::string>* out) {  // the links to press from the Main Menu
    struct Step { int from; std::string key; };
    std::map<int, Step> came;
    std::vector<int> queue = {0};
    came[0] = {-1, ""};
    for (size_t q = 0; q < queue.size() && !came.count(page); ++q) {
        for (const ui::Item& it : ui::get(queue[q]).items)
            if (it.type == ui::Type::Link && !it.fn && !it.ref && it.target >= 0 && !ui::get(it.target).copies && !came.count(it.target)) { came[it.target] = {queue[q], it.key}; queue.push_back(it.target); }
        if (const auto n = g_newLinks.find(queue[q]); n != g_newLinks.end())
            for (const auto& [key, to] : n->second) if (!came.count(to)) { const int from = queue[q]; came[to] = {from, key}; queue.push_back(to); }
    }
    if (!came.count(page)) return false;
    out->clear();
    for (int p = page; p != 0; p = came[p].from) out->insert(out->begin(), came[p].key);
    return true;
}
Place newPlace(int page, const std::string& key) {
    const auto m = g_moved.find({page, key});
    return m == g_moved.end() ? Place{page, key} : m->second;
}
int pageNamed(const std::string& name) {  // as Key Bindings names a page: its picture's name, else its first title
    for (const auto& [id, title] : g_was) if (ui::pageName(id) == name) return id;
    for (const auto& [id, title] : g_was) if (title == name) return id;
    return -1;
}
// A row's place by page name: every page with that name, as several can share one.
bool leadName(std::string& page, std::string& key, std::string* title) {
    for (const auto& [from, to] : g_moved) {
        if (from.second != key || to.page < 0 || !g_was.count(from.first)) continue;
        if (ui::pageName(from.first) != page && g_was[from.first] != page) continue;
        if (title && !title->empty() && *title != g_was[from.first] && *title != ui::get(from.first).title) continue;
        page = ui::pageName(to.page);
        key = to.key;
        if (title) *title = ui::get(to.page).title;
        return true;
    }
    return false;
}
void lead(ui::RowRef& r) {
    if (!r.chainKnown) { leadName(r.page, r.key, nullptr); return; }
    int page = 0;
    size_t i = 0;
    for (; i < r.chain.size(); ++i) {
        int to = -1;
        if (const auto o = g_oldLinks.find(page); o != g_oldLinks.end()) if (const auto k = o->second.find(r.chain[i]); k != o->second.end()) to = k->second;
        if (to < 0) to = linkIn(page, r.chain[i]);
        if (to < 0) break;  // from here on pages that build themselves: as they were
        page = to;
    }
    const bool whole = i == r.chain.size();
    const Place now = whole ? newPlace(page, r.key) : Place{page, r.key};
    int walk = 0;  // still the way to it?
    bool good = now.page == page;
    for (size_t k = 0; good && k < i; ++k) { walk = linkIn(walk, r.chain[k]); good = walk >= 0; }
    if (good && walk == page) { if (whole) r.key = now.key; return; }
    std::vector<std::string> chain;
    if (!pathTo(now.page, &chain)) return util::log("tidy: no way to %s for the favorite %s", ui::get(now.page).title.c_str(), r.key.c_str());
    chain.insert(chain.end(), r.chain.begin() + long(i), r.chain.end());
    r.chain = std::move(chain);
    r.key = now.key;
    if (whole) r.page = ui::pageName(now.page);
}

// ---- pages others look up by their old title --------------------------------------------------------------------------------
// The radio wheel asks for Radio Off on "Radio, Plate & Magnet" while you play. A page nobody can open keeps the old title and the same switches.
void ghost(const char* title, int id) {
    const int g = ui::create(title, keep("ghost." + g_was[id]));
    ui::Menu& m = ui::get(g);
    m.items = ui::get(id).items;
    m.copies = m.noSearch = true;
    m.remember = false;
}

ui::Item copyOf(int page, const ui::Item& row) {  // a row's second place: favorites and keys go by the first
    ui::RowRef r{{}, ui::pageName(page), row.key};
    r.chainKnown = pathTo(page, &r.chain);
    ui::Item it = row;
    it.ref = std::make_shared<const ui::RowRef>(std::move(r));
    return it;
}

void install_() {
    // the pages by title as they are now, and the links on them
    ui::rebuildMenu(0);
    const int before = ui::menuCount();
    const int shop = vshop::nocatShop();
    for (int i = 0; i < before; ++i) {
        const ui::Menu& m = ui::get(i);
        if (m.copies || (m.title == "Mod Shop" && i != shop)) continue;  // Kerosene's own shop page has our title
        g_ids.emplace(m.title, i);
        g_was[i] = m.title;
        for (const ui::Item& it : m.items) if (it.type == ui::Type::Link && it.target >= 0) g_oldLinks[i].emplace(it.key, it.target);
    }
    for (auto i = g_was.begin(); i != g_was.end();) i = g_ids[i->second] == i->first || i->second.empty() ? std::next(i) : (g_oldLinks.count(i->first) || !ui::get(i->first).items.empty()) ? std::next(i) : g_was.erase(i);
    if (const int w = idOf("Wardrobe"); w >= 0) g_stray = ui::get(w).items;


    for (const NewPage& p : kNewPages) {
        const int on = idOf(p.on);
        if (on < 0 || g_ids.count(p.title)) { util::log("tidy: no page %s", p.on); continue; }
        const int id = ui::create(p.title, p.image);
        g_ids[p.title] = id;
        g_was[id] = p.title;
        ui::get(on).link(p.title, id, p.desc);
        g_came[on].insert(p.title);
    }
    for (const OldLink& l : kOldLinks) if (const int on = idOf(l.on), to = idOf(l.key); on >= 0 && to >= 0) g_oldLinks[on].emplace(l.key, to);
    auto lost = [&](const char* what, const char* page, const char* key) {
        ++g_lost;
        (void)what, (void)page, (void)key;
    };
    // to their new pages
    auto move = [&](const Move& mv, bool sure) {
        const int from = idOf(mv.from), to = idOf(mv.to);
        if (from < 0 || to < 0) { if (sure) lost("move", from < 0 ? mv.from : mv.to, mv.key); return; }
        ui::Menu& a = ui::get(from);
        const int i = at(a.items, mv.key);
        if (i < 0) { if (sure) lost("move", mv.from, mv.key); return; }
        ui::Item it = a.items[size_t(i)];
        a.items.erase(a.items.begin() + i);
        if (!it.rememberAs) it.rememberAs = keep(remember::pageNameOf(from));
        if (!a.remember) it.remember = false;
        g_moved[{from, it.key}] = {to, it.key};
        g_came[to].insert(it.key);
        ui::Menu& b = ui::get(to);
        if (b.rebuild) g_adds[to].push_back(it);
        else b.items.push_back(it);
    };
    for (const Move& mv : kMoves) move(mv, true);
    for (const Move& mv : kMaybe) move(mv, false);
    for (const NewPage& p : kNewPages) {  // its set isn't in this build: no link to an empty page
        const int id = idOf(p.title), on = idOf(p.on);
        if (id < 0 || on < 0 || !ui::get(id).items.empty()) continue;
        if (const int i = at(ui::get(on).items, p.title); i >= 0) ui::get(on).items.erase(ui::get(on).items.begin() + i);
    }
    for (const auto& [page, was, now] : {std::tuple<const char*, const char*, const char*>{"World", "Freeze Traffic & Peds", "Stop Time Except You"}, {"Settings", "Skip Title Screens", "Faster Start"}, {"Visuals", "Route Arrows", "Route"}})
        if (const int p = idOf(page); p >= 0 && at(ui::get(p).items, was) < 0 && (at(ui::get(p).items, now) >= 0 || g_moved.count({p, now}))) g_moved[{p, was}] = newPlace(p, now);  // a better one took its place
    for (const Move& b : kBetween) if (const int p = idOf(b.from), to = idOf(b.to); p >= 0 && to >= 0) g_moved.emplace(std::make_pair(p, std::string(b.key)), Place{to, b.key});
    if (const int f = idOf("Face & Hair"), body = idOf("Hair & Body"); f >= 0 && body >= 0) {
        ui::Menu one;
        one.link("Face & Hair", f, "Tie your hair up, and keep makeup on.");
        g_adds[body].push_back(one.items.front());
        g_moved[{idOf("Wardrobe"), "Face & Hair"}] = {body, "Face & Hair"};
    }
    if (const int opts = idOf("Wardrobe Options"), w = idOf("Wardrobe"); opts >= 0 && w >= 0) {
        g_moved[{opts, "Wardrobe Anywhere"}] = {w, "Wardrobe Anywhere"};
        for (const char* k : kToOptions) g_moved[{w, k}] = {opts, k};
    }
    for (const Drop& d : kDrops) {
        const int p = idOf(d.page), there = d.to ? idOf(d.to) : -1;
        if (p < 0) { lost("drop", d.page, d.key); continue; }
        if (there >= 0) g_moved[{p, d.key}] = {there, d.there};
        if (ui::get(p).rebuild) continue;
        const int i = at(ui::get(p).items, d.key);
        if (i >= 0) ui::get(p).items.erase(ui::get(p).items.begin() + i);
        else if (!ui::get(p).items.empty() && strncmp(d.key, "Route", 5)) lost("drop", d.page, d.key);  // that link has one of two names
    }
    // the way out of a mission's troubles, on Mission too: a copy, so a favorite is the one on Teleport
    if (const int t = idOf("Teleport"), mi = idOf("Mission"); t >= 0 && mi >= 0)
        if (const int i = at(ui::get(t).items, "Teleport to Objective"); i >= 0) {
            ui::Item it = ui::get(t).items[size_t(i)];
            it.ref = std::make_shared<const ui::RowRef>(ui::RowRef{{"Teleport"}, ui::pageName(t), it.key});
            ui::get(mi).items.push_back(it);
            g_came[mi].insert(it.key);
        }
    if (const int mv = idOf("Movement"); mv >= 0)
        if (const int i = at(ui::get(mv).items, "Jump Height"); i >= 0) {  // the game cuts a jump off above 20 m
            ui::Item& it = ui::get(mv).items[size_t(i)];
            it.fmax = std::min(it.fmax, 20.f);
            if (it.f) *it.f = std::min(*it.f, it.fmax);
        }

    // spelling, for what is made already; what gets made later passes words()
    if (english()) {
        for (int i = 0; i < ui::menuCount(); ++i) {
            ui::Menu& m = ui::get(i);
            if (m.title == "About" || m.title == "Diagnostics" || m.copies) continue;
            for (ui::Item& it : m.items) {
                if (!m.rebuild) it.label = spelled(it.label);
                it.desc = text(it.desc);
            }
        }
        ui::g_words = &words;
    }
    // the ways through pages that build themselves, as they were and as they are
    auto way = [&](const char* on, const char* key, const char* page, bool was, bool now) {
        const int a = idOf(on), b = idOf(page);
        if (a < 0 || b < 0) return;
        if (was) g_oldLinks[a].emplace(key, b);
        if (now) g_newLinks[a].emplace(key, b);
    };
    way("Wardrobe", "Face & Hair", "Face & Hair", true, false);
    way("Wardrobe", "Hair & Body", "Hair & Body", true, true);
    way("Hair & Body", "Face & Hair", "Face & Hair", false, true);
    way("Wardrobe", "Wardrobe Options", "Wardrobe Options", true, true);
    way("Wardrobe", "Fix Character", "Fix Character", true, true);
    way("Wardrobe", "Undress", "Undress", true, true);
    way("Vehicle Spawner", "Spawn Options", "Spawn Options", true, true);
    way("Bodyguards", "Orders", "Orders", true, false);
    if (const int o = idOf("Orders"), g = idOf("Bodyguards"); o >= 0 && g >= 0)
        for (const char* k : {"Attack Aimed Target", "Follow Me", "Hold Position", "Bring Guards to Me", "Dismiss All"}) g_moved[{o, k}] = {g, k};
    for (const Also& a : kAlso) {
        const int on = idOf(a.on), from = idOf(a.from), i = from < 0 ? -1 : at(ui::get(from).items, a.key);
        if (on < 0 || i < 0) { lost("second link", a.from, a.key); continue; }
        ui::Item it = copyOf(from, ui::get(from).items[size_t(i)]);
        ui::get(on).items.push_back(std::move(it));
        g_came[on].insert(a.key);
    }
    // names, texts and order
    for (const auto& [id, title] : g_was) {
        ui::Menu& m = ui::get(id);
        if (!m.rebuild) { change(id, m.items); continue; }
        const int page = id;
        bool ours = g_adds.count(id) || title == "Wardrobe" || title == "Vehicle Spawner";
        for (const Drop& d : kDrops) ours = ours || title == d.page;
        for (const Name& n : kNames) ours = ours || title == n.page;
        for (const Text& t : kTexts) ours = ours || title == t.page;
        for (const Layout& l : layouts()) ours = ours || title == l.page;
        if (!ours) continue;
        auto build = m.rebuild;
        if (title == "Wardrobe") m.rebuild = [build, page](ui::Menu& r) { build(r); wardrobePage(page, r); };
        else if (title == "Vehicle Spawner") m.rebuild = [build, page](ui::Menu& r) { build(r); spawnerPage(page, r); };
        else m.rebuild = [build, page](ui::Menu& r) { build(r); rebuilt(page, r); };
    }
    ui::rebuildMenu(0);
    // titles, last: every table above goes by the first ones
    for (const Title& t : kTitles) {
        const int id = idOf(t.was);
        if (id < 0) { lost("title", t.was, ""); continue; }
        ui::Menu& m = ui::get(id);
        if (m.image.empty()) m.image = m.title;  // what the page is known by stays
        if (!english()) continue;
        ghost(t.was, id);
        ui::get(id).title = t.now;
    }

    for (const Asked& a : kAsked) {
        const int page = idOf(a.page);
        const Place now = page < 0 ? Place{} : newPlace(page, a.key);
        const int i = now.page < 0 ? -1 : at(ui::get(now.page).items, a.key);
        if (i < 0 || now.page == page) { lost("asked for", a.page, a.key); continue; }
        const ui::Item it = copyOf(now.page, ui::get(now.page).items[size_t(i)]);
        static std::map<int, int> s_kept;  // the page itself when nothing is left on it, else one of the same name
        if (!s_kept.count(page)) s_kept[page] = ui::get(page).items.empty() ? page : ui::create(a.page, keep(std::string("asked.") + a.page));
        ui::Menu& to = ui::get(s_kept[page]);
        to.noSearch = true;
        to.remember = false;
        to.items.push_back(it);
    }
    for (const auto& [id, title] : g_was) g_size[id] = ui::get(id).items.size();

    // what you saved: once, before it comes back
    if (const int opts = idOf("Wardrobe Options"); opts >= 0) for (const char* k : {"Keep Changes in Save", "Wardrobe Items Only", "Both Genders"}) remember::moveKept(remember::pageNameOf(opts) + "." + k, std::string("wardrobe.") + k);
    if (const int opts = idOf("Spawn Options"); opts >= 0)
        for (const char* k : {"Spawn Inside", "Despawn Previous", "Placement", "No Trackers", "No Key Needed", "Spawn Limit", "Vehicle Pictures"}) remember::moveKept(remember::pageNameOf(opts) + "." + k, std::string("vehicle_spawner.") + k);
    favorites::eachRef(lead);
    keybinds::eachRow([](std::string& page, std::string& row, std::string& title) { leadName(page, row, &title); });
    nocat::extrasu::eachPresetRow([](std::string& page, std::string& key, int& nth) {
        if (nth != 0) return;
        leadName(page, key, nullptr);
    });
    util::log("tidy: %d rows moved, %zu pages, %d rows not found", int(sizeof kMoves / sizeof kMoves[0]) - g_lost, g_was.size(), g_lost);
}
// "mults" and "qol" come after this in ported/READY: their rows get their places on the first frame, before anyone can open the menu.
void late() {
    for (const auto& [id, n] : g_size) if (ui::Menu& m = ui::get(id); !m.rebuild && m.items.size() != n) change(id, m.items);
    g_size.clear();
}
}  // namespace

void install() {
    if (g_done) return;
    g_done = true;
    install_();
}
void tick(double) { if (!g_size.empty()) late(); }
void off() {}

}  // namespace nocat::ported_tidy
