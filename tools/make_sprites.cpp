// Dibuja todos los sprites y fondos del juego y los guarda como PNG en assets/.
// Uso: make_sprites <carpeta>. Los PNG se pueden editar a mano con cualquier editor.
#include "../src/image.h"
#include "actors.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

struct P { double x, y; };
struct Ramp { u32 o, d, m, l; };  // contorno, oscuro, medio, luz

static const double PI = 3.14159265358979;
static const u32 INK = 0xFF120D1C;

static int hashi(int x, int y, int s = 0) {
    u32 h = u32(x) * 374761393u + u32(y) * 668265263u + u32(s) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return int((h ^ (h >> 16)) & 0xFFFF);
}
static double rnd(int x, int y, int s = 0) { return hashi(x, y, s) / 65536.0; }
static double noise1(double x, int s) {
    int i = int(floor(x)); double f = x - i; f = f * f * (3 - 2 * f);
    return rnd(i, 0, s) * (1 - f) + rnd(i + 1, 0, s) * f;
}
static double bayer(int x, int y) {
    static const int b[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    return (b[(y & 3) * 4 + (x & 3)] + 0.5) / 16;
}
static u32 ditherRamp(const std::vector<u32>& c, double v, int x, int y) {
    int i = int(floor(v + bayer(x, y)));
    return c[std::max(0, std::min(int(c.size()) - 1, i))];
}
static u32 shade(u32 c, double k) {
    auto f = [&](int s) { return u32(std::max(0.0, std::min(255.0, (c >> s & 255) * k))) << s; };
    return (c & 0xFF000000) | f(16) | f(8) | f(0);
}

static void rect(Image& g, int x, int y, int w, int h, u32 c) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) g.set(i, j, c);
}
static void disc(Image& g, double cx, double cy, double r, u32 c) {
    for (int y = int(cy - r - 1); y <= cy + r + 1; y++)
        for (int x = int(cx - r - 1); x <= cx + r + 1; x++)
            if ((x + .5 - cx) * (x + .5 - cx) + (y + .5 - cy) * (y + .5 - cy) <= r * r) g.set(x, y, c);
}
static void stroke(Image& g, P a, P b, double r, u32 c) {
    int n = int(std::hypot(b.x - a.x, b.y - a.y) * 2) + 1;
    for (int i = 0; i <= n; i++) disc(g, a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n, r, c);
}
static void line(Image& g, P a, P b, u32 c) {
    int n = int(std::max(fabs(b.x - a.x), fabs(b.y - a.y))) + 1;
    for (int i = 0; i <= n; i++) g.set(int(floor(a.x + (b.x - a.x) * i / n)), int(floor(a.y + (b.y - a.y) * i / n)), c);
}
static void limb(Image& g, P a, P b, double w, const Ramp& r) {
    double q = w / 2;
    stroke(g, a, b, q + 1, r.o);
    stroke(g, a, b, q, r.d);
    stroke(g, {a.x - .5, a.y - .5}, {b.x - .5, b.y - .5}, q - .45, r.m);
    if (w >= 4) stroke(g, {a.x - 1, a.y - .8}, {b.x - 1, b.y - .8}, q - 1.3, r.l);
}
static void poly(Image& g, const std::vector<P>& p, const Ramp& r) {
    double y0 = 1e9, y1 = -1e9;
    for (auto& v : p) { y0 = std::min(y0, v.y); y1 = std::max(y1, v.y); }
    for (int y = int(floor(y0)); y <= y1; y++) {
        double a = 1e9, b = -1e9;
        for (size_t i = 0; i < p.size(); i++) {
            P u = p[i], v = p[(i + 1) % p.size()];
            if (u.y > v.y) std::swap(u, v);
            double yy = y + .5;
            if (yy < u.y || yy >= v.y) continue;
            double x = u.x + (v.x - u.x) * (yy - u.y) / (v.y - u.y);
            a = std::min(a, x); b = std::max(b, x);
        }
        if (a > b) continue;
        int i0 = int(round(a)), i1 = int(round(b));
        for (int x = i0; x < i1; x++) {
            double t = (x + .5 - i0) / (i1 - i0);
            g.set(x, y, t < .3 ? r.l : t < .7 ? r.m : r.d);
        }
        g.set(i0 - 1, y, r.o); g.set(i1, y, r.o);
    }
    for (size_t i = 0; i < p.size(); i++) line(g, p[i], p[(i + 1) % p.size()], r.o);
}
static void art(Image& g, int x, int y, const std::vector<std::string>& rows, const std::map<char, u32>& pal) {
    for (size_t j = 0; j < rows.size(); j++)
        for (size_t i = 0; i < rows[j].size(); i++) {
            auto it = pal.find(rows[j][i]);
            if (it != pal.end()) g.set(x + int(i), y + int(j), it->second);
        }
}
static void outline(Image& g, u32 c) {
    Image s = g;
    for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++)
        if (!(s.get(x, y) >> 24) && ((s.get(x - 1, y) | s.get(x + 1, y) | s.get(x, y - 1) | s.get(x, y + 1)) >> 24))
            g.set(x, y, c);
}
static void paste(Image& d, const Image& s, int x, int y) {
    for (int j = 0; j < s.h; j++) for (int i = 0; i < s.w; i++) {
        u32 c = s.get(i, j);
        if (c >> 24 && d.in(x + i, y + j)) d.set(x + i, y + j, blend(d.get(x + i, y + j), c, c >> 24));
    }
}
// ------------------------------------------------------------ paleta (los personajes estan en actors.cpp)
static const Ramp STEEL{0xFF2A2F42, 0xFF5B6580, 0xFF8E9BB3, 0xFFD3DEEA};
static const Ramp DARKSTEEL{0xFF1D1C2B, 0xFF3A3A52, 0xFF5C5D7B, 0xFF9496B0};
static const Ramp BLUE{0xFF152047, 0xFF24408A, 0xFF3566C4, 0xFF63A0EE};
static const Ramp RED{0xFF3E0E1E, 0xFF7E1B2C, 0xFFB92E37, 0xFFE65D4E};
static const Ramp WINE{0xFF260A24, 0xFF4C1440, 0xFF7A2156, 0xFFAA3A6B};
static const Ramp BONE{0xFF4A3D3E, 0xFF9C8D7C, 0xFFD2C6A6, 0xFFF6EFD5};
static const Ramp LEATHER{0xFF2C1810, 0xFF56321F, 0xFF82502E, 0xFFB47B46};
static const Ramp GOLD{0xFF4E2C12, 0xFF9E6420, 0xFFE0A63A, 0xFFFFE38A};
static const Ramp SKIN{0xFF5A2B22, 0xFFB06B4B, 0xFFE2A074, 0xFFF9CDA0};
static const Ramp RUST{0xFF38201C, 0xFF6E4433, 0xFFA36A45, 0xFFC9A27C};

static const std::map<char, u32> PAL = {
    {'k', INK}, {'H', 0xFFA9693A}, {'h', 0xFF7B4526}, {'j', 0xFF4C2819}, {'s', 0xFFE2A074}, {'S', 0xFFF9CDA0},
    {'t', 0xFFB06B4B}, {'e', 0xFF1D2B5A}, {'b', 0xFFB92E37}, {'m', 0xFF9C4B3C}, {'W', 0xFFF6EFD5}, {'w', 0xFFD2C6A6},
    {'d', 0xFF9C8D7C}, {'r', 0xFFFF4A3A}, {'R', 0xFFE65D4E}, {'p', 0xFFB92E37}, {'L', 0xFFD3DEEA}, {'M', 0xFF8E9BB3},
    {'D', 0xFF5B6580}, {'y', 0xFFE0A63A}, {'Y', 0xFFFFE38A}, {'G', 0xFFC9CAD6}, {'g', 0xFF858699}, {'B', 0xFF63A0EE}};

enum Weapon { ROD, DAGGER, AXE, SWORD, RUSTY, EXCALIBUR };

static P go(P p, double deg, double len) { return {p.x + sin(deg * PI / 180) * len, p.y + cos(deg * PI / 180) * len}; }

static double weaponLen(Weapon w) {
    switch (w) { case ROD: return 25; case DAGGER: return 13; case AXE: return 21; case SWORD: return 27; case RUSTY: return 22; default: return 36; }
}
static void drawWeapon(Image& g, P h, double a, Weapon w) {
    double L = weaponLen(w);
    P tip = go(h, a, L);
    if (w == ROD) {
        limb(g, go(h, a, -8), tip, 2.2, LEATHER);
        limb(g, go(h, a, L - 1), tip, 3.4, LEATHER);
        return;
    }
    if (w == AXE) {
        limb(g, go(h, a, -5), tip, 2, LEATHER);
        P c = go(h, a, L - 5);
        poly(g, {go(c, a, -2), go(go(c, a, -7), a - 90, 9), go(go(c, a, 0), a - 90, 11), go(go(c, a, 7), a - 90, 8), go(c, a, 3)}, RUST);
        line(g, go(go(c, a, -6), a - 90, 8), go(go(c, a, 0), a - 90, 10), RUST.l);
        line(g, go(go(c, a, 0), a - 90, 10), go(go(c, a, 6), a - 90, 7), RUST.l);
        return;
    }
    const Ramp& blade = w == RUSTY ? RUST : STEEL;
    const Ramp& hilt = w == RUSTY || w == DAGGER ? LEATHER : GOLD;
    double t = w == EXCALIBUR ? 4 : w == DAGGER ? 2 : 2.8;
    limb(g, go(h, a, 3), tip, t, blade);
    line(g, go(h, a, 4), go(h, a, L - 1), blade.l);
    limb(g, go(h, a, -4), h, 2, LEATHER);
    double c = w == EXCALIBUR ? 6 : w == DAGGER ? 2.5 : 4;
    P m = go(h, a, 3);
    limb(g, go(m, a + 90, c), go(m, a - 90, c), 2, hilt);
    if (w == EXCALIBUR) disc(g, m.x, m.y, 1.5, 0xFFFF4A3A);
}

