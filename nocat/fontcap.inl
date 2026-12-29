// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat: where the middle of a font's capitals sits below the top of its text box, in em, read from the font itself
// (OS/2: its ascent and its capital height). Segoe UI's was used for every font, which left Consolas and others too high
// in their rows and beside the button signs.
uint32_t capBe(const std::vector<uint8_t>& b, size_t at, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v = v << 8 | (at + size_t(i) < b.size() ? b[at + size_t(i)] : 0u); return v; }
float capFrom(const std::vector<uint8_t>& os2, size_t o, float em) {  // os2 may be the whole file, o where its OS/2 table starts
    if (em < 16.f || o + 90 > os2.size() || capBe(os2, o, 2) < 2) return 0.f;
    const bool typo = (capBe(os2, o + 62, 2) & 0x80u) != 0; const float up = float(int16_t(capBe(os2, o + (typo ? 68 : 74), 2))), cap = float(int16_t(capBe(os2, o + 88, 2)));
    const float at = (up - cap * 0.5f) / em; return cap > 0.f && at > 0.35f && at < 1.1f ? at : 0.f;
}
float capCentreOf(const std::string& target, bool file, int weight) {
    static std::map<std::string, float> s_known; const std::string key = target + "|" + std::to_string(weight);  // read once: themes are put on again and again
    if (auto it = s_known.find(key); it != s_known.end()) return it->second;
    float at = 0.f;
    if (file) {
        FILE* f = _wfopen(util::toWide(target).c_str(), L"rb"); if (!f) return 0.74f;
        std::vector<uint8_t> b; uint8_t part[65536]; for (size_t n; b.size() < (64u << 20) && (n = fread(part, 1, sizeof part, f)) > 0;) b.insert(b.end(), part, part + n); fclose(f);
        const size_t base = capBe(b, 0, 4) == 0x74746366u ? capBe(b, 12, 4) : 0; size_t os2 = 0, head = 0;
        for (uint32_t i = 0, n = std::min(64u, capBe(b, base + 4, 2)); i < n; ++i) { const size_t r = base + 12 + i * 16u; const uint32_t tag = capBe(b, r, 4); if (tag == 0x4F532F32u) os2 = capBe(b, r + 8, 4); if (tag == 0x68656164u) head = capBe(b, r + 8, 4); }
        if (os2 && head) at = capFrom(b, os2, float(capBe(b, head + 18, 2)));
    } else {
        HDC dc = CreateCompatibleDC(nullptr); if (!dc) return 0.74f;
        HFONT font = CreateFontW(-100, 0, 0, 0, weight > 0 ? weight : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, util::toWide(target).c_str());
        if (font) {
            HGDIOBJ old = SelectObject(dc, font); auto table = [&](DWORD tag) { const DWORD n = GetFontData(dc, tag, 0, nullptr, 0); std::vector<uint8_t> b(n == GDI_ERROR || n > (1u << 20) ? 0 : n); if (!b.empty()) GetFontData(dc, tag, 0, b.data(), n); return b; };
            const std::vector<uint8_t> os2 = table(0x322F534Fu), head = table(0x64616568u); if (!head.empty()) at = capFrom(os2, 0, float(capBe(head, 18, 2)));
            SelectObject(dc, old); DeleteObject(font);
        }
        DeleteDC(dc);
    }
    util::log("ui: the capitals of %s sit at %.3f", target.c_str(), at); return s_known[key] = at > 0.f ? at : 0.74f;
}
