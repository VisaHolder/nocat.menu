// rpf9.h: reads the player's own GTA VI RPF9 archives (Xbox Series build), read only, C++17, no library but tinfl.
// Ported from vicerpf-core 0.9.6 (core/src/exe.rs, crypto.rs, rpf.rs, hash.rs), MIT, (c) 0x000NULL and contributors:
// its LICENSE goes with this file. Inflate: miniz's tinfl (MIT). Nothing of the game is in here: the keys are found by
// their shape in the player's own executable each time; only WHERE they are (offsets) is kept between runs.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "third_party/miniz_tinfl.h"

namespace rpf9 {
using Bytes = std::vector<uint8_t>;
inline uint16_t r16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
inline uint32_t r32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline uint64_t r64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }
inline size_t up(size_t x, size_t a) { return (x + a - 1) / a * a; }

// Low 64 bits of MurmurHash3 x64_128 (seed 0) of the lower-case name: how an entry is named.
inline uint64_t name64(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
    const uint64_t C1 = 0x87c37b91114253d5ull, C2 = 0x4cf5ad432745937full;
    auto rot = [](uint64_t x, int n) { return x << n | x >> (64 - n); };
    uint64_t h1 = 0, h2 = 0; const uint8_t* d = (const uint8_t*)s.data(); const size_t n = s.size() / 16;
    for (size_t i = 0; i < n; ++i) {
        h1 ^= rot(r64(d + 16 * i) * C1, 31) * C2; h1 = (rot(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= rot(r64(d + 16 * i + 8) * C2, 33) * C1; h2 = (rot(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    uint8_t t[16] = {}; const size_t tail = s.size() - 16 * n; memcpy(t, d + 16 * n, tail);
    if (tail > 8) h2 ^= rot(r64(t + 8) * C2, 33) * C1;
    if (tail) h1 ^= rot(r64(t) * C1, 31) * C2;
    h1 ^= s.size(); h2 ^= s.size(); h1 += h2; h2 += h1;
    auto mix = [](uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; return k ^ k >> 33; };
    return mix(h1) + mix(h2);
}

// A file, positioned reads. Shares everything: the game may have it open, and nothing is ever locked by us.
struct File {
    HANDLE h = INVALID_HANDLE_VALUE; uint64_t size = 0, stamp = 0; DWORD error = 0; uint64_t bytesRead = 0; uint32_t reads = 0;
    explicit File(const std::wstring& path) {
        h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) { error = GetLastError(); return; }  // 32: another program holds it without sharing
        FILE_IO_PRIORITY_HINT_INFO low{IoPriorityHintLow}; SetFileInformationByHandle(h, FileIoPriorityHintInfo, &low, sizeof low);  // the game's own reads go first
        LARGE_INTEGER s{}; FILETIME t{};
        GetFileSizeEx(h, &s); GetFileTime(h, nullptr, nullptr, &t);
        size = uint64_t(s.QuadPart); stamp = uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime;
    }
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    File(const File&) = delete;
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    bool read(uint64_t at, void* out, size_t n) {
        if (!ok() || at > size || n > size - at) return false;
        for (uint8_t* p = (uint8_t*)out; n;) {
            OVERLAPPED o{}; o.Offset = DWORD(at); o.OffsetHigh = DWORD(at >> 32); DWORD got = 0;
            if (!ReadFile(h, p, DWORD(n < (1u << 24) ? n : 1u << 24), &got, &o) || !got) return false;
            p += got; at += got; n -= got; bytesRead += got; ++reads;
        }
        return true;
    }
};

struct Key { uint32_t magic = 0, rk[60] = {}; uint8_t fin[16][256] = {}; };
struct Tables { uint8_t in[16][256]; uint32_t t[16][256]; };

// Where the key material is in the executable. Safe to keep on disk: offsets, not keys. Good for one executable (size and time).
struct Where { uint64_t exeSize = 0, exeStamp = 0, rva = 0, raw = 0; uint32_t dec = 0, enc = 0; uint8_t pad[16] = {}; uint32_t iv = 0, n = 0; struct { uint32_t id, at; } key[64] = {}; };

class Exe {
    std::shared_ptr<File> f; Bytes rd; uint64_t va = 0; std::vector<uint32_t> sets; std::map<uint32_t, Key> have;
    std::unique_ptr<Tables> decT, encT; uint8_t iv[16] = {}; bool settled = false;
    static bool perms(const uint8_t* b) {
        for (int r = 0; r < 16; ++r) { uint64_t seen[4] = {}; for (int i = 0; i < 256; ++i) { const uint8_t x = b[r * 256 + i]; const uint64_t m = 1ull << (x & 63); if (seen[x >> 6] & m) return false; seen[x >> 6] |= m; } }
        return true;
    }
    bool sections() {
        uint8_t h[0x1000]; if (!f->read(0, h, sizeof h) || memcmp(h, "MZ", 2)) return false;
        const uint32_t pe = r32(h + 0x3C); if (pe > 0xE00 || memcmp(h + pe, "PE\0\0", 4)) return false;
        const uint64_t base = r64(h + pe + 48); const int n = r16(h + pe + 6), opt = r16(h + pe + 20);
        for (int i = 0; i < n; ++i) { const uint32_t s = pe + 24 + opt + i * 40; if (s + 40 > sizeof h) return false; if (!memcmp(h + s, ".rdata", 6)) { w.rva = base + r32(h + s + 12); w.raw = r32(h + s + 20); rsize = r32(h + s + 16); return true; } }
        return false;
    }
    uint32_t rsize = 0;
    bool bytes(uint32_t at, void* out, size_t n) { if (!rd.empty()) { if (at + n > rd.size()) return false; memcpy(out, rd.data() + at, n); return true; } return f->read(w.raw + at, out, n); }
    std::unique_ptr<Tables> table(uint32_t at) { auto t = std::make_unique<Tables>(); return bytes(at, t.get(), sizeof(Tables)) ? std::move(t) : nullptr; }
    bool scan() {
        rd.resize(rsize); if (!f->read(w.raw, rd.data(), rsize)) return false;
        va = w.rva; w.n = 0; sets.clear();
        for (size_t o = 0; o + 24 <= rd.size(); o += 8) {
            const uint64_t tag = r64(&rd[o]);
            if ((tag & 0xFFFFFFFF) != 0x02000000 || r64(&rd[o + 16]) != 4340) continue;
            const uint64_t at = r64(&rd[o + 8]) - va; if (at + 4340 > rd.size()) continue;
            const uint32_t m = r32(&rd[at]); if ((m == 0x4E3B9B8E || m == 0x2718CE5D) && w.n < 64) w.key[w.n++] = {uint32_t(tag >> 32), uint32_t(at)};
        }
        for (size_t o = 0; o + 0x5000 <= rd.size();) if (rd[o] != rd[o + 1] && perms(&rd[o])) { sets.push_back(uint32_t(o)); o += 0x1000; } else o += 16;
        return w.n && sets.size() >= 2;
    }
public:
    Where w; bool scanned = false; std::string why;
    // `kept`: what a run before found (may be null or of another executable: then it is looked for again, about 0.1 s)
    bool load(const std::wstring& path, const Where* kept) {
        f = std::make_shared<File>(path);
        if (!f->ok()) { why = "the game's executable can't be opened"; return false; }
        if (kept && kept->exeSize == f->size && kept->exeStamp == f->stamp && kept->n && kept->n <= 64) {
            w = *kept; decT = table(w.dec); encT = table(w.enc); settled = decT && encT && bytes(w.iv, iv, 16) && perms(decT->in[0]);
            if (settled) return true;
        }
        w = {}; w.exeSize = f->size; w.exeStamp = f->stamp; scanned = true;
        if (!sections() || !scan()) { why = "no archive keys in the game's executable"; return false; }
        return true;
    }
    const Key* key(uint32_t id, uint32_t magic) {
        if (auto i = have.find(id); i != have.end()) return i->second.magic == magic ? &i->second : nullptr;
        for (uint32_t i = 0; i < w.n; ++i) if (w.key[i].id == id) {
            uint8_t b[4340]; if (!bytes(w.key[i].at, b, sizeof b)) return nullptr;
            Key& k = have[id]; k.magic = r32(b); memcpy(k.rk, b + 4, 240); memcpy(k.fin, b + 244, 4096);
            return k.magic == magic ? &k : nullptr;
        }
        return nullptr;
    }
    static void rounds(const uint8_t* in, uint8_t* out, const Key& key, const Tables& ts, bool dec) {
        uint32_t s[4], n[4]; const uint32_t* rk = key.rk;
        for (int c = 0; c < 4; ++c) s[c] = (uint32_t(ts.in[4 * c][in[4 * c]]) << 24 | uint32_t(ts.in[4 * c + 1][in[4 * c + 1]]) << 16 | uint32_t(ts.in[4 * c + 2][in[4 * c + 2]]) << 8 | ts.in[4 * c + 3][in[4 * c + 3]]) ^ rk[c];
        const int mul = dec ? 13 : 5, sign = dec ? 3 : 1;
        for (int k = 4; k < 56; k += 4) {
            for (int c = 0; c < 4; ++c) { uint32_t a = rk[k + c]; for (int r = 0; r < 4; ++r) a ^= ts.t[(4 * c + mul * r) & 15][s[(c + sign * r) & 3] >> (24 - 8 * r) & 255]; n[c] = a; }
            memcpy(s, n, 16);
        }
        for (int i = 0; i < 16; ++i) out[i] = key.fin[i][s[(i / 4 + sign * (i & 3)) & 3] >> (24 - 8 * (i & 3)) & 255];
    }
    static void cbc(const Tables& t, const Key& k, const uint8_t* iv, uint8_t* d, size_t n) {
        uint8_t prev[16], c[16], p[16]; memcpy(prev, iv, 16);
        for (size_t o = 0; o + 16 <= n; o += 16) { memcpy(c, d + o, 16); rounds(c, p, k, t, true); for (int i = 0; i < 16; ++i) d[o + i] = p[i] ^ prev[i]; memcpy(prev, c, 16); }
    }
    static void ctr(const Tables& t, const Key& k, const uint8_t* iv, uint8_t* d, uint64_t len, const uint64_t s[4]) {
        auto span = [&](uint64_t a, uint64_t b) {
            while (a < b) {
                uint8_t c[16], ks[16]; memcpy(c, iv, 16); uint64_t add = a / 16;
                for (int i = 15; i >= 0 && add; --i) { add += c[i]; c[i] = uint8_t(add); add >>= 8; }
                rounds(c, ks, k, t, false); const uint64_t e = (a / 16 + 1) * 16 < b ? (a / 16 + 1) * 16 : b;
                for (; a < e; ++a) d[a] ^= ks[a & 15];
            }
        };
        const uint64_t head = s[0] < len ? s[0] : len; uint64_t end = len > s[3] ? len - s[3] : 0; if (end < head) end = head;
        span(0, head); for (uint64_t p = head; s[1] && p < end; p += s[1] + s[2]) span(p, p + s[1] < end ? p + s[1] : end); span(end, len);
    }
    // The first encrypted table of contents settles which tables and which 16 bytes of .rdata are used.
    bool settle(const uint8_t* c0) {
        if (settled) return true;
        const Key* k = key(0x10000001, 0x4E3B9B8E); if (!k || rd.empty()) return false;
        for (uint32_t s : sets) {
            auto t = table(s); uint8_t d[16], zero[16] = {}; memcpy(d, c0, 16); cbc(*t, *k, zero, d, 16);
            for (size_t o = 0; o + 16 <= rd.size(); o += 16) {
                uint8_t p[16]; for (int i = 0; i < 16; ++i) p[i] = d[i] ^ rd[o + i];
                const uint32_t a = r16(p), b = r16(p + 8), off = r32(p + 12);
                if (!a || a > 32 || !b || b > 32 || r32(p + 2) || r16(p + 6) || r16(p + 10) || !off || off >= 0x1000 || off % 8) continue;
                memcpy(iv, &rd[o], 16); w.iv = uint32_t(o); w.dec = s; decT = std::move(t);
                w.enc = s + 0xA000; bool found = false; for (uint32_t e : sets) found |= e == w.enc; if (!found) for (uint32_t e : sets) if (e != s) { w.enc = e; break; }
                encT = table(w.enc); settled = true; rd.clear(); rd.shrink_to_fit(); return true;
            }
        }
        return false;
    }
    const Tables& dec() const { return *decT; }
    const Tables& enc() const { return *encT; }
    const uint8_t* tocIv() const { return iv; }
};

struct Chunk { uint32_t stored, pad, size; uint8_t codec; };
struct Entry { uint64_t name = 0, offset = 0, stored = 0, size = 0, virt = 0; uint32_t cipherKey = 0; uint8_t type = 255, iv[16] = {}; uint64_t stripes[4] = {}; uint32_t firstChunk = 0, chunks = 0; };

struct Archive {
    std::shared_ptr<File> file; uint64_t base = 0; std::vector<Entry> entries; std::vector<Chunk> chunks; std::string why; uint32_t tocSize = 0;
    const Entry* find(uint64_t name) const { for (const Entry& e : entries) if (e.name == name) return &e; return nullptr; }

    bool open(Exe& exe, std::shared_ptr<File> f, uint64_t at = 0) {
        file = std::move(f); base = at; uint8_t h[0x40];
        if (!file->ok()) { why = "can't be opened (Windows error " + std::to_string(file->error) + ")"; return false; }
        if (!file->read(base, h, sizeof h) || memcmp(h, "9FPR", 4) || h[0x19] != 'z') { why = "not an Xbox Series RPF9 archive"; return false; }
        tocSize = r32(h + 4); const uint32_t end = r32(h + 8); const size_t dir = r16(h + 0x1A), chunkData = r32(h + 0x1C), ncol = r16(h + 0x20), ntr = r16(h + 0x22), count = r32(h + 0x24), w = h[0x2C];
        if (tocSize < 0x50 || tocSize > (1u << 28) || end > tocSize) { why = "a table of contents of an odd size"; return false; }
        Bytes b(tocSize); if (!file->read(base, b.data(), tocSize)) { why = "the table of contents didn't read"; return false; }
        const size_t aEnd = 0x40 + up(dir * 8, 16);
        if (h[0x2E]) {
            const size_t abEnd = aEnd + chunkData - r32(h + 0x30);
            if (h[0x2E] != 9 || abEnd > end || abEnd < 0x50 || !exe.settle(&b[0x40])) { why = "a cipher that isn't known"; return false; }
            const Key* k = exe.key(0x10000001, 0x4E3B9B8E); if (!k) { why = "no key"; return false; }
            Exe::cbc(exe.dec(), *k, exe.tocIv(), &b[0x40], abEnd - 0x40);
            for (size_t i = 0; i < dir; ++i) if (r16(&b[0x40 + 8 * i]) == 1) {
                const size_t p = aEnd + r32(&b[0x44 + 8 * i]); if (p + 22 > b.size()) return false;
                const Key* k2 = exe.key(r32(&b[p]), 0x4E3B9B8E); if (!k2) { why = "no key for the table"; return false; }
                uint8_t iv[16]; memcpy(iv, &b[p + 6], 16);
                Exe::cbc(exe.dec(), *k2, iv, &b[abEnd], end - abEnd); Exe::cbc(exe.dec(), *k2, iv, b.data() + end, b.size() - end); break;
            }
        }
        if ((w != 1 && w != 2 && w != 4) || ntr > ncol || !(h[0x2D] & 1)) { why = "a layout that isn't known"; return false; }
        const size_t desc = up(aEnd + chunkData, 16), idx = up(desc + ncol * 24, w), nmain = ncol - ntr, data = up(idx + nmain * count * w, 8), tidx = up(end, w), tdata = up(tidx + ntr * count * w, 8);
        if (tdata > b.size() || data > end) { why = "a table out of range"; return false; }
        auto col = [&](uint64_t id) { for (size_t j = 0; j < ncol; ++j) if (r64(&b[desc + 24 * j]) == id) return int(j); return -1; };
        const uint32_t none = w == 4 ? ~0u : (1u << 8 * w) - 1;
        auto val = [&](size_t e, int j) -> const uint8_t* {
            if (j < 0) return nullptr;
            const bool m = size_t(j) < nmain; const uint8_t* p = &b[(m ? idx : tidx) + (e * (m ? nmain : ntr) + (m ? j : j - nmain)) * w];
            const uint32_t i = w == 1 ? *p : w == 2 ? r16(p) : r32(p); const uint32_t stride = r16(&b[desc + 24 * j + 16]);
            const size_t at = (m ? data : tdata) + r32(&b[desc + 24 * j + 12]) + size_t(i) * stride;
            return i == none || at + stride > b.size() ? nullptr : &b[at];
        };
        const int cName = col(0x73BCB72DCE74F11Full), cRsc = col(0xBA180AFB232D1B4Bull), cLoc = col(0x33F70DFAF2C50989ull), cAlt = col(0x4EAA16DD829995BCull), cCip = col(0x286030A358A789FBull), cChu = col(0xE0C12D7A5D4884C5ull);
        entries.assign(count, {}); chunks.clear();
        for (size_t i = 0; i < count; ++i) {
            Entry& e = entries[i];
            if (auto* p = val(i, cName)) e.name = r64(p);
            if (auto* p = val(i, cRsc)) { e.virt = r32(p) & 0x7FFFFFF0; e.offset = uint64_t(r32(p + 12)) << 4; e.stored = uint64_t(r32(p + 8)) << 4; e.size = (r32(p + 4) & 0xFFFFFFF0) + e.virt; e.type = p[16]; }
            else if (auto* p = val(i, cLoc)) { e.offset = (r64(p) & 0xFFFFFFFFFFull) << 4; e.stored = (r64(p + 8) & 0xFFFFFFFFFFull) << 4; e.size = r64(p + 16) & 0xFFFFFFFFFFFull; e.type = p[5]; }
            else if (auto* p = val(i, cAlt)) { e.offset = uint64_t(r32(p + 4)) << 4; e.stored = uint64_t(r32(p)) << 4; e.size = r64(p + 8) & 0xFFFFFFFFFFFFull; e.type = p[14]; }
            else { why = "an entry without a place"; return false; }
            if (auto* p = val(i, cCip)) { e.cipherKey = r32(p); memcpy(e.iv, p + 6, 16); memcpy(e.stripes, p + 0x18, 32); }
            if (auto* p = val(i, cChu)) {
                const size_t t = size_t(p - b.data()) + r32(p), n = r16(p + 4); const int fmt = p[7]; if (t + 8 * n > b.size()) return false;
                e.firstChunk = uint32_t(chunks.size()); e.chunks = uint32_t(n);
                for (size_t k = 0; k < n; ++k) {
                    const uint64_t d = r64(&b[t + 8 * k]); const uint32_t lo = uint32_t(d), hi = uint32_t(d >> 32); Chunk c{};
                    if (fmt == 2) { c.pad = hi >> 26 & 15; c.stored = (uint32_t(d >> 28) & 0xFFFFFF0) - c.pad; c.size = (lo & 0xFFFFFF) << 4; c.codec = uint8_t(d >> 62); }
                    else if (fmt == 3) { const uint32_t s = uint32_t(d >> 16) & 0xFFFF; c.stored = 0x10000 - s; c.pad = s & 15; c.size = 0x10000 - (lo & 0xFFFF); c.codec = uint8_t(d >> 60) & 3; }
                    else if (fmt == 4) { c.pad = hi >> 20 & 15; c.stored = (uint32_t(d >> 24) & 0xFFFFFF0) - c.pad; c.size = lo & 0xFFFFFFF; c.codec = uint8_t(d >> 56) & 3; }
                    else { why = "a chunk table that isn't known"; return false; }
                    chunks.push_back(c);
                }
            }
        }
        return true;
    }
    // An archive inside this one (never encrypted or packed as a whole).
    bool nested(Exe& exe, uint64_t name, Archive* out) const {
        const Entry* e = find(name); if (!e || e->cipherKey || e->chunks) { out->why = "no such archive"; return false; }
        return out->open(exe, file, base + e->offset);
    }
    static bool inflate(const uint8_t* in, size_t n, uint8_t* out, size_t size, bool zlib) { return tinfl_decompress_mem_to_mem(out, size, in, n, zlib ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0) == size; }
    // The entry's bytes, decrypted and unpacked. A resource is its virtual block (e.virt bytes) and then its physical one.
    bool read(Exe& exe, const Entry& e, Bytes* out) const {
        if (e.stored > (256u << 20) || e.size > (512u << 20)) return false;
        Bytes d(e.stored); if (!file->read(base + e.offset, d.data(), d.size())) return false;
        size_t pos = 0, packed = 0; const Chunk* c = chunks.data() + e.firstChunk;
        for (uint32_t i = 0; i < e.chunks; ++i) packed += c[i].stored + c[i].pad;
        if (e.chunks) { if (packed > d.size()) return false; pos = d.size() - packed; }  // zero bytes lead the chunks
        if (e.cipherKey) { const Key* k = exe.key(e.cipherKey, 0x2718CE5D); if (!k) return false; Exe::ctr(exe.enc(), *k, e.iv, d.data() + pos, d.size() - pos, e.stripes); }
        out->resize(e.size);
        if (!e.chunks) { if (e.size > e.stored) return inflate(d.data(), d.size(), out->data(), out->size(), false); memcpy(out->data(), d.data(), e.size); return true; }
        size_t to = 0;
        for (uint32_t i = 0; i < e.chunks; ++i) {
            if (to + c[i].size > out->size() || pos + c[i].stored > d.size()) return false;
            if (c[i].codec == 3) { if (!inflate(&d[pos], c[i].stored, out->data() + to, c[i].size, true)) return false; }
            else if (c[i].codec == 0 && c[i].stored >= c[i].size) memcpy(out->data() + to, &d[pos], c[i].size);
            else return false;  // BCPack: textures only
            to += c[i].size; pos += c[i].stored + c[i].pad;
        }
        return to == out->size();
    }
};
}  // namespace rpf9