static const int FW = 128, FH = 96;

// ------------------------------------------------------------ escenarios
static void bricks(Image& g, int x, int y, int w, int h, const Ramp& r, int bw, int bh, int seed, std::function<bool(int, int)> in = nullptr) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) {
        if (in && !in(i, j)) continue;
        int row = (j - y) / bh, off = row % 2 * bw / 2, col = (i - x + off) / bw, u = (i - x + off) % bw, v = (j - y) % bh;
        double t = rnd(col, row, seed);
        u32 c = t < .22 ? shade(r.m, .86) : t > .85 ? shade(r.m, 1.12) : r.m;
        if (v == 0 || u == 0) c = r.o; else if (v == 1) c = shade(c, 1.22); else if (v == bh - 1 || u == bw - 1) c = shade(c, .78);
        if (rnd(i, j, seed + 9) > .96) c = shade(c, .8);
        g.set(i, j, c);
    }
}
static void planks(Image& g, int x, int y, int w, int h, const Ramp& r, int ph, bool vert, int seed) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) {
        int a = vert ? i - x : j - y, b = vert ? j : i, n = a / ph, u = a % ph;
        u32 c = shade(r.m, .88 + rnd(n, 0, seed) * .24);
        if (u == 0) c = r.o; else if (u == 1) c = shade(c, 1.18);
        else if (rnd(b / 9, a, seed) > .8) c = shade(c, .86);
        if ((b + hashi(n, 3, seed) % 60) % 60 == 0) c = r.o;
        g.set(i, j, c);
    }
}
static void windowLit(Image& g, int x, int y, int w, int h) {
    rect(g, x - 2, y - 2, w + 4, h + 4, LEATHER.o); rect(g, x - 1, y - 1, w + 2, h + 2, LEATHER.m);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
        g.set(x + i, y + j, ditherRamp({0xFFFFF0A8, 0xFFFFCB5C, 0xFFE8913A}, 2.4 * j / h, i, j));
    rect(g, x + w / 2, y, 1, h, LEATHER.o); rect(g, x, y + h / 2, w, 1, LEATHER.o);
}
static void torch(Image& g, int x, int y) {  // la llama la anima el juego en (x, y-4)
    limb(g, {double(x), double(y)}, {double(x), double(y + 9)}, 2, LEATHER);
    rect(g, x - 3, y - 1, 6, 3, DARKSTEEL.o); rect(g, x - 2, y - 1, 4, 2, DARKSTEEL.l);
}
static void pine(Image& g, int x, int base, int h, u32 c, u32 l) {
    for (int j = 0; j < h; j++) {
        double t = double(j) / h; int tier = j % std::max(5, h / 5);
        int w = int(1 + t * h * .26 + tier * .7 - 1);
        for (int i = -w; i <= w; i++) g.set(x + i, base - h + j, i < -w / 3 && rnd(i, j, x) > .35 ? l : c);
    }
    rect(g, x - 1, base - 1, 3, 4, c);
}
static void tree(Image& g, int x, int base, int h, int seed) {
    Ramp bark{0xFF17101F, 0xFF2A1C2C, 0xFF44303A, 0xFF69494A};
    limb(g, {double(x), double(base)}, {x + rnd(seed, 1) * 6 - 3, double(base - h)}, 9, bark);
    limb(g, {double(x), double(base)}, {double(x - 8), double(base + 2)}, 4, bark); limb(g, {double(x), double(base)}, {double(x + 8), double(base + 2)}, 4, bark);
    limb(g, {double(x), base - h * .6}, {double(x + 18), base - h * .85}, 4, bark); limb(g, {double(x), base - h * .55}, {double(x - 17), base - h * .8}, 4, bark);
    u32 cs[3] = {0xFF16263A, 0xFF21404A, 0xFF3C6655};
    for (int k = 0; k < 3; k++) for (int i = 0; i < 26; i++) {
        double a = rnd(i, seed, 5) * 2 * PI, r = sqrt(rnd(i, seed, 6));
        disc(g, x + cos(a) * r * 30 - k * 3, base - h - 6 + sin(a) * r * 19 - k * 5, 10 - k * 3.2, cs[k]);
    }
}
static void ground(Image& g, int y, u32 a, u32 b, u32 e, int seed) {
    for (int j = y; j < g.h; j++) for (int i = 0; i < g.w; i++) {
        double row = (j - y) / 5; int bw = 11, off = hashi(int(row), 1, seed) % bw, u = (i + off) % bw, col = (i + off) / bw;
        u32 c = blend(a, b, int(rnd(col, int(row), seed) * 255));
        if (u == 0 || (j - y) % 5 == 0) c = e; else if ((j - y) % 5 == 1) c = shade(c, 1.15);
        g.set(i, j, c);
    }
    rect(g, 0, y, g.w, 1, e);
}
static void flag(Image& g, int x, int y, const Ramp& r) {
    rect(g, x, y, 1, 26, 0xFF2A2235);
    for (int i = 0; i < 16; i++) { int d = int(sin(i * .6) * 1.6); int h = 9 - (i > 11 ? (i - 11) : 0); rect(g, x + 1 + i, y + 1 + d, 1, h, i % 6 < 3 ? r.m : r.d); }
}
static void crenel(Image& g, int x, int y, int w, const Ramp& r) {
    rect(g, x - 3, y, w + 6, 5, r.o); rect(g, x - 2, y + 1, w + 4, 3, r.l);
    for (int i = x - 3; i < x + w + 3 - 4; i += 9) { rect(g, i, y - 7, 6, 8, r.o); rect(g, i + 1, y - 6, 4, 7, r.m); rect(g, i + 1, y - 6, 4, 1, r.l); }
}
static void glowArch(Image& g, int cx, int base, int w, int h, std::vector<u32> c) {
    for (int j = 0; j < h; j++) for (int i = -w / 2; i < w / 2; i++) {
        if (j < w / 2 && hypot(i + .5, w / 2 - j) > w / 2.0) continue;
        g.set(cx + i, base - h + j, ditherRamp(c, (c.size() - 1.0) * (j / double(h)), i + 99, j));
    }
}
static void archFrame(Image& g, int cx, int base, int w, int h, const Ramp& r) {
    bricks(g, cx - w / 2 - 6, base - h - 6, w + 12, h + 6, r, 8, 6, 4, [&](int i, int j) {
        double u = i + .5 - cx; int t = j - (base - h);
        double R = w / 2.0;
        if (t < R) { double d = hypot(u, R - t); return d > R - .5 && d < R + 6; }
        return fabs(u) > R - .5;
    });
}

static const Ramp STONE{0xFF241E38, 0xFF3A3354, 0xFF544B73, 0xFF7C7299};
static const Ramp DSTONE{0xFF15131F, 0xFF25243A, 0xFF383850, 0xFF55567A};
static const Ramp PLASTER{0xFF4A3540, 0xFF84685F, 0xFFB89880, 0xFFDDC2A0};
static const Ramp TILE{0xFF33121F, 0xFF652431, 0xFF93383A, 0xFFBE5A48};

static void roof(Image& g, int x0, int x1, int t0, int t1, int y0, int y1, const Ramp& r, int seed) {
    for (int j = y0; j < y1; j++) {
        double t = double(j - y0) / (y1 - y0); int a = int(t0 + (x0 - t0) * t), b = int(t1 + (x1 - t1) * t);
        for (int i = a; i < b; i++) {
            int row = (j - y0) / 6, u = (i + row % 2 * 4) % 8, v = (j - y0) % 6;
            u32 c = shade(r.m, .8 + rnd((i + row % 2 * 4) / 8, row, seed) * .35);
            if (v == 5 || (u == 0 && v > 1)) c = r.o; else if (v == 0) c = shade(c, 1.2);
            g.set(i, j, c);
        }
        g.set(a, j, r.o); g.set(b, j, r.o);
    }
    rect(g, t0 - 1, y0 - 2, t1 - t0 + 3, 3, r.o); rect(g, t0, y0 - 1, t1 - t0 + 1, 1, r.l); rect(g, x0, y1, x1 - x0, 2, r.o);
}
static void ruin(Image& g, int x, int w, int h, int seed) {
    auto top = [=](int i) { return 196 - int(h * (.35 + .65 * noise1((i - x) / 9.0, seed))) - (i < x + 14 ? h / 4 : 0); };
    bricks(g, x, 196 - h - h / 3, w, h + h / 3, PLASTER, 12, 7, seed, [&](int i, int j) { return j > top(i); });
    for (int i = x; i < x + w; i++) { int t = top(i); rect(g, i, t, 1, 2, 0xFF1D1526); for (int j = 2; j < 12; j++) if (bayer(i, t + j) > j / 12.0) g.set(i, t + j, 0xFF2E2233); }
    rect(g, x + w / 2 - 7, 170, 15, 26, 0xFF17101F); rect(g, x + w / 2 - 6, 168, 13, 2, LEATHER.d);
    limb(g, {double(x + w - 10), 194}, {double(x + w - 34), 196.0 - h}, 4, {0xFF17101F, 0xFF2A1C24, 0xFF3E2A2C, 0xFF5B3E38});
    limb(g, {double(x + 4), 150}, {double(x + w / 2 + 8), 196.0 - h * .85}, 3, {0xFF17101F, 0xFF2A1C24, 0xFF3E2A2C, 0xFF5B3E38});
    for (int i = 0; i < 9; i++) { double a = x - 6 + rnd(i, seed, 2) * (w + 14); disc(g, a, 194, 3.5, PLASTER.o); disc(g, a - .5, 193.5, 2.5, i % 2 ? PLASTER.d : PLASTER.m); }
}

