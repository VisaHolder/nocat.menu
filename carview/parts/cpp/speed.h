// speed.h: faster drop-ins for the first build of a car (render\renderer\cal\prof), the same bytes out as the code they replace.
// One-line hooks: carpaint.h Painter::halve -> speed::halve; ncar.h Builder::texture's resample, mip and block loops -> speed::.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>
namespace speed {
// Halves RGBA pixels until both sides are `most` or less: the mean of each 2x2 ((sum + 2) / 4), the last row and column
// repeated where a side is odd (as carpaint.h's loop did with its min() per sample).
inline void halve(std::vector<uint8_t>& rgba, int& width, int& height, int most) {
    while (width > most || height > most) {
        const int W = width, H = height, w = (std::max)(W / 2, 1), h = (std::max)(H / 2, 1);
        std::vector<uint8_t> o(size_t(w) * h * 4);
        for (int y = 0; y < h; ++y) {
            const uint8_t *r0 = &rgba[size_t((std::min)(2 * y, H - 1)) * W * 4], *r1 = &rgba[size_t((std::min)(2 * y + 1, H - 1)) * W * 4];
            uint8_t* d = &o[size_t(y) * w * 4];
            if (2 * w <= W) for (int x = 0; x < w; ++x) for (int c = 0; c < 4; ++c) d[4 * x + c] = uint8_t((r0[8 * x + c] + r0[8 * x + 4 + c] + r1[8 * x + c] + r1[8 * x + 4 + c] + 2) >> 2);
            else for (int x = 0; x < w; ++x) { const int a = (std::min)(2 * x, W - 1), b = (std::min)(2 * x + 1, W - 1); for (int c = 0; c < 4; ++c) d[4 * x + c] = uint8_t((r0[4 * a + c] + r0[4 * b + c] + r1[4 * a + c] + r1[4 * b + c] + 2) >> 2); }
        }
        rgba.swap(o); width = w; height = h;
    }
}
// A W x H picture whose texels `texel(k, out4)` makes (k = y * W + x), halved until both sides are `most` or less, without
// making it at full size first: the same bytes as making it and calling halve() (one or two halvings of even sides; else it
// is made in full and halved).
// rows 0..n split over three threads (the caller's one of them) when `big`, else on the caller's alone
template <class Rows> void parallel(int n, bool big, Rows rows) {
    if (!big || n < 3) { rows(0, n); return; }
    const int step = (n + 2) / 3; std::thread a(rows, step, (std::min)(n, 2 * step)), b(rows, (std::min)(n, 2 * step), n);
    rows(0, step); a.join(); b.join();
}
template <class Texel> void shrink(int W, int H, int most, std::vector<uint8_t>& rgba, int& width, int& height, Texel texel) {
    int levels = 0; for (int w = W, h = H; w > most || h > most; w = (std::max)(w / 2, 1), h = (std::max)(h / 2, 1)) ++levels;
    const int f = 1 << levels;
    if (levels > 2 || W % f || H % f) {
        rgba.resize(size_t(W) * H * 4); for (size_t k = 0; k < size_t(W) * H; ++k) texel(k, &rgba[k * 4]);
        width = W; height = H; halve(rgba, width, height, most); return;
    }
    const int w = W / f, h = H / f; rgba.resize(size_t(w) * h * 4); width = w; height = h;
    auto rows = [&](int y0, int y1) {
    for (int y = y0; y < y1; ++y) for (int x = 0; x < w; ++x) {
        uint8_t* d = &rgba[(size_t(y) * w + x) * 4];
        if (levels == 0) { texel(size_t(y) * W + x, d); continue; }
        int q[4][4];  // the four first halvings (one when levels is 1)
        const int n = levels == 2 ? 4 : 1;
        for (int i = 0; i < n; ++i) {
            const int sx = x * f + (levels == 2 ? 2 * (i % 2) : 0), sy = y * f + (levels == 2 ? 2 * (i / 2) : 0);
            uint8_t t[4][4]; texel(size_t(sy) * W + sx, t[0]); texel(size_t(sy) * W + sx + 1, t[1]); texel(size_t(sy + 1) * W + sx, t[2]); texel(size_t(sy + 1) * W + sx + 1, t[3]);
            for (int c = 0; c < 4; ++c) q[i][c] = (t[0][c] + t[1][c] + t[2][c] + t[3][c] + 2) >> 2;
        }
        for (int c = 0; c < 4; ++c) d[c] = uint8_t(levels == 2 ? (q[0][c] + q[1][c] + q[2][c] + q[3][c] + 2) >> 2 : q[0][c]);
    }
    };
    parallel(h, size_t(W) * H >= (1u << 20), rows);
}
// ncar::Builder::texture's first step: w x h to W x H, the mean of what each new pixel covers (integer division, as before).
inline void resample(const uint8_t* px, int w, int h, uint8_t* a, int W, int H, bool* alpha) {
    if (w == W && h == H) { memcpy(a, px, size_t(W) * H * 4); for (size_t k = 3; k < size_t(W) * H * 4 && !*alpha; k += 4) *alpha = a[k] < 250; return; }
    std::vector<int> xs(size_t(W) + 1); for (int x = 0; x < W; ++x) xs[x] = int(int64_t(x) * w / W);
    for (int y = 0; y < H; ++y) {
        const int y0 = int(int64_t(y) * h / H), y1 = (std::max)(y0 + 1, int(int64_t(y + 1) * h / H));
        for (int x = 0; x < W; ++x) {
            const int x0 = xs[x], x1 = (std::max)(x0 + 1, int(int64_t(x + 1) * w / W)), n = (x1 - x0) * (y1 - y0);
            int s[4] = {};
            for (int j = y0; j < y1; ++j) { const uint8_t* p = px + (size_t(j) * w + x0) * 4; for (int i = 0; i < x1 - x0; ++i, p += 4) { s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; s[3] += p[3]; } }
            uint8_t* d = a + (size_t(y) * W + x) * 4; for (int k = 0; k < 4; ++k) d[k] = uint8_t(s[k] / n);
            if (d[3] < 250) *alpha = true;
        }
    }
}
// Every 4x4 block of a W x H level through `block` (ncar::block), in rows of blocks, on up to three threads: the same bytes in
// the same order as one thread.
template <class Block> void blocks(const uint8_t* a, int W, int H, bool alpha, uint8_t* out, Block block) {
    const int bw = (W + 3) / 4, bh = (H + 3) / 4, bytes = alpha ? 16 : 8;
    auto rows = [&](int r0, int r1) {
        for (int by = r0; by < r1; ++by) for (int bx = 0; bx < bw; ++bx) {
            uint8_t b[64]; const int y = 4 * by, x = 4 * bx;
            for (int i = 0; i < 16; ++i) memcpy(b + 4 * i, &a[(size_t((std::min)(y + i / 4, H - 1)) * W + (std::min)(x + i % 4, W - 1)) * 4], 4);
            block(b, out + (size_t(by) * bw + bx) * bytes, alpha);
        }
    };
    const int threads = bw * bh >= 4096 ? 3 : 1;  // 256 x 256 and up
    if (threads == 1) { rows(0, bh); return; }
    std::vector<std::thread> t; const int step = (bh + threads - 1) / threads;
    for (int k = 1; k < threads; ++k) t.emplace_back(rows, (std::min)(bh, k * step), (std::min)(bh, (k + 1) * step));
    rows(0, (std::min)(bh, step));
    for (auto& x : t) x.join();
}
}  // namespace speed