static void label(Image& g, int x, int y, int h, const char* s, const char* font, int weight, std::function<u32(int, int)> col, bool center) {
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), g.w, -g.h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits; HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); SelectObject(dc, b);
    HFONT f = CreateFontA(h, 0, 0, 0, weight, 0, 0, 0, ANSI_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, font);
    SelectObject(dc, f); SetTextColor(dc, 0xFFFFFF); SetBkMode(dc, TRANSPARENT); if (center) SetTextAlign(dc, TA_CENTER);
    TextOutA(dc, x, y, s, int(strlen(s))); GdiFlush();
    const u32* q = static_cast<u32*>(bits);
    for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++) if (q[j * g.w + i] & 0xFF) g.set(i, j, col(i, j));
    DeleteDC(dc); DeleteObject(b); DeleteObject(f);
}

// Relieve grande de un escenario, en pixeles hacia el jugador (0 = pared). Lo usa make_maps.
struct Relief {
    Image g;
    Relief(int w, int h) : g(w, h, enc(0)) {}
    static u32 enc(double z) { u32 v = u32(std::max(0.0, std::min(255.0, 64 + z * 4))); return 0xFF000000 | v << 16 | v << 8 | v; }
    void box(int x, int y, int w, int h, double z) { rect(g, x, y, w, h, enc(z)); }
    void column(int x, int y, int w, int h, double z, double bulge) {
        for (int i = 0; i < w; i++) { double u = (i + .5) / w * 2 - 1; rect(g, x + i, y, 1, h, enc(z + bulge * sqrt(1 - u * u))); }
    }
    void slope(int x, int y, int w, int h, double z0, double z1) { for (int j = 0; j < h; j++) rect(g, x, y + j, w, 1, enc(z0 + (z1 - z0) * j / h)); }
    void arch(int cx, int base, int w, int h, double z) {
        for (int j = 0; j < h; j++) for (int i = -w / 2; i < w / 2; i++) if (j >= w / 2 || hypot(i + .5, w / 2 - j) <= w / 2.0) g.set(cx + i, base - h + j, enc(z));
    }
    void ball(double cx, double cy, double r, double z) { for (int y = int(cy - r); y <= cy + r; y++) for (int x = int(cx - r); x <= cx + r; x++) { double d = hypot(x - cx, y - cy) / r; if (d < 1) g.set(x, y, enc(z + r * sqrt(1 - d * d))); } }
    void save(const std::string& d, const char* n) { CreateDirectoryA((d + "/relief").c_str(), nullptr); savePng(d + "/relief/" + n + ".png", g); }
};

static void backgrounds(const std::string& d) {
    {   // cielo del atardecer
        Image g(480, 270);
        std::vector<u32> c = {0xFF151231, 0xFF231A47, 0xFF3A235B, 0xFF5D2E69, 0xFF8D3D6D, 0xFFC05568, 0xFFE67F5E, 0xFFF7B36C, 0xFFFFDC95};
        for (int y = 0; y < 270; y++) for (int x = 0; x < 480; x++) g.set(x, y, ditherRamp(c, y / 200.0 * 8.3 - .4, x, y));
        for (int i = 0; i < 90; i++) { int x = hashi(i, 1) % 480, y = hashi(i, 2) % 85; g.set(x, y, i % 3 ? 0xFFB9A6D8 : 0xFFFFF3D6); }
        for (int y = 0; y < 270; y++) for (int x = 0; x < 480; x++) { double r = hypot(x - 118, y - 146); if (r < 24) g.set(x, y, 0xFFFFF1C0); else if (r < 40 && bayer(x, y) > (r - 24) / 16) g.set(x, y, 0xFFFFDC95); }
        for (int k = 0; k < 9; k++) {
            int cx = hashi(k, 7) % 480, cy = 45 + hashi(k, 8) % 95, L = 40 + hashi(k, 9) % 60;
            for (int x = -L; x < L; x++) { int h = int((1 - fabs(double(x)) / L) * (3 + 5 * noise1((x + L) / 11.0, k + 40))); for (int j = 0; j < h; j++) g.set(cx + x, cy - j, j == h - 1 ? 0xFFF09A72 : cy > 95 ? 0xFFA9486B : 0xFF55295F); }
        }
        savePng(d + "/sky.png", g);
    }
    {   // montanas y bosque lejano
        Image g(800, 270);
        for (int x = 0; x < 800; x++) {
            int a = 118 - int(46 * noise1(x / 63.0, 1) + 18 * noise1(x / 17.0, 2) + 5 * noise1(x / 5.0, 3)) + 40;
            for (int y = a; y < 270; y++) g.set(x, y, y - a < 3 ? 0xFF8C4A72 : ditherRamp({0xFF5E3468, 0xFF7A4070}, (y - a) / 60.0, x, y));
        }
        for (int x = 0; x < 800; x++) {
            int a = 172 - int(26 * noise1(x / 48.0, 11) + 6 * noise1(x / 9.0, 12));
            for (int y = a; y < 270; y++) g.set(x, y, 0xFF34214A);
        }
        for (int i = 0; i < 110; i++) { int x = hashi(i, 21) % 800; pine(g, x, 186 + hashi(i, 22) % 8, 20 + hashi(i, 23) % 20, i % 2 ? 0xFF2A1C40 : 0xFF241838, 0xFF3D2850); }
        savePng(d + "/hills.png", g);
    }
    {   // Camelot
        Image g(1200, 270);
        // castillo (el rey)
        bricks(g, 985, 34, 110, 162, STONE, 12, 7, 31); crenel(g, 985, 34, 110, STONE);
        flag(g, 1040, 2, WINE);
        for (int i = 0; i < 4; i++) { rect(g, 1000 + i * 25, 54, 5, 14, STONE.o); rect(g, 1001 + i * 25, 55, 3, 12, 0xFFFF5A3C); }
        bricks(g, 880, 104, 320, 92, STONE, 12, 7, 32); crenel(g, 880, 104, 320, STONE);
        for (int t : {900, 1130}) {
            bricks(g, t, 62, 48, 134, STONE, 12, 7, t); crenel(g, t, 62, 48, STONE); flag(g, t + 24, 30, WINE);
            for (int y : {82, 124}) { rect(g, t + 21, y, 6, 15, STONE.o); rect(g, t + 22, y + 1, 4, 13, 0xFFFF5A3C); }
            for (int y = 62; y < 196; y++) for (int x = t + 36; x < t + 48; x++) if (bayer(x, y) < (x - t - 30) / 22.0) g.set(x, y, shade(g.get(x, y), .72));
        }
        glowArch(g, 1040, 196, 44, 64, {0xFF20101F, 0xFF4A1426, 0xFF90242A, 0xFFE0512F});
        archFrame(g, 1040, 196, 44, 64, {0xFF1B1630, 0xFF4A426A, 0xFF6F6690, 0xFF9A90B5});
        for (int x = 1021; x < 1062; x += 8) for (int y = 134; y < 160; y++) if (hypot(x - 1040, std::max(0, 154 - y)) < 22) rect(g, x, y, 2, 1, INK);
        for (int y = 140; y < 160; y += 8) for (int x = 1019; x < 1062; x++) if (hypot(x - 1040, std::max(0, 154 - y)) < 22) g.set(x, y, INK);
        for (int x : {1000, 1080}) torch(g, x, 160);
        for (int k : {962, 1104}) { rect(g, k, 116, 16, 44, WINE.o); rect(g, k + 1, 116, 14, 42, WINE.m); rect(g, k + 1, 116, 4, 42, WINE.l); rect(g, k + 6, 126, 4, 14, GOLD.m); rect(g, k + 3, 130, 10, 3, GOLD.m); }
        // mazmorra
        for (int y = 128; y < 196; y++) for (int x = 690; x < 800; x++) {
            double e = 1 - pow(fabs(x - 745.0) / 55, 2.6); if (196 - y < 64 * e + 3 * noise1(x / 6.0, 8)) {
                double n = rnd(x / 9, y / 7, 77) * .5 + rnd(x / 3, y / 3, 78) * .25; g.set(x, y, ditherRamp({0xFF241E30, 0xFF383048, 0xFF514663, 0xFF6E6080}, n * 2.6 + (y < 150 ? .9 : 0) - (x - 745) / 60.0, x, y)); }
        }
        glowArch(g, 745, 196, 34, 46, {0xFF08060E, 0xFF0D0A16, 0xFF17121F, 0xFF2A1F28});
        for (int i = 0; i < 4; i++) rect(g, 729 + i * 2, 192 - i * 4, 32 - i * 4, 2, shade(STONE.m, 1 - i * .2));
        archFrame(g, 745, 196, 34, 46, STONE);
        torch(g, 718, 166); torch(g, 772, 166);
        art(g, 738, 134, {"..kkkkkk..", ".kWWWWwwk.", "kWWWwwwwwk", "kWkkwwkkwk", "kwkkwwkkwk", ".kwwkkwwk.", "..kwkwkk..", "...kkkk..."}, PAL);
        // casas en ruinas
        ruin(g, 420, 84, 62, 3); ruin(g, 540, 70, 48, 14); ruin(g, 834, 40, 34, 25);
        // tienda
        bricks(g, 208, 178, 124, 18, STONE, 12, 6, 5);
        rect(g, 210, 128, 120, 51, PLASTER.m);
        for (int y = 128; y < 179; y++) for (int x = 210; x < 330; x++) if (rnd(x / 3, y / 2, 4) > .82) g.set(x, y, shade(PLASTER.m, .92));
        for (int x : {210, 246, 284, 325}) { rect(g, x, 128, 5, 52, LEATHER.o); rect(g, x + 1, 128, 3, 52, LEATHER.m); rect(g, x + 1, 128, 1, 52, LEATHER.l); }
        rect(g, 210, 176, 120, 4, LEATHER.o); rect(g, 210, 177, 120, 2, LEATHER.m);
        line(g, {215, 175}, {245, 129}, LEATHER.o); line(g, {216, 175}, {246, 129}, LEATHER.m); line(g, {217, 175}, {247, 129}, LEATHER.o);
        windowLit(g, 298, 144, 18, 20);
        planks(g, 254, 148, 26, 48, LEATHER, 5, true, 9); rect(g, 252, 146, 30, 2, LEATHER.o); rect(g, 252, 146, 2, 50, LEATHER.o); rect(g, 280, 146, 2, 50, LEATHER.o);
        rect(g, 274, 172, 3, 3, GOLD.l);
        roof(g, 198, 342, 222, 318, 84, 130, TILE, 6);
        rect(g, 300, 68, 14, 26, STONE.o); bricks(g, 301, 69, 12, 24, STONE, 6, 5, 8);
        rect(g, 332, 142, 26, 2, LEATHER.o); rect(g, 336, 144, 1, 4, INK); rect(g, 356, 144, 1, 4, INK);
        rect(g, 333, 148, 27, 16, LEATHER.o); rect(g, 334, 149, 25, 14, LEATHER.l);
        art(g, 335, 153, {"kk.kkk.kk.kk..kk.", "k...k.k.k.k.k.k..", "kk..k.k.k.kk..kk.", ".k..k.k.k.k.k.k..", "kk..k..k..k.k.kk."}, PAL);
        for (int k = 0; k < 2; k++) { poly(g, {{186.0 + k * 13, 182}, {197.0 + k * 13, 182}, {196.0 + k * 13, 195}, {187.0 + k * 13, 195}}, LEATHER); rect(g, 186 + k * 13, 186, 11, 1, STEEL.d); rect(g, 186 + k * 13, 191, 11, 1, STEEL.d); }
        // bosque
        for (int i = 0; i < 6; i++) tree(g, 4 + i * 27 + (i % 2) * 6, 196, 74 + hashi(i, 4) % 40, i + 1);
        tree(g, 640, 196, 58, 17);
        // cartel y cerca
        rect(g, 384, 168, 4, 28, LEATHER.o); rect(g, 385, 168, 2, 28, LEATHER.m);
        poly(g, {{374, 166}, {396, 166}, {403, 171}, {396, 176}, {374, 176}}, LEATHER);
        for (int i = 0; i < 4; i++) { rect(g, 655 + i * 9, 180, 4, 16, LEATHER.o); rect(g, 656 + i * 9, 181, 2, 15, LEATHER.d); } rect(g, 653, 185, 34, 3, LEATHER.d);
        ground(g, 196, 0xFF453850, 0xFF584660, 0xFF261C33, 3);
        for (int i = 0; i < 260; i++) { int x = hashi(i, 61) % 1200; if (x > 880) continue; int h = 2 + hashi(i, 62) % 4; for (int j = 0; j < h; j++) g.set(x + (j > 2), 196 - j, i % 3 ? 0xFF2B4A48 : 0xFF4E7A58); }
        savePng(d + "/town.png", g);
        Relief z(1200, 270);
        z.box(985, 34, 110, 162, 0); z.box(982, 27, 116, 12, 4);
        z.box(880, 104, 320, 92, 7); z.box(877, 97, 323, 12, 11);
        for (int t : {900, 1130}) { z.column(t, 62, 48, 134, 10, 12); z.column(t - 3, 55, 54, 12, 14, 12); for (int y : {82, 124}) z.box(t + 21, y, 6, 15, 14); }
        z.arch(1040, 196, 56, 70, 13); z.arch(1040, 196, 44, 64, -8);
        for (int k : {962, 1104}) z.column(k, 116, 16, 44, 9, 2);
        for (int x : {1000, 1080}) z.column(x - 3, 159, 6, 12, 10, 4);
        for (int y = 128; y < 196; y++) for (int x = 690; x < 800; x++) { double u = (x - 745) / 56.0, v = (196 - y) / 66.0, q = 1 - u * u - v * v; if (q > 0) z.g.set(x, y, Relief::enc(26 * sqrt(q) + 7 * noise1(x / 6.0, 8) * rnd(x / 9, y / 7, 77))); }
        z.arch(745, 196, 46, 52, 27); z.arch(745, 196, 34, 46, -10); z.ball(743, 138, 5, 24);
        for (int x : {718, 772}) z.column(x - 3, 165, 6, 12, 22, 4);
        z.box(414, 100, 98, 96, 6); z.box(534, 100, 84, 96, 6); z.box(828, 140, 50, 56, 5); z.box(455, 168, 15, 28, -4); z.box(568, 168, 15, 28, -4); z.box(847, 168, 15, 28, -4);
        z.box(208, 178, 124, 18, 9); z.box(210, 128, 120, 51, 5); for (int x : {210, 246, 284, 325}) z.box(x, 128, 5, 52, 8); z.box(210, 176, 120, 4, 8);
        z.box(252, 146, 30, 50, 8); z.box(254, 148, 26, 48, 3); z.box(296, 142, 22, 24, 7); z.box(298, 144, 18, 20, 3);
        z.slope(196, 84, 150, 48, 3, 20); z.box(300, 68, 14, 26, 14);
        z.box(332, 142, 28, 2, 9); z.box(333, 148, 27, 16, 10); for (int k = 0; k < 2; k++) z.column(186 + k * 13, 182, 11, 14, 10, 5);
        for (int i = 0; i < 6; i++) z.column(4 + i * 27 + (i % 2) * 6 - 5, 90, 10, 106, 0, 6);
        z.column(635, 130, 10, 66, 0, 6); z.box(374, 166, 30, 11, 5); z.column(384, 177, 4, 19, 2, 2);
        z.save(d, "town");
    }
    {   // tienda por dentro
        Image g(480, 270);
        planks(g, 0, 0, 480, 196, {0xFF24130F, 0xFF47291C, 0xFF63402A, 0xFF885A38}, 14, true, 3);
        rect(g, 0, 0, 480, 26, 0xFF24130F); planks(g, 0, 2, 480, 20, LEATHER, 10, false, 4);
        for (int x : {90, 390}) { rect(g, x, 0, 12, 196, LEATHER.o); rect(g, x + 1, 0, 10, 196, LEATHER.d); rect(g, x + 2, 0, 3, 196, LEATHER.m); }
        windowLit(g, 30, 74, 38, 44);
        for (int s = 0; s < 3; s++) {
            int y = 80 + s * 32; rect(g, 228, y, 142, 5, LEATHER.o); rect(g, 229, y + 1, 140, 2, LEATHER.l);
            for (int i = 0; i < 10; i++) {
                int x = 234 + i * 13 + hashi(i, s) % 4, k = hashi(i, s, 8) % 4; if (hashi(i, s, 3) % 7 == 0) continue;
                Ramp r = k == 0 ? RED : k == 1 ? BLUE : k == 2 ? Ramp{0xFF133322, 0xFF22663A, 0xFF3FA25A, 0xFF8BE08A} : GOLD;
                disc(g, x + 4, y - 5, 5, r.o); disc(g, x + 4, y - 5, 4, r.m); disc(g, x + 5, y - 4, 2.5, r.d); g.set(x + 2, y - 7, 0xFFFFFFFF); g.set(x + 2, y - 6, r.l);
                rect(g, x + 2, y - 13, 4, 4, r.o); rect(g, x + 3, y - 12, 2, 4, 0xFFBFD6E6); rect(g, x + 2, y - 14, 4, 2, LEATHER.m);
            }
        }
        // exhibidor de armas
        planks(g, 112, 62, 98, 66, LEATHER, 11, false, 5); rect(g, 110, 60, 102, 2, LEATHER.o); rect(g, 110, 128, 102, 2, LEATHER.o); rect(g, 110, 60, 2, 70, LEATHER.o); rect(g, 210, 60, 2, 70, LEATHER.o);
        Weapon ws[3] = {DAGGER, AXE, SWORD}; for (int i = 0; i < 3; i++) { Image w(FW, FH); drawWeapon(w, {40, 60}, 180, ws[i]); outline(w, INK); paste(g, w, 130 - 40 + i * 30, 112 - 60); }
        poly(g, {{118, 146}, {144, 146}, {142, 194}, {120, 194}}, LEATHER); for (int y : {156, 182}) rect(g, 119, y, 25, 3, DARKSTEEL.m);
        limb(g, {156, 194}, {150, 150}, 2, LEATHER); limb(g, {162, 194}, {164, 146}, 2.4, STEEL);
        planks(g, 0, 196, 480, 74, LEATHER, 9, false, 7);
        for (int y = 196; y < 200; y++) rect(g, 0, y, 480, 1, shade(LEATHER.o, 1 + (y - 196) * .3));
        savePng(d + "/store.png", g);
        Relief z(480, 270);
        z.box(0, 0, 480, 24, 12); for (int x : {90, 390}) z.box(x, 0, 12, 196, 9);
        z.box(28, 72, 42, 48, 3); z.box(30, 74, 38, 44, -3);
        for (int s = 0; s < 3; s++) { z.box(228, 80 + s * 32, 142, 5, 11); for (int i = 0; i < 10; i++) if (hashi(i, s, 3) % 7) { int x = 234 + i * 13 + hashi(i, s) % 4; z.box(x + 2, 66 + s * 32, 4, 6, 5); z.ball(x + 4, 75 + s * 32, 5, 3); } }
        z.box(110, 60, 102, 70, 4); z.box(112, 62, 98, 66, 2); z.column(118, 146, 26, 48, 2, 11); z.column(149, 148, 6, 48, 2, 3); z.column(160, 146, 6, 48, 2, 3);
        z.save(d, "store");
Image c(214, 66);  // mostrador, delante del vendedor
        planks(c, 5, 11, 204, 55, LEATHER, 17, true, 12);
        rect(c, 0, 0, 214, 12, LEATHER.o); rect(c, 1, 1, 212, 9, LEATHER.l); rect(c, 1, 6, 212, 4, LEATHER.m);
        for (int x : {5, 105, 202}) { rect(c, x, 11, 8, 55, LEATHER.o); rect(c, x + 1, 11, 6, 55, LEATHER.m); rect(c, x + 1, 11, 2, 55, LEATHER.l); }
        rect(c, 4, 62, 206, 4, LEATHER.o); rect(c, 5, 62, 204, 2, LEATHER.m);
        savePng(d + "/counter.png", c);
        Relief zc(214, 66); zc.box(0, 0, 214, 12, 8); for (int x : {5, 105, 202}) zc.column(x, 12, 8, 54, 2, 3); zc.box(4, 62, 206, 4, 4); zc.save(d, "counter");
    }
    auto pillar = [](Image& g, int x, const Ramp& r, int w) {
        bricks(g, x, 0, w, 196, r, w + 40, 16, x);
        for (int y = 0; y < 196; y++) { g.set(x, y, r.o); g.set(x + w - 1, y, r.o); rect(g, x + 1, y, 3, 1, shade(g.get(x + 1, y), 1.3)); rect(g, x + w - 6, y, 5, 1, shade(g.get(x + w - 3, y), .65)); }
        for (int y : {24, 184}) { rect(g, x - 5, y, w + 10, 12, r.o); rect(g, x - 4, y + 1, w + 8, 9, r.m); rect(g, x - 4, y + 1, w + 8, 2, r.l); }
    };
    {   // mazmorra
        Image g(640, 270);
        bricks(g, 0, 0, 640, 196, DSTONE, 18, 10, 41);
        for (int i = 0; i < 640; i++) { int h = int(5 + 9 * noise1(i / 7.0, 5)); h = int(h * std::min(1.0, std::max(0.0, noise1(i / 40.0, 6) - .4) * 4)); for (int j = 0; j < h; j++) g.set(i, 26 + j, rnd(i / 2, j / 2, 6) > .6 ? 0xFF3A5E48 : 0xFF2A443C); rect(g, i, 0, 1, 26, 0xFF0E0D17); }
        for (int x : {110, 270, 430, 590}) pillar(g, x, {0xFF15131F, 0xFF2C2B42, 0xFF444462, 0xFF6A6B90}, 24);
        for (int x : {190, 350, 510}) torch(g, x, 104);
        glowArch(g, 40, 196, 42, 70, {0xFF5D2E69, 0xFFC05568, 0xFFF7B36C, 0xFFFFDC95}); archFrame(g, 40, 196, 42, 70, {0xFF15131F, 0xFF2C2B42, 0xFF505070, 0xFF7A7BA0});
        for (int x : {230, 395, 470}) { for (int y = 26; y < 92; y += 6) { rect(g, x, y, 3, 5, 0xFF0E0D17); rect(g, x + 1, y + 1, 1, 3, DARKSTEEL.m); } rect(g, x - 3, 92, 9, 7, 0xFF0E0D17); rect(g, x - 2, 93, 7, 5, DARKSTEEL.m); rect(g, x, 95, 3, 3, 0xFF0E0D17); }
        for (int x : {310, 552}) { rect(g, x - 14, 116, 30, 34, 0xFF08070D); for (int i = 0; i < 4; i++) rect(g, x - 11 + i * 7, 116, 3, 34, DARKSTEEL.d); rect(g, x - 16, 114, 34, 3, DARKSTEEL.m); rect(g, x - 16, 149, 34, 3, DARKSTEEL.m); }
        ground(g, 196, 0xFF2B2A3E, 0xFF37364E, 0xFF13121C, 8);
        for (int x : {160, 330, 485, 612}) { limb(g, {double(x), 194}, {double(x + 11), 192}, 1.8, BONE); limb(g, {double(x + 4), 190}, {double(x + 13), 195}, 1.8, BONE); art(g, x - 10, 186, {"..kkkkkk..", ".kWWWWwwk.", "kWWWwwwwwk", "kWkkwwkkwk", "kwkkwwkkwk", ".kwwkkwwk.", "..kwkwkk..", "...kkkk..."}, PAL); }
        savePng(d + "/dungeon.png", g);
        Relief z(640, 270);
        z.box(0, 0, 640, 26, -8); for (int x : {110, 270, 430, 590}) { z.column(x, 0, 24, 196, 4, 13); for (int y : {24, 184}) z.column(x - 5, y, 34, 12, 8, 14); }
        z.arch(40, 196, 54, 76, 7); z.arch(40, 196, 42, 70, -8);
        for (int x : {190, 350, 510}) z.column(x - 3, 103, 6, 12, 3, 4);
        for (int x : {230, 395, 470}) { z.column(x, 26, 3, 66, 3, 2); z.box(x - 3, 92, 9, 7, 5); }
        for (int x : {310, 552}) { z.box(x - 16, 114, 34, 38, 3); z.box(x - 14, 117, 30, 32, -9); for (int i = 0; i < 4; i++) z.column(x - 11 + i * 7, 117, 3, 32, 1, 2); }
        for (int x : {160, 330, 485, 612}) z.ball(x - 5, 190, 5, 10);
        z.save(d, "dungeon");
    }
}

// Fondos de combate: los mismos lugares vistos de cerca, a la escala de los personajes grandes.
static void closeups(const std::string& d) {
    const int CX = 248;  // 8 pixeles de margen a cada lado para el temblor de los golpes
    auto pillar = [](Image& g, Relief& z, int x, int w, const Ramp& r) {
        bricks(g, x, 0, w, 196, r, w * 2 + 20, 30, x + 5);
        for (int y = 0; y < 196; y++) for (int i = 0; i < w; i++) { double u = (i + .5) / w; g.set(x + i, y, shade(g.get(x + i, y), 1.2 - .62 * u)); }
        rect(g, x, 0, 1, 196, r.o); rect(g, x + w - 1, 0, 1, 196, r.o);
        z.column(x, 0, w, 196, 6, 24);
        for (int q : {0, 1}) { int y = q ? 172 : 44, e = 9; rect(g, x - e, y, w + 2 * e, 24, r.o); rect(g, x - e + 1, y + 1, w + 2 * e - 2, 22, r.m); rect(g, x - e + 1, y + 1, w + 2 * e - 2, 3, r.l); rect(g, x - e + 1, y + 15, w + 2 * e - 2, 2, r.d); z.column(x - e, y, w + 2 * e, 24, 12, 27); z.column(x - e, y + 15, w + 2 * e, 3, 9, 26); }
    };
    auto bigTorch = [](Image& g, Relief& z, int x, int y) {
        rect(g, x - 6, y + 8, 12, 16, DARKSTEEL.o); rect(g, x - 5, y + 9, 10, 14, DARKSTEEL.d); z.box(x - 6, y + 8, 12, 16, 4);
        limb(g, {double(x), double(y)}, {double(x), double(y + 26)}, 5, LEATHER); z.column(x - 3, y, 7, 29, 8, 5);
        rect(g, x - 6, y - 3, 12, 7, DARKSTEEL.o); rect(g, x - 5, y - 2, 10, 5, DARKSTEEL.m); rect(g, x - 5, y - 2, 4, 5, DARKSTEEL.l); z.column(x - 6, y - 3, 12, 7, 9, 7);
    };
    {
        Image g(496, 270); Relief z(496, 270);
        bricks(g, 0, 0, 496, 196, DSTONE, 38, 21, 141);
        for (int i = 0; i < 496; i++) { double a = noise1(i / 60.0, 6); int h = int((8 + 34 * noise1(i / 13.0, 5) + 8 * noise1(i / 3.0, 15)) * std::max(0.0, a - .35) * 2); for (int j = 0; j < h; j++) if (rnd(i, j, 8) > .12) g.set(i, 22 + j, rnd(i / 2, j / 3, 6) > .62 ? 0xFF3C6655 : rnd(i / 3, j / 2, 7) > .4 ? 0xFF21404A : 0xFF16263A); }
        // celda con barrotes
        rect(g, CX - 44, 70, 88, 74, 0xFF0C0A13); z.box(CX - 44, 70, 88, 74, -14);
        archFrame(g, CX, 144, 76, 80, {0xFF15131F, 0xFF2C2B42, 0xFF505070, 0xFF7A7BA0});
        for (int j = 60; j < 144; j++) for (int i = -44; i < 44; i++) { double r = j < 102 ? hypot(i + .5, 102 - j) : fabs(i + .5); if (r > 37.5 && r < 44 && j > 57) z.g.set(CX + i, j, Relief::enc(7)); else if (r >= 44) { z.g.set(CX + i, j, Relief::enc(0)); if (j >= 70) g.set(CX + i, j, DSTONE.m); } }
        for (int i = 0; i < 6; i++) { int x = CX - 31 + i * 12; rect(g, x - 1, 70, 6, 74, INK); rect(g, x, 70, 4, 74, DARKSTEEL.m); rect(g, x, 70, 1, 74, DARKSTEEL.l); z.column(x - 1, 70, 6, 74, 0, 4); }
        rect(g, CX - 38, 104, 76, 6, INK); rect(g, CX - 38, 105, 76, 4, DARKSTEEL.m); rect(g, CX - 38, 105, 76, 1, DARKSTEEL.l); z.box(CX - 38, 104, 76, 6, 4);
        rect(g, CX - 50, 142, 100, 8, DSTONE.o); rect(g, CX - 49, 143, 98, 6, 0xFF505070); rect(g, CX - 49, 143, 98, 1, 0xFF7A7BA0); z.box(CX - 50, 142, 100, 8, 11);
        for (int x : {14, 436}) pillar(g, z, x, 46, {0xFF15131F, 0xFF2C2B42, 0xFF444462, 0xFF6A6B90});
        for (int x : {CX - 98, CX + 98}) bigTorch(g, z, x, 104);
        for (int x : {92, 402}) for (int k = 0; k < 9; k++) { int y = 22 + k * 11; if (k % 2) { rect(g, x + 2, y, 3, 12, INK); rect(g, x + 3, y + 1, 1, 10, DARKSTEEL.l); } else { rect(g, x, y, 7, 12, INK); rect(g, x + 1, y + 1, 5, 10, DARKSTEEL.m); rect(g, x + 2, y + 3, 3, 6, DSTONE.d); } z.column(x, y, 7, 12, 3, 3); }
        savePng(d + "/battle_dungeon.png", g); z.save(d, "battle_dungeon");
    }
    {
        Image g(496, 270); Relief z(496, 270);
        Ramp r{0xFF1A1228, 0xFF2E2142, 0xFF43305A, 0xFF694C7E};
        bricks(g, 0, 0, 496, 196, r, 40, 22, 151);
        for (int y = 0; y < 128; y++) for (int x = CX - 74; x < CX + 74; x++) {  // vitral
            double u = x + .5 - CX, v = 78 - y, R0 = v > 0 ? hypot(u, v) : fabs(u);
            if (R0 > 72) continue;
            double R = hypot(u, y - 78.0), a = (atan2(y - 78.0, u) + PI) / (2 * PI) * 16; int s = int(a), k = int(R / 15);
            static const u32 gl[5] = {0xFFFFB347, 0xFFE0412F, 0xFF8C2AA0, 0xFF3566C4, 0xFFD8305A};
            u32 c = gl[(s * (k % 2 ? 1 : 3) + k * 2) % 5];
            double e = fabs(a - round(a)) * R * 2 * PI / 16;
            if (fmod(R, 15) < 1.6 || e < .9 || R0 > 69) c = INK;
            g.set(x, y, c); z.g.set(x, y, Relief::enc(R0 > 66 ? 5 : -5));
        }
        for (int x : {8, 442}) pillar(g, z, x, 46, {0xFF1A1228, 0xFF3C2A52, 0xFF5C4478, 0xFF8D6FA8});
        for (int x : {74, 382}) {  // estandartes
            for (int i = 0; i < 40; i++) { int h = 118 + (i < 20 ? i : 39 - i) / 2; double f = sin(i * .55) * 1.8; rect(g, x + i, 34, 1, h, i == 0 || i == 39 ? WINE.o : f > .8 ? WINE.l : f < -.8 ? WINE.d : WINE.m); rect(g, x + i, 34 + h - 4, 1, 3, GOLD.m); z.box(x + i, 34, 1, h, 5 + f); }
            rect(g, x - 4, 30, 48, 5, GOLD.o); rect(g, x - 3, 31, 46, 3, GOLD.m); rect(g, x - 3, 31, 46, 1, GOLD.l); z.box(x - 4, 30, 48, 5, 9);
            rect(g, x + 17, 66, 6, 48, GOLD.m); rect(g, x + 17, 66, 2, 48, GOLD.l); rect(g, x + 9, 78, 22, 6, GOLD.m); rect(g, x + 9, 78, 22, 2, GOLD.l);
        }
        auto box = [&](int x, int y, int w, int h, const Ramp& c, double zz, double bulge) { rect(g, CX + x, y, w, h, c.o); for (int i = 1; i < w - 1; i++) rect(g, CX + x + i, y + 1, 1, h - 2, i < w * .25 ? c.l : i < w * .72 ? c.m : c.d); z.column(CX + x, y, w, h, zz, bulge); };
        for (int i = 0; i < 3; i++) { int w = 156 - i * 18; rect(g, CX - w / 2, 188 - i * 8, w, 8, STONE.o); rect(g, CX - w / 2 + 1, 189 - i * 8, w - 2, 6, STONE.m); rect(g, CX - w / 2 + 1, 189 - i * 8, w - 2, 2, STONE.l); z.box(CX - w / 2, 188 - i * 8, w, 8, 26 - i * 5); }
        box(-40, 66, 80, 106, GOLD, 10, 2); box(-33, 76, 66, 94, RED, 7, 6);
        for (int j = 0; j < 5; j++) for (int i = 0; i < 4; i++) { int x = CX - 24 + i * 16, y = 84 + j * 13; disc(g, x, y, 2.4, GOLD.o); disc(g, x, y, 1.5, GOLD.l); z.ball(x, y, 2.4, 12); }
        box(-34, 140, 68, 14, RED, 17, 6); box(-34, 153, 68, 18, GOLD, 16, 2);
        for (int s : {-54, 36}) { box(s, 128, 18, 44, GOLD, 18, 7); box(s - 2, 122, 22, 9, GOLD, 21, 8); }
        for (int x : {-36, 0, 36}) { disc(g, CX + x, 62, 9, GOLD.o); disc(g, CX + x, 62, 8, GOLD.m); disc(g, CX + x - 2, 60, 4, GOLD.l); disc(g, CX + x, 62, 3, 0xFFFF4A3A); z.ball(CX + x, 62, 9, 12); }
        for (int x : {CX - 98, CX + 98}) bigTorch(g, z, x, 112);
        savePng(d + "/battle_throne.png", g); z.save(d, "battle_throne");
    }
}

// ------------------------------------------------------------ el bosque
static const Ramp BARK{0xFF17101F, 0xFF2A1C2C, 0xFF44303A, 0xFF69494A};
static const Ramp ROCK{0xFF15131F, 0xFF2C2B42, 0xFF444462, 0xFF6A6B90};
static const u32 LEAF[3] = {0xFF16263A, 0xFF21404A, 0xFF3C6655};

static void trunk(Image& g, Relief& z, int x, int base, int w, int seed, int moss = 60) {
    for (int y = 0; y < base; y++) {
        double k = std::exp(-(base - y) / (w * .55)), half = w / 2.0 * (1 + 1.0 * k + .16 * (noise1(y / 23.0, seed) - .5)), c = x + 7 * (noise1(y / 60.0, seed + 1) - .5) * (base - y) / double(base);
        for (int i = int(c - half); i <= int(c + half); i++) {
            double u = (i + .5 - c) / half, ridge = noise1((i - c) / half * w * .22 + 40 + 1.5 * noise1(y / 17.0, seed + 5), seed + 2), crack = rnd(i / 2, y / 9, seed);
            if (std::fabs(u) > 1) continue;
            double v = .62 - u * .55 + (ridge - .5) * 1.1 + (crack > .86 ? -.45 : 0);
            u32 col = v < .22 ? BARK.o : v < .5 ? BARK.d : v < .86 ? BARK.m : BARK.l;
            if (u < .25 && base - y < moss && noise1(y / 6.0 + i / 9.0, seed + 7) > .42 + (base - y) / (moss * 2.2)) col = rnd(i / 2, y / 2, seed) > .5 ? LEAF[2] : LEAF[1];
            if (std::fabs(u) > 1 - 1.4 / half) col = BARK.o;
            g.set(i, y, col);
            z.g.set(i, y, Relief::enc(4 + w * .42 * std::sqrt(1 - u * u) + ridge * 3.5));
        }
    }
}
static void foliage(Image& g, double cx, double cy, double rx, double ry, int n, double size, int seed) {
    for (int k = 0; k < 3; k++) for (int i = 0; i < n; i++) {
        double a = rnd(i, seed, 5) * 2 * PI, r = std::sqrt(rnd(i, seed, 6));
        disc(g, cx + std::cos(a) * r * rx - k * size * .3, cy + std::sin(a) * r * ry - k * size * .5, size - k * size * .32, LEAF[k]);
    }
}
static void fern(Image& g, int x, int base, int h, int seed) {
    for (int b = 0; b < 7; b++) {
        double side = (b - 3) / 3.0, L = h * (1 - std::fabs(side) * .25) * (.8 + .4 * rnd(b, seed));
        for (int t = 0; t < int(L); t++) {
            double u = t / L, px = x + side * L * (u * .55 + u * u * .5), py = base - std::sin(u * 2.1) * L * .85;
            int w = int((1 - u) * h * .13 + 1);
            for (int j = -w; j <= w; j++) if ((t + std::abs(j)) % 3 || !j) g.set(int(px) + (std::fabs(side) < .3 ? j : 0), int(py) + (std::fabs(side) < .3 ? 0 : j), j < 0 && b % 2 ? LEAF[2] : t % 5 == 0 ? LEAF[0] : LEAF[1]);
        }
    }
}
static void glowcap(Image& g, int x, int base, int s) {  // hongo que brilla
    rect(g, x - 1, base - s, 2 + s / 5, s, 0xFFD2C6A6);
    for (int j = 0; j < s * 2 / 3; j++) { int w = int(std::sqrt(1 - std::pow(1 - (j + .5) / (s * .667), 2)) * s * .8); rect(g, x - w, base - s - s * 2 / 3 + 2 + j, 2 * w + 1, 1, 0xFF7CF0D0); }
}
static void web(Image& g, P c, double r, double from, double to) {
    const u32 silk = 0xFF9C93B8;
    for (int i = 0; i <= 5; i++) { double a = from + (to - from) * i / 5; line(g, c, go(c, a, r), silk); }
    for (int k = 1; k <= 5; k++) for (int i = 0; i < 5; i++) { double q = r * k / 5.4; line(g, go(c, from + (to - from) * i / 5, q), go(c, from + (to - from) * (i + 1) / 5, q * .97), silk); }
}
static void skull(Image& g, Relief& z, int x, int y, int k) {
    static const char* rows[8] = {"..kkkkkk..", ".kWWWWwwk.", "kWWWwwwwwk", "kWkkwwkkwk", "kwkkwwkkwk", ".kwwkkwwk.", "..kwkwkk..", "...kkkk..."};
    for (int j = 0; j < 8 * k; j++) for (int i = 0; i < 10 * k; i++) { auto it = PAL.find(rows[j / k][i / k]); if (it != PAL.end()) g.set(x + i, y + j, it->second); }
    z.ball(x + 5 * k, y + 4 * k, 4.5 * k, 8);
}
static void cave(Image& g, Relief& z, int cx, int rx, int ry, int mw, int mh, int seed) {  // guarida: roca con boca oscura
    for (int y = 196 - ry - 8; y < 196; y++) for (int x = cx - rx - 8; x < cx + rx + 8; x++) {
        double u = double(x - cx) / rx, v = double(196 - y) / ry, edge = 1 - std::pow(std::fabs(u), 2.4) - std::pow(v, 2.2) + .22 * (noise1(x / 9.0, seed) - .5) + .18 * (noise1(y / 7.0 + x / 30.0, seed + 1) - .5);
        if (edge < 0) continue;
        double wx = x + 9 * noise1(y / 6.0, seed + 11), wy = y + 8 * noise1(x / 8.0, seed + 12), slab = rnd(int(wx / 17), int(wy / 12), seed), crack = std::min(std::fmod(wx, 17.0), std::fmod(wy, 12.0));
        double n = slab * .5 + rnd(x / 2, y / 2, seed + 2) * .14 + .32 - u * .35 + (edge < .06 ? -.5 : crack < 1.2 ? -.4 : crack < 2.6 ? .16 : 0);
        u32 c = n < .2 ? ROCK.o : n < .5 ? ROCK.d : n < .85 ? ROCK.m : ROCK.l;
        if (v > .55 && noise1(x / 7.0, seed + 5) > .5 && rnd(x / 2, y / 2, seed + 6) > .3) c = rnd(x / 3, y / 2, seed) > .5 ? LEAF[2] : LEAF[1];
        g.set(x, y, c);
        z.g.set(x, y, Relief::enc(4 + 24 * std::sqrt(std::min(1.0, edge)) + 7 * slab - (crack < 1.2 ? 4 : 0)));
    }
    for (int j = 0; j < mh; j++) for (int i = -mw / 2; i <= mw / 2; i++) {
        double e = 1 - std::pow(std::fabs(i / (mw / 2.0)), 2.2) - std::pow(double(j) / mh, 2.4) + .16 * (noise1(i / 5.0 + j / 9.0, seed + 8) - .5);
        if (e > 0) { g.set(cx + i, 195 - j, e < .10 ? 0xFF15131F : 0xFF08060E); z.g.set(cx + i, 195 - j, Relief::enc(e < .1 ? 8 : -12)); }
    }
    for (int i = -3; i <= 3; i++) { double x = cx + i * mw / 8.0; int h = int(mh * (.10 + .12 * rnd(i, seed, 4))), top = 196 - int(mh * std::pow(1 - std::pow(std::fabs(i / 4.0), 2.2), 1 / 2.4)); for (int j = 0; j < h; j++) rect(g, int(x - (h - j) * .3), top + j, int((h - j) * .6) + 1, 1, j < 2 ? ROCK.o : ROCK.m); }  // colmillos de piedra
}

static void forest(const std::string& d) {
    {   // arboles lejanos contra el atardecer, sin iluminar
        Image g(900, 270);
        const std::vector<u32> sky = {0xFF1A1634, 0xFF2C1D48, 0xFF4A2A5C, 0xFF7A3A68, 0xFFB04E68, 0xFFDC7560, 0xFFF0A068};
        for (int y = 0; y < 270; y++) for (int x = 0; x < 900; x++) g.set(x, y, ditherRamp(sky, y / 196.0 * 6.6 - 1.2 - 1.6 * noise1(x / 90.0, 3) + (x < 260 ? (260 - x) / 200.0 : 0), x, y));
        static const u32 tone[3] = {0xFF6B3A66, 0xFF472A55, 0xFF2D1F42};
        for (int k = 0; k < 3; k++) {
            for (int x = 0; x < 900; x++) { int h = int(26 + 14 * k * .5 + 24 * noise1(x / 21.0, 60 + k) + 7 * noise1(x / 5.0, 64 + k)); for (int y = 200 - h; y < 270; y++) g.set(x, y, tone[k]); int c = int(26 - k * 4 + 34 * noise1(x / 27.0, 70 + k) + 8 * noise1(x / 6.0, 74 + k)); for (int y = 0; y < c; y++) g.set(x, y, tone[k]); }
            for (int i = 0; i < 26 - k * 5; i++) {
                int x = hashi(i, 80 + k) % 900, w = 3 + k * 3 + hashi(i, 84 + k) % 4; double lean = rnd(i, k, 88) * .16 - .08;
                for (int y = 0; y < 200; y++) { int hw = w / 2 + int(3 * std::exp(-(200 - y) / 14.0)); rect(g, int(x + (200 - y) * lean) - hw, y, hw * 2 + 1, 1, tone[k]); }
                for (int b = 0; b < 3; b++) { double y = 40 + rnd(i, b, 90 + k) * 90; stroke(g, {x + (200 - y) * lean, y}, {x + (200 - y) * lean + (b % 2 ? 1 : -1) * (12 + k * 6.0), y - 14 - k * 4}, .6 + k * .5, tone[k]); }
            }
        }
        savePng(d + "/forest_far.png", g);
    }
    {   // el camino: de la salida al pueblo (derecha) a la guarida del lobo (izquierda)
        Image g(1600, 270); Relief z(1600, 270);
        cave(g, z, 96, 92, 118, 88, 74, 501);
        static const int T[][2] = {{212, 26}, {268, 20}, {392, 30}, {436, 18}, {566, 24}, {600, 34}, {742, 22}, {930, 30}, {1072, 22}, {1110, 32}, {1262, 24}, {1300, 18}, {1446, 30}, {1580, 26}};
        int n = 0;
        for (auto& t : T) trunk(g, z, t[0], 196, t[1], 300 + n++ * 11);
        for (int i = 0; i < 14; i++) { double x = T[i][0], y = 46 + hashi(i, 31) % 40; int s = i % 2 ? 1 : -1; limb(g, {x, y + 22}, {x + s * 34, y}, 5, BARK); limb(g, {x + s * 20, y + 8}, {x + s * 40, y + 14}, 3, BARK); }
        for (int i = 0; i < 62; i++) { double x = i * 26 + rnd(i, 1, 33) * 14; if (x > 1490 && x < 1560) continue; foliage(g, x, 6 + rnd(i, 2, 33) * 14, 26, 15, 9, 13, 700 + i); }
        for (int i = 0; i < 14; i++) foliage(g, T[i][0] + (i % 2 ? 36 : -36), 44 + hashi(i, 31) % 40, 20, 11, 8, 9, 900 + i);
        // telaranas donde esperan las aranas
        web(g, {1124, 96}, 58, 95, 185); web(g, {1252, 82}, 52, 200, 280); web(g, {452, 88}, 50, 80, 170); web(g, {556, 110}, 46, 190, 270);
        // campamento
        poly(g, {{756, 194}, {800, 138}, {846, 194}}, {0xFF4A3540, 0xFF84685F, 0xFFB89880, 0xFFDDC2A0}); for (int j = 0; j < 40; j++) rect(g, 800 - j * 14 / 40, 154 + j, j * 26 / 40 + 1, 1, 0xFF15131F);
        for (int j = 138; j < 196; j++) { double t = (j - 138) / 56.0; for (int x = int(800 - 44 * t); x < 800 + 46 * t; x++) z.g.set(x, j, Relief::enc(6 + 10 * t)); }
        limb(g, {801, 130}, {801, 140}, 2, LEATHER);
        limb(g, {888, 190}, {930, 191}, 9, BARK); disc(g, 889, 190, 4, LEATHER.l); disc(g, 889, 190, 2, LEATHER.m); z.column(888, 185, 42, 11, 8, 4);
        for (int i = 0; i < 6; i++) { disc(g, 852 + i * 5, 194, 3.2, ROCK.o); disc(g, 852 + i * 5, 193.6, 2.3, i % 2 ? ROCK.m : ROCK.l); }
        limb(g, {856, 192}, {873, 186}, 3, LEATHER); limb(g, {874, 192}, {857, 186}, 3, LEATHER);
        // cartel de la salida
        rect(g, 1508, 160, 4, 36, LEATHER.o); rect(g, 1509, 160, 2, 36, LEATHER.m); z.column(1508, 160, 4, 36, 4, 2);
        poly(g, {{1492, 158}, {1530, 158}, {1538, 164}, {1530, 170}, {1492, 170}}, LEATHER); z.box(1492, 158, 46, 12, 7);
        art(g, 1497, 161, {"kkk.kkk.k.k.k..k", ".k..k.k.k.k.kk.k", ".k..k.k.kkk.k.kk", ".k..kkk.k.k.k..k"}, {{'k', BARK.o}});
        // sotobosque
        for (int i = 0; i < 60; i++) { int x = 190 + hashi(i, 41) % 1400; if (x > 740 && x < 950) continue; fern(g, x, 197, 13 + hashi(i, 42) % 16, i); }
        for (int i = 0; i < 26; i++) { int x = 200 + hashi(i, 43) % 1290; if (x > 745 && x < 940) continue; foliage(g, x, 192, 17, 6, 8, 8, 1000 + i); }
        for (int x : {238, 247, 498, 640, 1032, 1040, 1206, 1424}) glowcap(g, x, 196, 7 + x % 4);
        for (int x : {40, 152, 172}) skull(g, z, x, 187, 1);
        for (int x : {60, 134, 188, 210}) { limb(g, {double(x), 194}, {double(x + 13), 191}, 1.8, BONE); limb(g, {double(x + 5), 189}, {double(x + 12), 195}, 1.8, BONE); }
        ground(g, 196, 0xFF453850, 0xFF584660, 0xFF261C33, 3);
        for (int i = 0; i < 520; i++) { int x = hashi(i, 61) % 1600, h = 2 + hashi(i, 62) % 5; for (int j = 0; j < h; j++) g.set(x + (j > 2), 196 - j, i % 3 ? 0xFF2B4A48 : 0xFF4E7A58); }
        savePng(d + "/forest.png", g); z.save(d, "forest");
    }
    for (bool den : {false, true}) {  // de cerca, para pelear
        Image g(496, 270); Relief z(496, 270);
        if (den) { cave(g, z, 248, 178, 176, 150, 118, 520);
            for (int x : {70, 126, 344, 410}) { limb(g, {double(x), 193}, {double(x + 26), 187}, 3.4, BONE); limb(g, {double(x + 8), 184}, {double(x + 22), 195}, 3.4, BONE); } }
        else { trunk(g, z, 188, 196, 30, 611, 90); trunk(g, z, 330, 196, 38, 623, 90); limb(g, {330, 92}, {282, 58}, 8, BARK); limb(g, {188, 80}, {232, 44}, 7, BARK); fern(g, 226, 198, 34, 3); fern(g, 286, 198, 40, 4); foliage(g, 256, 190, 30, 9, 12, 13, 62); glowcap(g, 214, 196, 14); glowcap(g, 226, 196, 10); }
        trunk(g, z, 28, 196, 60, 631, 120); trunk(g, z, 470, 196, 64, 643, 120); trunk(g, z, 112, 196, 22, 655, 70); trunk(g, z, 408, 196, 24, 667, 70);
        limb(g, {40, 84}, {104, 40}, 11, BARK); limb(g, {460, 96}, {392, 48}, 12, BARK);
        for (int i = 0; i < 18; i++) foliage(g, i * 29 + 4, 6 + rnd(i, 4, 71) * 20, 36, 20, 11, 20, 1200 + i + den * 40);
        for (int x : {62, 100, 150, 366, 402, 440}) fern(g, x, 199, 28 + hashi(x, 5) % 16, x);
        for (int x : {70, 424}) foliage(g, x, 191, 26, 9, 11, 13, x);
        for (int x : {140, 384}) glowcap(g, x, 197, 12);
        for (int i = 0; i < 190; i++) { int x = hashi(i, 63) % 496, h = 3 + hashi(i, 64) % 8; for (int j = 0; j < h; j++) g.set(x + (j > 3) + (j > 6), 196 - j, i % 3 ? 0xFF2B4A48 : 0xFF4E7A58); }
        if (den) { skull(g, z, 84, 180, 2); skull(g, z, 352, 180, 2); skull(g, z, 336, 188, 1); }
        rect(g, 0, 197, 496, 73, 0xFF261C33);
        const char* n = den ? "battle_den" : "battle_forest";
        savePng(d + "/" + n + ".png", g); z.save(d, n);
    }
}

static void extras(const std::string& d) {
    {   // iconos de 32x32: armas, corazon, moneda, estrella
        Image s(32 * 7, 32);
for (int i = 0; i < 4; i++) paste(s, weaponIcon(i), i * 32, 0);
        art(s, 4 * 32 + 10, 10, {"..kkk...kkk..", ".kRRRk.krrrk.", "kRWWRrkrrrrpk", "kRWRrrrrrrrpk", "kRRrrrrrrrrpk", "krrrrrrrrrppk", ".krrrrrrrppk.", "..krrrrrppk..", "...krrrppk...", "....krppk....", ".....kpk.....", "......k......"}, PAL);
        art(s, 5 * 32 + 10, 10, {"...kkkkkk...", ".kkYYYYyykk.", ".kYYWYyyyyk.", "kYYWykkyyyyk", "kYWyykkyyyyk", "kYYyykkyyyyk", "kYyyykkyyyyk", "kYyyykkyyyyk", "kyyyykkyyyyk", ".kyyyyyyyyk.", ".kkyyyyyykk.", "...kkkkkk..."}, PAL);
        art(s, 6 * 32 + 9, 9, {"......k......", ".....kBk.....", ".....kBk.....", "....kBWBk....", "kkkkkBWBkkkkk", "kBBBBWWBBBBBk", ".kkBBWWBBBkk.", "...kBWBBBk...", "...kBBBBBk...", "..kBBBkBBBk..", "..kBkk.kkBk..", "..kk.....kk.."}, PAL);
        savePng(d + "/icons.png", s);
    }
    {   // logo
        Image g(400, 74);
        auto gold = [](int x, int y) { return ditherRamp({0xFFFFF6C8, 0xFFFFE38A, 0xFFF0B843, 0xFFC97F28, 0xFF8E4A1E}, (y - 14) / 44.0 * 4, x, y); };
        label(g, 199, 4, 58, "KING SLAYER", "Georgia", FW_BOLD, gold, true);
        outline(g, 0xFF5A2413); outline(g, INK); outline(g, INK);
        Image sh(400, 74);
        for (int y = 0; y < 74; y++) for (int x = 0; x < 400; x++) if (g.get(x, y) >> 24) sh.set(x + 2, y + 3, INK);
        paste(sh, g, 0, 0); savePng(d + "/logo.png", sh);
    }
}

int main(int argc, char** argv) {
    std::string d = argc > 1 ? argv[1] : "assets";
    imagingStart();
    std::string only = argc > 2 ? argv[2] : "";  // make_sprites <carpeta> wolf: solo ese personaje; "fondos": solo escenarios
    if (!only.empty() && only != "fondos") { bool ok = makeActors(d, only); imagingStop(); return !ok; }
    if (only.empty() && !makeActors(d)) printf("ERROR al guardar personajes\n");
    backgrounds(d); closeups(d); forest(d); extras(d);
    imagingStop();
    printf("Sprites guardados en %s\n", d.c_str());
}
