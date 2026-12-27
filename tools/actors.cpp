#include "actors.h"
#include "../src/noise.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <future>

// ------------------------------------------------------------ matematica
struct V { float x = 0, y = 0, z = 0; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float len(V a) { return std::sqrt(dot(a, a)); }
static V unit(V a) { return a * (1 / (len(a) + 1e-6f)); }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V lerp(V a, V b, float t) { return a + (b - a) * t; }
static float len2(float a, float b) { return std::sqrt(a * a + b * b); }
static float cl(float v, float a = 0, float b = 1) { return v < a ? a : v > b ? b : v; }
static const float RAD = 3.14159265f / 180;

// Ejes: x = adelante del personaje, y = arriba, z = su derecha (hacia el jugador).
struct Frame {
    V o, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    V in(V p) const { p = p - o; return {dot(p, x), dot(p, y), dot(p, z)}; }
    V out(V q) const { return o + x * q.x + y * q.y + z * q.z; }
    V dir(V q) const { return x * q.x + y * q.y + z * q.z; }
    Frame at(V q) const { Frame f = *this; f.o = out(q); return f; }
    Frame pitch(float deg) const { float c = std::cos(deg * RAD), s = std::sin(deg * RAD); Frame f = *this; f.x = x * c - y * s; f.y = x * s + y * c; return f; }  // + = hacia adelante
    Frame roll(float deg) const { float c = std::cos(deg * RAD), s = std::sin(deg * RAD); Frame f = *this; f.y = y * c + z * s; f.z = z * c - y * s; return f; }  // + = se acuesta hacia el jugador
    Frame yaw(float deg) const { float c = std::cos(deg * RAD), s = std::sin(deg * RAD); Frame f = *this; f.x = x * c + z * s; f.z = z * c - x * s; return f; }
};

// ------------------------------------------------------------ materiales
enum Mat { SKIN, HAIR, BEARD, CLOTH, PANTS, RED, WINE, GREEN, APRON, LEATHER, BOOT, STEEL, DSTEEL, GOLD, CHAIN, BONE, RUST, WOOD, FUR, DARK, GEM, WHITE, PLUME, RAG, GSKIN, PELT, PELTD, SHELL, SHELLD, EYE, TEAL, MUSTARD, LEAF, GLOW, MATS };
struct MatDef { u32 c; float rough, metal, sss, emis; };
static const MatDef DEF[MATS] = {
    {0xF0B088, .48f, 0, 1, 0}, {0x8A4F2A, .5f, 0, .3f, 0}, {0xC4C6D2, .7f, 0, .4f, 0}, {0x3C6CC8, .85f, 0, .25f, 0},
    {0x6B5B52, .88f, 0, .15f, 0}, {0xC2333B, .85f, 0, .35f, 0}, {0x7E2358, .8f, 0, .3f, 0}, {0x3B8550, .85f, 0, .2f, 0},
    {0xE0D3B2, .9f, 0, .3f, 0}, {0x92592F, .58f, 0, 0, 0}, {0x5E3A24, .5f, 0, 0, 0}, {0x97A5BF, .26f, 1, 0, 0},
    {0x565A78, .34f, .9f, 0, 0}, {0xE9B044, .22f, 1, 0, 0}, {0x7F8AA0, .42f, .85f, 0, 0}, {0xDCCFAE, .52f, 0, .6f, 0},
    {0x9A6242, .68f, .4f, 0, 0}, {0x7A4A2A, .62f, 0, 0, 0}, {0xF2EEE6, .9f, 0, .5f, 0}, {0x1C1626, .8f, 0, 0, 0},
    {0xFF4A38, .15f, 0, 0, .9f}, {0xF6F2EA, .4f, 0, .3f, 0}, {0xD8343C, .8f, 0, .5f, 0}, {0x5A4660, .92f, 0, .25f, 0},
    {0x7FA24A, .5f, 0, .9f, 0}, {0x8C8698, .8f, 0, .3f, 0}, {0x4A4560, .8f, 0, .25f, 0}, {0x5B3F66, .3f, .1f, .15f, 0}, {0x2E2238, .28f, .1f, .1f, 0}, {0xFFD34A, .2f, 0, 0, 1},
    {0x3F8088, .85f, 0, .25f, 0}, {0xD9A03A, .85f, 0, .25f, 0}, {0x5FA84A, .6f, 0, .7f, 0}, {0xFFB53A, .4f, 0, .6f, .85f}};

// ------------------------------------------------------------ formas (distancia con signo)
enum Shape { CONE, ELL, BOX, RING, CUP, CAPE, BLADE, AXE, SHIELD };
enum Paint { PLAIN, FACE, SKULL, HELM, CROSS, STUDS, SURCOAT, TRIM, HEM, BANDS, ROYAL, WOVEN, BELLY, MARK, LEGS };
struct Part {
    Shape s; Frame f; V a, b; float r1 = 0, r2 = 0; Mat m = SKIN; int id = 0; float k = 0; Paint p = PLAIN;
    V c; float R = 0;  // esfera que lo contiene
};

static float sdCone(V p, V a, V b, float r1, float r2) {
    V ba = b - a, pa = p - a;
    float h = cl(dot(pa, ba) / std::max(1e-4f, dot(ba, ba)));
    return len(pa - ba * h) - (r1 + (r2 - r1) * h);
}
static float sdEll(V p, V r) {
    V q{p.x / r.x, p.y / r.y, p.z / r.z}, w{q.x / r.x, q.y / r.y, q.z / r.z};
    float k0 = len(q), k1 = len(w);
    return k1 < 1e-5f ? -std::min({r.x, r.y, r.z}) : k0 * (k0 - 1) / k1;
}
static float sdBox(V p, V h, float r) {
    V q{std::fabs(p.x) - h.x + r, std::fabs(p.y) - h.y + r, std::fabs(p.z) - h.z + r};
    return len({std::max(q.x, 0.f), std::max(q.y, 0.f), std::max(q.z, 0.f)}) + std::min(0.f, std::max({q.x, q.y, q.z})) - r;
}
static float eval(const Part& t, V p) {
    if (t.s == CONE) return sdCone(p, t.a, t.b, t.r1, t.r2);
    V q = t.f.in(p);
    switch (t.s) {
    case ELL: return sdEll(q, t.a);
    case BOX: return sdBox(q, t.a, t.r1);
    case RING: { float k = t.a.z / t.a.x; return (len2(len2(q.x, q.z / k) - t.a.x, q.y / t.a.y) - t.r1) * std::min(1.f, k) * .9f; }  // aro en el plano xz
    case CUP: return std::max(sdEll(q, t.a), t.r1 - q.y);                                      // elipsoide cortado por abajo
    case CAPE: {  // tela que cuelga: linea a (hombros), b (medio), c via r1,r2 (borde)
        V l[3] = {{0, 0, 0}, t.a, t.b};
        float best = 1e9f, along = 0;
        for (int i = 0; i < 2; i++) {
            float dx = l[i + 1].x - l[i].x, dy = l[i + 1].y - l[i].y;
            float h = cl(((q.x - l[i].x) * dx + (q.y - l[i].y) * dy) / (dx * dx + dy * dy));
            float wx = q.x - l[i].x - dx * h, wy = q.y - l[i].y - dy * h, d = len2(wx, wy);
            if (d < best) { best = d; along = (i + h) / 2; }
        }
        float side = q.z / (t.r1 + (t.r2 - t.r1) * along);
        float fold = std::sin(q.z * .55f + along * 1.5f) * along * 1.5f + side * side * 3.2f;      // pliegues y curva hacia el cuerpo
        float dx = l[2].x - l[0].x, dy = l[2].y - l[0].y, n = len2(dx, dy);
        (void)n;
        V s = q; s.x -= fold;
        best = 1e9f;
        for (int i = 0; i < 2; i++) {
            float ex = l[i + 1].x - l[i].x, ey = l[i + 1].y - l[i].y;
            float h = cl(((s.x - l[i].x) * ex + (s.y - l[i].y) * ey) / (ex * ex + ey * ey));
            best = std::min(best, len2(s.x - l[i].x - ex * h, s.y - l[i].y - ey * h));
        }
        float w = std::fabs(q.z) - (t.r1 + (t.r2 - t.r1) * along);
        return len2(std::max(best - .7f, 0.f), std::max(w, 0.f)) * .7f - .5f;
    }
    case BLADE: {  // a.x ancho, a.y largo, a.z espesor
        float left = t.a.y - q.y, w = std::max(.15f, t.a.x * cl(left / (t.a.x * 2.4f)));
        float d = (std::fabs(q.x) * t.a.z + std::fabs(q.z) * w - w * t.a.z) / len2(w, t.a.z);
        return std::max({d, -q.y, q.y - t.a.y}) * .85f;
    }
    case AXE: {  // hoja de media luna en el plano xy
        float outer = len2(q.x - 1, q.y) - 13, cut = 9.5f - len2(q.x - 4, q.y - 14), cut2 = 9.5f - len2(q.x - 4, q.y + 14);
        float flat = std::max({outer, cut, cut2, 1 - q.x});
        float thick = std::fabs(q.z) - (.5f + 1.7f * cl((14 - q.x) / 12));
        return std::max(flat, thick) * .85f;
    }
    default: {  // escudo: plano yz, frente hacia +x
        float bend = q.x + q.z * q.z * .022f + q.y * q.y * .006f, W = t.a.x, H = t.a.y, d;
        if (q.y > 0) d = std::max(std::fabs(q.z) - W, q.y - H * .62f);
        else { float R = (W * W + H * H) / (2 * W); d = len2(std::fabs(q.z) + R - W, q.y) - R; }
        return std::max(d, std::fabs(bend) - 1.3f) * .85f;
    }
    }
}

struct Model {
    std::vector<Part> parts;
    int id = 0;
    Part& add(Part p) {
        p.id = id;
        if (p.s == CONE) { p.c = lerp(p.a, p.b, .5f); p.R = len(p.a - p.b) / 2 + std::max(p.r1, p.r2); }
        else {
            p.c = p.f.o;
            p.R = p.s == RING ? std::max(p.a.x, p.a.z) + p.r1 * std::max(1.f, p.a.y) : p.s == AXE ? 16 : p.s == SHIELD ? len(p.a) + 4 : p.s == BLADE ? p.a.y + 2
                : p.s == CAPE ? std::max(len(p.a), len(p.b)) + std::max(p.r1, p.r2) + 6 : len(p.a);
        }
        parts.push_back(p);
        return parts.back();
    }
    void next() { id++; }
    Part& cone(V a, V b, float r1, float r2, Mat m, float k = 0, Paint p = PLAIN) { Part t{CONE, {}, a, b, r1, r2, m, 0, k, p, {}, 0}; t.f.o = a; return add(t); }
    Part& ell(Frame f, V r, Mat m, float k = 0, Paint p = PLAIN) { return add({ELL, f, r, {}, 0, 0, m, 0, k, p, {}, 0}); }
    Part& box(Frame f, V h, float r, Mat m, float k = 0, Paint p = PLAIN) { return add({BOX, f, h, {}, r, 0, m, 0, k, p, {}, 0}); }
    Part& ring(Frame f, float R, float Rz, float r, Mat m, float tall = 1, Paint p = PLAIN) { return add({RING, f, {R, tall, Rz}, {}, r, 0, m, 0, 0, p, {}, 0}); }
    Part& cup(Frame f, V r, float cut, Mat m, Paint p = PLAIN) { return add({CUP, f, r, {}, cut, 0, m, 0, 0, p, {}, 0}); }

    float dist(V p, int* who = nullptr) const {
        float d = 1e9f;
        int g = -1, w = -1;
        for (size_t i = 0; i < parts.size(); i++) {
            const Part& t = parts[i];
            float gap = len(p - t.c) - t.R;
            if (gap > d + 4) continue;
            float e = eval(t, p);
            if (t.k > 0 && t.id == g) {  // union suave con lo anterior de la misma pieza
                float h = cl(.5f + .5f * (d - e) / t.k);
                float m = d + (e - d) * h - t.k * h * (1 - h);
                if (e < d) w = int(i);
                d = std::min(d, m);
            } else if (e < d) { d = e; w = int(i); g = t.id; }
        }
        if (who) *who = w;
        return d;
    }
    V normal(V p) const {
        const float e = .35f;
        return unit({dist(p + V{e, 0, 0}) - dist(p - V{e, 0, 0}), dist(p + V{0, e, 0}) - dist(p - V{0, e, 0}), dist(p + V{0, 0, e}) - dist(p - V{0, 0, e})});
    }
};

// ------------------------------------------------------------ poses
enum Kind { HERO, SKELETON, SOLDIER, KING, SHOPKEEPER, ELDA, TOM, BRAM, GOBLIN, SPIDER, WOLF, GREAT_WOLF };
struct Pose {
    float lt = 20, ls = -4, rt = -17, rs = -30;        // piernas izquierda (lejos) y derecha (cerca): muslo, pantorrilla
    float ru = -4, rf = 58, ra = 20, w = 122, wz = 4;   // brazo derecho con arma, apertura, angulo del arma
    float lu = 5, lf = 58, la = 16;                    // brazo izquierdo
    float lean = 4, twist = 0, head = 0, crouch = 0, root = 0, x = 0, cape = 0, lift = 0;
};
static Pose mixPose(const Pose& a, const Pose& b, float t) {
    Pose o;
    const float *p = &a.lt, *q = &b.lt;
    float* r = &o.lt;
    for (size_t i = 0; i < sizeof(Pose) / sizeof(float); i++) r[i] = p[i] + (q[i] - p[i]) * t;
    return o;
}
static V swing(float deg, float side = 0) { return {std::sin(deg * RAD) * std::cos(side * RAD), -std::cos(deg * RAD) * std::cos(side * RAD), std::sin(side * RAD)}; }

struct Grip { V hand, dir; float reach; };

static void weapon(Model& m, int w, V hand, V dir, V flat) {
    Frame f;
    f.o = hand; f.y = unit(dir); f.z = unit(flat - f.y * dot(flat, f.y)); f.x = cross(f.y, f.z);
    m.next();
    if (w == 0) {
        m.cone(f.out({0, -18, 0}), f.out({.6f, 12, 0}), 1.7f, 1.9f, WOOD, 0, BANDS); m.cone(f.out({.6f, 12, 0}), f.out({-.5f, 44, 0}), 1.9f, 2.4f, WOOD, 1);
        m.next(); m.ell(f.at({-.5f, 46, 0}), {4.4f, 5, 4.4f}, WOOD); m.ell(f.at({2.5f, 43, 1}), {2.5f, 3, 2.5f}, WOOD, 1.5f);
        m.next(); m.ring(f.at({0, 40, 0}), 2.6f, 2.6f, .9f, LEATHER); m.ring(f.at({0, 5, 0}), 2.1f, 2.1f, .8f, LEATHER);
        return;
    }
    if (w == 2) {
        m.cone(f.out({0, -12, 0}), f.out({0, 43, 0}), 1.7f, 1.7f, WOOD, 0, BANDS);
        m.next(); m.add({AXE, f.at({0, 34, 0}), {}, {}, 0, 0, RUST, 0, 0, PLAIN, {}, 0});
        m.next(); m.box(f.at({0, 34, 0}), {2.6f, 4.5f, 2.6f}, 1, DSTEEL); m.box(f.at({-4, 34, 0}), {2.5f, 2, 1.3f}, .8f, RUST); m.ell(f.at({0, -12, 0}), {2.4f, 2.4f, 2.4f}, DSTEEL);
        return;
    }
    bool dagger = w == 1, rusty = w == 4, king = w == 5;
    float L = dagger ? 24 : rusty ? 42 : king ? 60 : 50, wd = dagger ? 2.6f : king ? 4.2f : 3.1f;
    m.cone(f.out({0, -7, 0}), f.out({0, 3, 0}), 1.3f, 1.3f, dagger || rusty ? BOOT : king ? WINE : BOOT, 0, BANDS);
    m.next(); m.ell(f.at({0, -8, 0}), {2, 2, 2}, rusty ? RUST : dagger ? STEEL : GOLD);
    float g = dagger ? 5 : king ? 10 : 8;
    m.cone(f.out({-g, king ? 5.f : 4.f, 0}), f.out({g, king ? 5.f : 4.f, 0}), 1.3f, 1.3f, rusty ? RUST : dagger ? STEEL : GOLD);
    m.ell(f.at({0, 4, 0}), {2.6f, 2.2f, 2.2f}, rusty ? RUST : dagger ? STEEL : GOLD, 1);
    if (king) { m.next(); m.ell(f.at({0, 4.4f, 0}), {1.7f, 1.7f, 2.8f}, GEM); m.ell(f.at({-g, 5, 0}), {1.8f, 1.8f, 1.8f}, GEM); m.ell(f.at({g, 5, 0}), {1.8f, 1.8f, 1.8f}, GEM); }
    m.next(); m.add({BLADE, f.at({0, 5, 0}), {wd, L, 1.25f}, {}, 0, 0, rusty ? RUST : STEEL, 0, 0, PLAIN, {}, 0});
}
static float weaponReach(int w) { static const float r[6] = {49, 28, 41, 54, 46, 64}; return r[w]; }

static Grip build(Model& m, Kind k, int tier, const Pose& p, bool armed = true) {
    const bool hero = k == HERO, skel = k == SKELETON, sold = k == SOLDIER, king = k == KING, shop = k == SHOPKEEPER, gob = k == GOBLIN, elda = k == ELDA, tom = k == TOM, bram = k == BRAM, folk = elda || tom || bram;
    const bool plate = (hero && tier == 3) || sold || king, mail = hero && tier == 2, hide = hero && tier == 1;
    const Mat metal = king ? DSTEEL : STEEL, SKIN = gob ? GSKIN : ::SKIN;
    const Mat wear = elda ? TEAL : tom ? MUSTARD : bram ? RED : GREEN;  // ropa de los vecinos y del tendero
    const float T = 17, S = 16, U = 13.5f, F = 13;

    // Cadera a la altura que deja apoyado el pie mas bajo.
    V lk = swing(p.lt) * T, la = lk + swing(p.ls) * S, rk = swing(p.rt) * T, ra = rk + swing(p.rs) * S;
    Frame hip;
    if (p.root) hip = hip.pitch(p.root);
    hip.o = {p.x, std::max(8.5f, 3.4f - std::min(hip.dir(la).y, hip.dir(ra).y)) - p.crouch + p.lift, 0};
    Frame torso = hip.pitch(p.lean).yaw(p.twist);
    auto H = [&](V q) { return hip.out(q); };
    auto B = [&](V q) { return torso.out(q); };

    // --- piernas
    for (int s = -1; s <= 1; s += 2) {
        V kn = s < 0 ? lk : rk, an = s < 0 ? la : ra;
        float z = 4.4f * s;
        V h0 = H({0, 0, z}), k0 = H({kn.x, kn.y, z * 1.15f}), a0 = H({an.x, an.y, z * 1.2f});
        float up = std::max(0.f, hip.o.y + an.y - 3.4f - p.lift), tilt = cl(up * 7, 0, 65);
        V toe = unit(hip.dir({std::cos(tilt * RAD), -std::sin(tilt * RAD), .12f * s}));
        m.next();
        if (skel) {
            m.cone(h0, k0, 1.5f, 1.4f, BONE, 1); m.ell(Frame{k0}, {2.7f, 2.6f, 2.7f}, BONE, 1.5f);
            m.cone(k0, a0, 1.5f, 1.2f, BONE, 1); m.cone(k0 + V{-1.2f, -1, .8f}, a0 + V{-1.2f, 1, .8f}, .7f, .7f, BONE); m.ell(Frame{a0}, {2, 1.9f, 2}, BONE, 1);
            m.cone(a0 - toe * 1.5f, a0 + toe * 6.5f + V{0, -1.6f, 0}, 1.7f, 1.2f, BONE, 1);
            continue;
        }
        Mat thigh = plate ? metal : mail ? CHAIN : gob ? SKIN : PANTS, shin = plate || mail ? metal : gob ? SKIN : hide || shop || folk || hero ? BOOT : metal;
        m.cone(h0, k0, 5.4f, 4.1f, thigh, 1.5f, plate ? TRIM : PLAIN);
        m.next();
        m.cone(lerp(k0, a0, .22f), a0, 4.3f, 3.2f, shin, 1.5f, king || (hero && tier == 3) ? TRIM : PLAIN);
        if (!plate && !mail) m.cone(k0, lerp(k0, a0, .3f), 4, 4, thigh, 0);
        m.cone(a0 - toe * 1.6f, a0 + toe * 6.8f + V{0, -.6f, 0}, 3.3f, 2.6f, plate || mail ? metal : BOOT, 1.5f);
        if (plate || mail || hide) { m.next(); m.ell(Frame{k0 + hip.dir({1.8f, 0, 0})}, {4, 4.3f, 4.4f}, hide ? LEATHER : king || hero ? (tier == 3 || king ? GOLD : metal) : metal); }
        if (!plate) { m.next(); Frame c = Frame{lerp(k0, a0, .24f)}; c.y = unit(k0 - a0); c.x = unit(cross(c.y, {0, 0, 1})); c.z = cross(c.x, c.y); m.ring(c, 3.9f, 3.9f, 1.1f, mail ? DSTEEL : LEATHER, 1.3f); }
    }
    // --- faldon: acompana a cada pierna
    if (!skel) {
        Mat sk = hero ? (mail ? CHAIN : CLOTH) : sold ? RED : king ? WINE : gob ? RAG : wear;
        float lenK = elda ? 1.72f : tom ? .5f : shop ? 1.15f : king ? 1.f : hero && tier == 3 ? .95f : .72f;
        m.next();
        for (int s = -1; s <= 1; s += 2) {
            V kn = s < 0 ? lk : rk;
            m.cone(H({0, 1.5f, 2.6f * s}), H({kn.x * lenK, kn.y * lenK, 3.6f * s}), 6.2f, elda ? 8.6f : 7.1f, sk, s < 0 ? 0 : 4.5f, king || (hero && tier == 3) ? HEM : PLAIN);
        }
        if (plate) { m.next(); for (int s = -1; s <= 1; s += 2) { Frame t = hip.at({2.5f, -2, 6.6f * s}).pitch((s < 0 ? p.lt : p.rt) * -.5f); m.ell(t, {5.2f, 6, 2.6f}, metal, 0, TRIM); } }
    } else {
        m.next(); m.ell(hip.at({0, 0, 0}), {4, 2.6f, 6}, BONE, 1); m.ell(hip.at({-1, 2, 0}), {3, 3, 4}, BONE, 2);
        m.next(); m.cone(H({1, -.5f, -1.5f}), H({2 + p.cape * .4f, -13, -1}), 4.8f, 3.4f, RAG); m.cone(H({-1, -.5f, 1.5f}), H({-2 + p.cape * .4f, -10, 2}), 4.8f, 3.4f, RAG, 2);
        m.next(); m.ring(hip.at({0, .6f, 0}), 5, 6.4f, 1.1f, LEATHER);
    }

    // --- torso
    m.next();
    if (skel) {
        for (int i = 0; i < 8; i++) m.ell(torso.at({-2 + std::sin(i * .5f), 2.5f + i * 2.9f, 0}), {1.8f, 1.6f, 1.8f}, BONE, .8f);
        for (int i = 0; i < 5; i++) { m.next(); float w = 7.6f - std::fabs(i - 2.6f) * .75f; m.ring(torso.at({1.6f, 10.5f + i * 3, 0}).pitch(12), w * .82f, w, .85f, BONE); }
        m.next(); m.cone(B({7, 11, 0}), B({5.8f, 23, 0}), 1.1f, 1.4f, BONE); 
        m.next(); m.cone(B({3.5f, 24.5f, -9}), B({3.5f, 24.5f, 9}), 1.2f, 1.2f, BONE); m.ell(torso.at({-3.5f, 21, 5}), {1, 4, 3}, BONE); m.ell(torso.at({-3.5f, 21, -5}), {1, 4, 3}, BONE);
    } else {
        Mat top = hero ? (tier == 3 ? CLOTH : mail ? STEEL : hide ? LEATHER : CLOTH) : sold ? RED : king ? DSTEEL : gob ? LEATHER : wear;
        Paint pt = hero ? (tier == 3 ? SURCOAT : hide ? STUDS : mail ? STUDS : WOVEN) : sold || bram ? CROSS : king ? ROYAL : gob ? STUDS : PLAIN;
        float fat = shop ? 1.28f : king || sold ? 1.06f : 1;
        m.ell(torso.at({0, 7, 0}), {6 * fat, 8.5f, 7 * fat}, top, 0, pt);
        m.ell(torso.at({.4f, 17.5f, 0}), {7 * fat, 9.5f, 9.4f * std::min(1.12f, fat)}, top, 5, pt);
        m.next(); m.ring(torso.at({0, 2.6f, 0}), 5.9f * fat, 6.9f * fat, 1.25f, king ? GOLD : LEATHER, 1.5f);
        m.next(); m.box(torso.at({7.1f * fat, 2.6f, 0}), {.9f, 1.9f, 2}, .5f, GOLD);
        if (hero && tier < 3) { m.next(); m.ell(torso.at({2, 1, 8}), {2.4f, 2.8f, 2}, LEATHER); }
        if (hide) { m.next(); m.cone(B({6.6f, 22, -7}), B({6.6f, 5, 5}), 1.1f, 1.1f, BOOT); }
        if (shop) { m.next(); m.ell(torso.at({3.4f, 4, 0}), {7.4f, 17, 7.4f}, APRON); }
        if (elda) { m.next(); m.cone(B({4.2f, 10, 0}), hip.out({4.6f, -23, 0}), 5.6f, 6.4f, APRON); m.next(); m.ring(torso.at({.6f, 24.4f, 0}).pitch(10), 5.6f, 7.6f, 2.2f, WINE, 1.2f, WOVEN); }
        if (tom) { m.next(); for (int s = -1; s <= 1; s += 2) m.cone(B({5.4f, 23, 4.6f * s}), B({6.4f, 3, 4.2f * s}), 1.3f, 1.3f, LEATHER); }
    }

    // --- capa
    if (king || (hero && tier > 0)) {
        float L = king ? 52 : tier == 3 ? 44 : tier == 2 ? 34 : 22, c = p.cape;
        m.next();
        m.add({CAPE, torso.at({-5.5f, 23.5f, 0}), {-4 - c * .45f, -L * .5f, 0}, {-7 - c * 1.25f, -L + std::fabs(c) * .22f, 0}, 9.f, king ? 15.f : 11.f + tier, king ? WINE : RED, 0, 0, king || tier == 3 ? HEM : PLAIN, {}, 0});
    }

    // --- cabeza
    Frame hd = torso.at({1.6f, 33.5f, 0}).pitch(p.head - p.lean * .6f);
    m.next();
    if (skel) {
        m.cone(B({-1, 24, 0}), hd.out({-1, -5, 0}), 1.7f, 1.6f, BONE);
        m.next(); m.ell(hd.at({-.6f, 2.2f, 0}), {8.6f, 7.8f, 7.4f}, BONE, 0, SKULL); m.box(hd.at({3.4f, -3.4f, 0}), {4, 3, 4.4f}, 1.8f, BONE, 2.5f, SKULL);
        m.next(); m.box(hd.at({3.2f, -7.4f, 0}).pitch(8), {4, 1.5f, 3.9f}, 1.1f, BONE, 0, SKULL);
        m.next(); m.cup(hd.at({-1.4f, 3.4f, 0}).pitch(-10), {9.6f, 8, 8.5f}, 1.4f, RUST); m.ring(hd.at({-1.2f, 4.8f, 0}).pitch(-10), 9.2f, 8.1f, .9f, RUST);
        m.next(); m.cone(hd.out({-1, 11, 0}), hd.out({-1.5f, 15.5f, 0}), 1.5f, .3f, RUST);
    } else {
        m.cone(B({0, 24, 0}), hd.out({-.5f, -5, 0}), 3.6f, 3.4f, sold ? CHAIN : SKIN);
        if (sold) {
            m.next(); m.box(hd.at({.4f, 0, 0}), {8.2f, 9, 7.6f}, 5.5f, STEEL, 0, HELM); m.cup(hd.at({.2f, 5, 0}), {8.6f, 6.5f, 8}, 0, STEEL);
            m.next(); m.box(hd.at({8.4f, -1, 0}), {.8f, 8, 1}, .5f, GOLD); m.ring(hd.at({.3f, 4.8f, 0}), 8.3f, 7.7f, .7f, GOLD);
            m.next(); m.cone(hd.out({-1, 11, 0}), hd.out({-3, 15.5f, 0}), 1.5f, 2.6f, PLUME); m.cone(hd.out({-3, 15.5f, 0}), hd.out({-9 - p.cape * .3f, 13, 0}), 2.8f, 2.6f, PLUME, 1.5f); m.cone(hd.out({-9 - p.cape * .3f, 13, 0}), hd.out({-13 - p.cape * .6f, 6, 0}), 2.6f, 1.1f, PLUME, 1.5f);
        } else {
            m.next(); m.ell(hd.at({0, 1, 0}), {7.9f, 8.3f, 7.1f}, SKIN, 0, FACE); m.ell(hd.at({1.6f, -3.8f, 0}), {5.9f, 4.6f, 5.3f}, SKIN, 2.5f, FACE);
            m.ell(hd.at({8, -1, 0}), {1.8f, 1.7f, 1.4f}, SKIN, 1.2f);
            for (int s = -1; s <= 1; s += 2) m.ell(hd.at({-.6f, -.2f, 7 * float(s)}), {1.8f, 2.4f, 1}, SKIN, .5f);
            if (gob) {  // orejas largas, nariz ganchuda, colmillos y gorro de cuero
                for (int s = -1; s <= 1; s += 2) m.cone(hd.out({-1, .5f, 6.4f * s}), hd.out({-6, 5.5f, 17.f * s}), 3.2f, .5f, SKIN, 1.5f);
                m.cone(hd.out({7, 0, 0}), hd.out({13.5f, -3.4f, 0}), 2.3f, 1.2f, SKIN, 1.5f);
                m.next(); for (int s = -1; s <= 1; s += 2) m.cone(hd.out({7, -6.2f, 2.6f * s}), hd.out({8, -3.2f, 2.9f * s}), .9f, .3f, BONE);
                m.next(); m.cup(hd.at({-1.4f, 2.6f, 0}).pitch(-14), {9.3f, 8.4f, 8.2f}, 1.2f, LEATHER, STUDS); m.ring(hd.at({-1.2f, 4, 0}).pitch(-14), 9, 8, .8f, BOOT, 1.2f);
            }
        }
        if (hero && tier < 2) {
            m.next(); m.cup(hd.at({-1.2f, 2.2f, 0}).pitch(-16), {9, 9, 8.3f}, -.6f, HAIR);
            m.ell(hd.at({-5.4f, -1, 0}), {4.4f, 6.6f, 6.4f}, HAIR, 2.5f); m.cone(hd.out({5, 8, 2}), hd.out({8.2f, 5.6f, 4.6f}), 2.8f, .9f, HAIR, 1.6f); m.cone(hd.out({5, 8.4f, -2}), hd.out({8.8f, 6.2f, -2}), 2.8f, .9f, HAIR, 1.6f);
            m.cone(hd.out({-3, 9, 1}), hd.out({-8.5f, 11.5f, 2}), 3.2f, .7f, HAIR, 2); m.cone(hd.out({1, 9.5f, 2}), hd.out({-2, 13.4f, 3}), 3.2f, .7f, HAIR, 2); m.cone(hd.out({-6, 4, 2}), hd.out({-11.8f, 3.4f, 3}), 3.4f, .7f, HAIR, 2);
            m.next(); m.ring(hd.at({-.2f, 4.2f, 0}).pitch(-9), 8.6f, 7.7f, .75f, RED, 1.7f);
            m.cone(hd.out({-8.6f, 3, 1}), hd.out({-14 - p.cape * .5f, -1 + std::fabs(p.cape) * .3f, 2}), 1.1f, .8f, RED);
        }
        if (hero && tier == 2) {
            m.next(); m.ell(hd.at({-2.6f, -1.6f, 0}), {7, 7.6f, 7.9f}, CHAIN);
            m.next(); m.cup(hd.at({0, 2, 0}).pitch(-6), {9.4f, 11, 8.7f}, 1.4f, STEEL); m.next(); m.ring(hd.at({0, 3.6f, 0}).pitch(-6), 9.2f, 8.5f, 1, DSTEEL, 1.2f); m.box(hd.at({9.2f, 0, 0}).pitch(-4), {.8f, 4, 1.1f}, .5f, DSTEEL);
            m.cone(hd.out({9.2f, 5, 0}), hd.out({-7, 11, 0}), .8f, .8f, DSTEEL);
        }
        if (hero && tier == 3) {
            m.next(); m.cup(hd.at({-.4f, 1, 0}).pitch(-8), {9.7f, 10.8f, 9}, 2.6f, STEEL);
            m.ell(hd.at({-3.6f, -.8f, 0}), {6.6f, 9, 8.6f}, STEEL, 2);
            for (int s = -1; s <= 1; s += 2) { m.next(); m.ell(hd.at({3.2f, -4.4f, 6.9f * s}), {4.6f, 5, 1.7f}, STEEL); }
            m.next(); m.ring(hd.at({-.2f, 4.2f, 0}).pitch(-8), 9.5f, 8.9f, .95f, GOLD, 1.3f); m.cone(hd.out({9.2f, 5.6f, 0}), hd.out({-6, 12, 0}), .95f, .95f, GOLD); m.ell(hd.at({9.4f, 6.2f, 0}), {1.5f, 2.4f, 1.7f}, GOLD);
            for (int s = -1; s <= 1; s += 2) { m.next(); m.cone(hd.out({-1, 3, 9.2f * s}), hd.out({-8, 12, 11.f * s}), 2, .5f, GOLD); m.cone(hd.out({-1.5f, 1.5f, 9.2f * s}), hd.out({-9, 6.5f, 10.8f * s}), 1.7f, .4f, GOLD, 1); }
            m.next(); m.cone(hd.out({-1, 11.5f, 0}), hd.out({-6, 17, 0}), 1.6f, 3, CLOTH); m.cone(hd.out({-6, 17, 0}), hd.out({-13 - p.cape * .4f, 13, 0}), 3, 2.8f, CLOTH, 2); m.cone(hd.out({-13 - p.cape * .4f, 13, 0}), hd.out({-17 - p.cape * .8f, 4, 0}), 2.8f, .9f, CLOTH, 2);
        }
        if (king) {
            m.next(); m.ell(hd.at({-3.4f, 0, 0}), {6.4f, 8.6f, 8}, BEARD, 0); m.ell(hd.at({-5, -7, 0}), {4.2f, 7, 7}, BEARD, 3);
            m.next(); m.ell(hd.at({5, -6.6f, 0}), {4, 4.2f, 5.6f}, BEARD); m.cone(hd.out({5.2f, -8, 0}), hd.out({6.4f, -19, 0}), 4.6f, 1.2f, BEARD, 3); m.ell(hd.at({8, -3.4f, 2}), {1.6f, 1.2f, 2.8f}, BEARD, 1); m.ell(hd.at({8, -3.4f, -2}), {1.6f, 1.2f, 2.8f}, BEARD, 1);
            m.next(); m.ring(hd.at({-.2f, 5.6f, 0}).pitch(-5), 8.6f, 7.9f, 1.15f, GOLD, 1.8f);
            for (int i = 0; i < 8; i++) { float a = i * 45 * RAD; V q{std::cos(a) * 8.7f - .2f, 6.4f + std::cos(a) * .7f, std::sin(a) * 8}; m.cone(hd.out(q), hd.out(q * 1.08f + V{0, 6.4f, 0}), 1.8f, .55f, GOLD); }
            m.next(); m.ell(hd.at({9.2f, 6.6f, 0}), {1.2f, 1.7f, 1.6f}, GEM); m.cup(hd.at({-.2f, 5, 0}), {7.6f, 7, 7}, 0, WINE);
        }
        if (elda) {  // panuelo, rodete y mechones grises
            m.next(); m.ell(hd.at({-2.6f, -.6f, 0}), {6.6f, 8, 7.7f}, BEARD); m.cone(hd.out({4.6f, 6, 3.4f}), hd.out({5.4f, .5f, 6.4f}), 2.2f, 1, BEARD, 1.5f); m.cone(hd.out({4.6f, 6, -3.4f}), hd.out({5.4f, .5f, -6.4f}), 2.2f, 1, BEARD, 1.5f);
            m.next(); m.ell(hd.at({-9.4f, 3.4f, 0}), {4.2f, 4.2f, 4.2f}, BEARD);
            m.next(); m.cup(hd.at({-1.4f, 2.4f, 0}).pitch(-20), {9.2f, 8.4f, 8.6f}, .4f, WINE); m.ring(hd.at({-1.1f, 3.8f, 0}).pitch(-20), 9, 8.3f, .8f, WINE, 1.3f);
        }
        if (tom) {  // pelo revuelto
            m.next(); m.cup(hd.at({-1.2f, 2, 0}).pitch(-16), {9, 8.6f, 8.3f}, -.6f, HAIR); m.ell(hd.at({-5.4f, -1, 0}), {4.4f, 6.2f, 6.4f}, HAIR, 2.5f);
            m.cone(hd.out({5, 8, 3}), hd.out({9, 4.6f, 4.6f}), 2.6f, .7f, HAIR, 1.6f); m.cone(hd.out({5, 8.4f, -1}), hd.out({9.6f, 5.8f, -1}), 2.6f, .7f, HAIR, 1.6f);
            m.cone(hd.out({-4, 8, 1}), hd.out({-9.5f, 12.5f, 3}), 2.8f, .5f, HAIR, 2); m.cone(hd.out({-7, 3, 2}), hd.out({-13, 4.5f, 4}), 3, .5f, HAIR, 2); m.cone(hd.out({-7, -2, 2}), hd.out({-12, -4, 4}), 2.8f, .5f, HAIR, 2);
        }
        if (bram) {  // pelo corto, barba tupida y parche
            m.next(); m.cup(hd.at({-1.6f, 1.6f, 0}).pitch(-18), {8.8f, 8.6f, 8}, .2f, BEARD); m.ell(hd.at({-4.6f, -1.4f, 0}), {4, 6, 6.8f}, BEARD, 2);
            m.next(); m.ell(hd.at({4.6f, -7, 0}), {4.8f, 4.6f, 6}, BEARD); m.cone(hd.out({5, -9, 0}), hd.out({5.6f, -14.5f, 0}), 4.2f, 1.6f, BEARD, 3); m.ell(hd.at({8, -3.4f, 2}), {1.6f, 1.2f, 2.8f}, BEARD, 1); m.ell(hd.at({8, -3.4f, -2}), {1.6f, 1.2f, 2.8f}, BEARD, 1);
            m.next(); m.ell(hd.at({7, -.2f, 3.3f}), {1.6f, 2.4f, 2.3f}, DARK); m.cone(hd.out({7, 1.4f, 3.4f}), hd.out({-2, 6, 8}), .6f, .6f, DARK); m.cone(hd.out({7, 1.4f, 3}), hd.out({5, 6.6f, -4}), .6f, .6f, DARK);
        }
        if (shop) {
            m.next(); m.ell(hd.at({3.2f, -5.4f, 0}), {5.6f, 4.8f, 6}, HAIR); m.ell(hd.at({7.6f, -3.2f, 2}), {1.8f, 1.3f, 2.8f}, HAIR, 1); m.ell(hd.at({7.6f, -3.2f, -2}), {1.8f, 1.3f, 2.8f}, HAIR, 1);
            m.next(); m.ell(hd.at({-4.6f, -1.6f, 0}), {4, 4.4f, 7.4f}, HAIR);
        }
    }
    // --- cuello y hombros
    if (hero && tier < 2) { m.next(); m.ring(torso.at({.8f, 25.2f, 0}).pitch(10), 4.6f, 5, 2, RED, 1.1f, WOVEN); if (!tier) { m.next(); m.cone(B({-4, 24, 2}), B({-10 - p.cape * .8f, 15 + std::fabs(p.cape) * .5f, 4}), 2.2f, 1.6f, RED); m.cone(B({-10 - p.cape * .8f, 15 + std::fabs(p.cape) * .5f, 4}), B({-13 - p.cape * 1.4f, 8 + std::fabs(p.cape), 5}), 1.7f, 1.8f, RED, 1); } }
    if (king) { m.next(); m.ring(torso.at({-.6f, 24.4f, 0}).pitch(8), 6.4f, 8.6f, 2.7f, FUR, 1, WOVEN); }
    if (mail || (hero && tier == 3)) { m.next(); m.ring(torso.at({.4f, 25, 0}), 4.6f, 5.2f, 1.6f, tier == 3 ? GOLD : CHAIN); }

    // --- brazos
    Grip g{};
    for (int s = -1; s <= 1; s += 2) {
        bool right = s > 0;
        float sw = shop ? 11.5f : 10.2f, up = right ? p.ru : p.lu, fo = right ? p.rf : p.lf, ab = (right ? p.ra : p.la) * s;
        V s0 = B({0, 21.5f, sw * s}), e0 = s0 + torso.dir(swing(up, ab)) * U, h0 = e0 + torso.dir(swing(fo, ab * -.25f)) * F, fdir = unit(h0 - e0);
        m.next();
        if (skel) {
            m.ell(Frame{s0}, {2.6f, 2.6f, 2.6f}, BONE); m.cone(s0, e0, 1.4f, 1.3f, BONE, 1); m.ell(Frame{e0}, {2.2f, 2.2f, 2.2f}, BONE, 1);
            m.cone(e0, h0, 1.3f, 1.1f, BONE, 1); m.cone(e0 + V{0, -1.4f, 1}, h0 + V{0, -1, 1}, .7f, .7f, BONE);
            m.next(); m.ell(Frame{h0}, {2.7f, 2.4f, 2.6f}, BONE, 0); m.cone(h0, h0 + fdir * 3.2f, 1.6f, 1.1f, BONE, 1);
            if (right) { m.next(); m.cup(Frame{s0 + V{0, -1, 1}}, {5.6f, 5.4f, 5.4f}, .4f, RUST); }
        } else {
            Mat upM = plate ? metal : mail ? CHAIN : gob ? SKIN : shop || folk ? wear : CLOTH, foM = plate || mail ? metal : elda ? wear : shop || gob || folk ? SKIN : hide ? LEATHER : SKIN, haM = plate || mail ? metal : hide ? BOOT : SKIN;
            m.cone(s0, e0, 4.6f, 3.6f, upM, 1.5f); m.cone(e0, lerp(e0, h0, .3f), 3.6f, 3.4f, upM, 1.5f);
            m.next(); m.cone(lerp(e0, h0, .25f), lerp(e0, h0, .95f), 3.4f, 2.7f, foM, 1, king || (hero && tier == 3) ? TRIM : PLAIN);
            if (hero && tier < 2) m.cone(lerp(e0, h0, .45f), lerp(e0, h0, .82f), 3.4f, 3.1f, tier ? BOOT : LEATHER, 0, BANDS);
            if (plate || mail) { m.next(); m.ell(Frame{e0}, {3.9f, 3.9f, 3.9f}, king || (hero && tier == 3) ? GOLD : metal); }
            m.next(); m.ell(Frame{h0}, {3.3f, 3.1f, 3.2f}, haM); m.cone(h0 + fdir * 1.2f, h0 + fdir * 2.6f + V{0, .8f, 0}, 2.2f, 1.7f, haM, 1.2f);
            if (plate || mail || hide) {  // hombreras
                Frame pf = torso; pf.o = s0 + torso.dir({0, .6f, 1.2f * s}); pf = pf.pitch(-up * .35f);
                float big = king ? 1.2f : hero && tier == 3 ? 1.14f : hide ? .86f : 1;
                Mat pm = hide ? LEATHER : metal;
                if (!hide) { m.next(); m.cup(pf.at({0, -3.4f, .5f * s}), {6.2f * big, 6 * big, 5.8f * big}, -1, pm, TRIM); }
                m.next(); m.cup(pf, {7 * big, 6.4f * big, 6.4f * big}, -1.2f, pm, king || (hero && tier == 3) ? TRIM : hide ? STUDS : PLAIN);
                if (king) { m.next(); m.cone(pf.out({0, 5, 1.5f * s}), pf.out({-1, 12, 4.5f * s}), 2, .4f, GOLD); }
            }
        }
        if (right) {
            V d = unit(torso.dir({0, 0, 0}) + hip.dir(swing(p.w, p.wz)));
            g = {h0 + fdir, d, weaponReach(king ? 5 : skel || gob ? 4 : sold ? 3 : tier)};
            if (elda) {  // canasta con hierbas
                Frame c; c.o = g.hand + V{0, -9, 0};
                m.next(); m.ring(Frame{g.hand + V{0, -5, 0}}.roll(90), 5.4f, 6, .8f, WOOD);
                m.next(); m.cone(c.o + V{0, 2, 0}, c.o + V{0, -3, 0}, 6.6f, 5, WOOD, 0, BANDS);
                m.next(); m.ell(c.at({2, 6, 2}), {3, 3.4f, 3}, LEAF); m.ell(c.at({-3, 6.4f, 0}), {3, 4, 3}, LEAF, 1); m.next(); m.ell(c.at({1, 7, -3}), {2.6f, 2, 2.6f}, GLOW);
            }
            if (bram) {  // muleta
                V top = g.hand + V{-2, 9, 1}, foot{g.hand.x + 3, .8f, g.hand.z + 2};
                m.next(); m.cone(top, foot, 1.5f, 1.3f, WOOD, 0, BANDS); m.next(); m.cone(top + V{-4, .5f, 0}, top + V{4, .5f, 0}, 1.9f, 1.9f, LEATHER);
            }
            if (armed && !shop && !folk) weapon(m, king ? 5 : skel || gob ? 4 : sold ? 3 : tier, g.hand, d, hip.dir({.25f, 0, 1}));
        } else if (sold) {
            Frame f = torso; f.o = h0 + V{3.6f, 0, -1}; f = f.pitch(-p.lean).yaw(-14);
            m.next(); m.add({SHIELD, f, {11, 18, 0}, {}, 0, 0, STEEL, 0, 0, CROSS, {}, 0});
        }
    }
    return g;
}

// ------------------------------------------------------------ pintura: dibujos sobre cada pieza
struct Look { V c; Mat m; };
static V rgb(u32 c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
static Look paint(const Model& m, int who, V p, Kind kind) {
    const Part& t = m.parts[who];
    V q = t.f.in(p);
    Look o{rgb(DEF[t.m].c), t.m};
    auto use = [&](Mat x) { o = {rgb(DEF[x].c), x}; };
    float n = fbm(p.x * .35f + 40, p.y * .35f + p.z * .2f, 3, int(t.m)), along = 0;
    if (t.s == CONE) { V ba = t.b - t.a; along = dot(p - t.a, ba) / std::max(.1f, len(ba)); }
    switch (t.m) {
    case STEEL: case DSTEEL: o.c = o.c * (.93f + n * .16f); break;
    case CHAIN: { V v = t.f.in(p); float a = std::fmod(std::fabs(v.y + v.x * .3f) + 100, 2.6f), b = std::fmod(std::fabs(v.z + v.x) + (int(std::fabs(v.y) / 2.6f) & 1) * 1.3f + 100, 2.6f); o.c = o.c * ((a - 1.3f) * (a - 1.3f) + (b - 1.3f) * (b - 1.3f) < .75f ? .62f : 1.12f); break; }
    case HAIR: case BEARD: case PLUME: { float s = std::sin((q.z * 1.5f + q.y * .5f + n * 5)); o.c = o.c * (s > .5f ? 1.2f : s < -.6f ? .78f : 1); break; }
    case FUR: o.c = o.c * (.9f + n * .2f); if (hash2(int(std::floor(q.z / 3.2f)), int(std::floor(std::atan2(q.y, q.x) * 3)), 4) > .74f) o.c = rgb(0x3A3040); break;
    case BONE: o.c = o.c * (.82f + n * .36f); if (n < .3f) o.c = o.c * .8f; break;
    case RUST: { float r = fbm(p.x * .5f, p.y * .5f + p.z, 3, 77); o.c = r > .56f ? rgb(0x8E93A0) : r < .4f ? rgb(0x7A4630) : o.c; break; }
    case WOOD: o.c = o.c * (.85f + .3f * noise2(along * .25f + q.y * .2f, q.z * 2 + q.x * 2, 9)); break;
    case RAG: o.c = o.c * (.75f + n * .5f); break;
    case PELT: case PELTD: { float f = noise2(p.x * .28f + p.y * .5f, p.y * .9f - p.x * .35f + p.z * .6f, 21), g = std::sin(p.x * .9f + p.y * 1.7f + f * 9); o.c = o.c * (.74f + f * .4f + (g > .6f ? .14f : g < -.7f ? -.14f : 0)); break; }
    default: o.c = o.c * (.92f + n * .16f);
    }
    switch (t.p) {
    case FACE: {
        V h = q; if (t.a.y < 6) h = {q.x + 1.6f, q.y - 3.8f - 1, q.z}; // al sistema de la cabeza
        float z = std::fabs(h.z);
        if (h.x > 2) {
            if (z > 1.6f && z < 5 && h.y > -2.1f && h.y < 1.3f) {
                if (kind == KING) use(z > 2 && z < 4.3f && h.y > -1.5f && h.y < .7f ? GEM : DARK);
                else if (kind == GOBLIN) use(z > 2.6f && z < 4.f && h.y > -1.4f && h.y < .6f ? DARK : EYE);
                else { use(WHITE); if (z > 2 && z < 4) o.c = kind == SHOPKEEPER ? rgb(0x4A2C1C) : rgb(0x1E3F86); if (h.y > .6f) o.c = rgb(0x3A1E18); }
            }
            float br = kind == KING ? 1.6f + (3 - z) * -.35f : 2.1f;
            if (z > 1.2f && z < 5.4f && h.y > br && h.y < br + 1.5f) use(kind == KING ? BEARD : kind == GOBLIN ? DARK : HAIR);
            if (z < 2.1f && h.y > -6.4f && h.y < -5.3f) o.c = rgb(0x9A3F36);
            if (z > 3.2f && z < 5.6f && h.y > -4.4f && h.y < -2.2f) o.c = o.c * .97f + V{8, -8, -6};
        }
        break;
    }
    case SKULL: {
        V h = q; if (t.s == BOX) h = {q.x + 4, q.y - (t.a.y > 2 ? 5.6f : 9.6f), q.z};
        float z = std::fabs(h.z);
        if (h.x > 2 && t.s != RING) {
            float e = (z - 3.2f) * (z - 3.2f) / 5.2f + (h.y + 1.6f) * (h.y + 1.6f) / 5;
            if (e < 1) { use(DARK); if (e < .2f) use(GEM); }
            if (z < 1.1f && h.y < -3.6f && h.y > -5.8f) use(DARK);
            if (h.y < -7.4f && h.y > -9.6f && std::fmod(z + .4f, 2.f) < .6f) use(DARK);
        }
        break;
    }
    case HELM:
        if (q.x > 2 && q.y > -.6f && q.y < 1.5f && std::fabs(q.z) < 6.3f) use(DARK);
        else if (q.x > 3 && q.y < -2.4f && q.y > -7 && std::fmod(std::fabs(q.z) + .3f, 2.2f) < .8f && std::fmod(q.y + 20, 2.2f) < 1.2f) use(DARK);
        break;
    case CROSS:
        if (t.s == SHIELD) {
            float R = (t.a.x * t.a.x + t.a.y * t.a.y) / (2 * t.a.x), e = q.y > 0 ? std::min(t.a.x - std::fabs(q.z), t.a.y * .62f - q.y) : R - len2(std::fabs(q.z) + R - t.a.x, q.y);
            if (e < 1.7f) use(GOLD); else if (std::fabs(q.z) < 2.2f || std::fabs(q.y - 2) < 2.2f) use(RED); else { use(WHITE); o.c = o.c * (.9f + n * .12f); }
        } else { V b = m.parts[who].f.in(p); float y = b.y + (t.a.y > 9 ? 17.5f : 7); if (b.x > 0 && ((std::fabs(b.z) < 1.5f && y > 7 && y < 23) || (std::fabs(b.z) < 5 && y > 15.5f && y < 18.6f))) use(GOLD); }
        break;
    case STUDS: { float a = std::fmod(q.z + 101.5f, 4.2f) - 2.1f, b = std::fmod(q.y + 100, 4.2f) - 2.1f; if (t.m == STEEL) {  // coraza: arista central y laminas
                float y = q.y + (t.a.y > 9 ? 17.5f : 7);
                if (y < 9 && std::fmod(y + 30, 3.4f) < .9f) o.c = o.c * .55f; else if (std::fabs(q.z) < .7f && q.x > 0) o.c = o.c * 1.3f;
                else if (std::fabs(std::fabs(q.z) - 5.4f) < .5f && y > 11 && q.x > 0) o.c = o.c * .62f;
            } else if (a * a + b * b < .8f) use(STEEL); else if (std::fabs(b) > 1.85f) o.c = o.c * .8f;
            break; }
    case SURCOAT: {
        float y = q.y + (t.a.y > 9 ? 17.5f : 7);
        if (q.x > 0) { float a = std::fabs(q.z), b = y - 15.5f; if (a < 1.3f && b > -7 && b < 6) use(GOLD); if (a < 4.2f && std::fabs(b - 1.5f) < 1.3f) use(GOLD);  }
        if (std::fabs(q.z) > 6.6f) use(STEEL);
        break;
    }
    case ROYAL: { float y = q.y + (t.a.y > 9 ? 17.5f : 7); if (q.x > 0 && (std::fabs(q.z) < 1 || std::fabs(std::fabs(q.z) - (y - 8) * .42f) < .9f)) use(GOLD); break; }
    case TRIM: if (t.s == CUP ? q.y < t.r1 + 1.7f : t.s == ELL && t.m != STEEL ? false : t.s == ELL ? q.x * q.x / (t.a.x * t.a.x) + q.y * q.y / (t.a.y * t.a.y) > .74f : along < 1.6f && t.s == CONE) use(kind == SOLDIER ? DSTEEL : GOLD); break;
    case HEM: {
        if (t.s == CAPE) { float w = t.r2 - std::fabs(q.z), d = q.y - t.b.y; if (d < 2.6f || w < .7f) use(GOLD); else if (kind == KING && hash2(int(std::floor(q.z / 6)), int(std::floor(q.y / 7)), 8) > .55f && std::fabs(std::fmod(q.z + 60, 6.f) - 3) + std::fabs(std::fmod(q.y + 70, 7.f) - 3.5f) < 1.7f) use(GOLD); }
        else if (along > len(t.b - t.a) + t.r2 * .45f) use(GOLD);
        break;
    }
    case BELLY: if (q.y < -t.a.y * .30f + (n - .5f) * 5) o.c = o.c * 1.32f + V{10, 6, 0}; else if (q.y > t.a.y * .45f + (n - .5f) * 6) o.c = o.c * .72f; break;
    case MARK: {  // lomo de la arana: rayas y puntos violetas
        float u = q.x / t.a.x, v = q.y / t.a.y, z = std::sin(u * 7.5f + v * v * 3);
        if (v > -.35f && z > .62f) { o.c = rgb(0xC24A9A); } else if (v < -.2f) o.c = o.c * .7f;
        break;
    }
    case LEGS: if (std::fmod(along + 40, 9.f) < 3) o.c = rgb(0x9A6BA8); break;
    case BANDS: if (std::fmod(along + 30, 3.f) < .9f) o.c = o.c * .68f; break;
    case WOVEN: if (std::fmod(q.y + q.z * .5f + 60, 3.f) < .8f) o.c = o.c * .9f; break;
    default: break;
    }
    return o;
}

// ------------------------------------------------------------ de 3D a pixeles
struct Cell { int w, h, ax, ay; float unit; };  // tamano, punto de apoyo y unidades del modelo por pixel
struct Sheet { Image c, n, m, l; Sheet(int w, int h) : c(w, h), n(w, h, 0xFF808000), m(w, h, 0xFFFFFF00), l(w, h, 0xFF0000FF) {} };

static u32 pack(float r, float g, float b) { auto f = [](float v) { return u32(cl(v) * 255 + .5f); }; return 0xFF000000 | f(r) << 16 | f(g) << 8 | f(b); }
static u32 color(V c) { auto f = [](float v) { return u32(cl(v, 0, 255)); }; return 0xFF000000 | f(c.x) << 16 | f(c.y) << 8 | f(c.z); }

static const float YAW = 43;
static V toView(V p) { float c = std::cos(YAW * RAD), s = std::sin(YAW * RAD); return {p.x * c - p.z * s, p.y, p.x * s + p.z * c}; }
static V toModel(V v) { float c = std::cos(YAW * RAD), s = std::sin(YAW * RAD); return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c}; }

static void raster(Sheet& out, int ox, int oy, const Model& m, const Cell& cell, float size, Kind kind) {
    int w = cell.w, h = cell.h;
    struct Hit { float z = -1e9f; int part = -1; V n; Look k; float ao = 1, thick = 0; };
    std::vector<Hit> hits(size_t(w) * h);
    const V dir = toModel({0, 0, -1});
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        V v{(x + .5f - cell.ax) * cell.unit / size, (cell.ay - y - .5f) * cell.unit / size, 70};
        V o = toModel(v);
        float t = 0, d = 0;
        for (int i = 0; i < 90 && t < 140; i++) { d = m.dist(o + dir * t); if (d < .06f) break; t += std::max(.08f, d * .85f); }
        if (d >= .3f || t >= 140) continue;
        Hit& a = hits[size_t(y) * w + x];
        V p = o + dir * t;
        m.dist(p, &a.part);
        a.z = 70 - t;
        V n = m.normal(p);
        a.k = paint(m, a.part, p, kind);
        a.n = toView(n);
        float occ = 0, k = .5f;
        for (float e : {1.5f, 3.5f, 7.f}) { occ += k * std::max(0.f, e - m.dist(p + n * e)) / e; k *= .8f; }
        a.ao = cl(1 - occ * .85f);
        float b = 140;  // espesor: se entra tambien por atras
        for (int i = 0; i < 50 && b > t; i++) { float e = m.dist(o + dir * b); if (e < .1f) break; b -= std::max(.1f, e * .85f); }
        a.thick = std::max(0.f, b - t);
    }
    const V light = unit({-.45f, .75f, .5f});
    auto at = [&](int x, int y) -> const Hit* { return x < 0 || y < 0 || x >= w || y >= h || hits[size_t(y) * w + x].part < 0 ? nullptr : &hits[size_t(y) * w + x]; };
    const float gap = cell.unit > 1.5f ? 5.5f : 3.2f;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const Hit* a = at(x, y);
        int X = ox + x, Y = oy + y;
        if (!a) {
            if (at(x - 1, y) || at(x + 1, y) || at(x, y - 1) || at(x, y + 1)) {  // contorno
                const Hit* e = at(x - 1, y) ? at(x - 1, y) : at(x + 1, y) ? at(x + 1, y) : at(x, y - 1) ? at(x, y - 1) : at(x, y + 1);
                out.c.set(X, Y, color(e->k.c * .10f + V{10, 7, 16}));
                V n = unit(V{e->n.x, e->n.y, .25f});
                out.n.set(X, Y, pack(n.x * .5f + .5f, n.y * .5f + .5f, 18 / 64.f)); out.m.set(X, Y, pack(.8f, .7f, 0)); out.l.set(X, Y, pack(0, 0, 1));
            }
            continue;
        }
        const MatDef& d = DEF[a->k.m];
        // Tonos planos: 4 bandas, sombra azulada y luz calida.
        float s = (dot(a->n, light) * .5f + .5f) * (.55f + .45f * a->ao) + (d.metal > .5f ? .20f * std::sin(a->n.y * 5.5f + a->n.x * 2) - .05f : 0);
        int band = s < .30f ? 0 : s < .52f ? 1 : s < .77f ? 2 : 3;
        static const V tone[4] = {{.56f, .55f, .70f}, {.80f, .79f, .87f}, {1, 1, 1}, {1.20f, 1.17f, 1.08f}};
        V c{a->k.c.x * tone[band].x, a->k.c.y * tone[band].y, a->k.c.z * tone[band].z};
        if (d.metal > .5f && s > .88f) c = lerp(c, {255, 252, 240}, .5f);
        // Lineas internas donde una pieza tapa a otra.
        bool crease = false;
        for (auto [i, j] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) { const Hit* b = at(x + i, y + j); if (b && b->z - a->z > gap) crease = true; }
        if (d.emis > 0) c = a->k.c; else if (crease) c = c * .36f + V{4, 2, 10};
        else { const Hit *r = at(x + 1, y), *u = at(x, y + 1); if (cell.unit < 1.5f && ((r && m.parts[r->part].id != m.parts[a->part].id) || (u && m.parts[u->part].id != m.parts[a->part].id))) c = c * .74f; }
        out.c.set(X, Y, color(c));
        out.n.set(X, Y, pack(a->n.x * .5f + .5f, a->n.y * .5f + .5f, (16 + cl(a->thick * .35f, 0, 14)) / 64));
        out.m.set(X, Y, pack(cl(d.rough + (hash2(X, Y, 3) - .5f) * .06f), std::max(.3f, a->ao), d.sss));
        out.l.set(X, Y, pack(d.emis, d.metal, 1));
    }
}

// Estela del arma: superficie barrida entre dos poses.
static void trail(Sheet& out, int ox, int oy, const Cell& cell, float size, Kind k, int tier, const Pose& a, const Pose& b, float from) {
    const int N = 40;
    std::vector<V> tip, mid;
    for (int i = 0; i <= N; i++) {
        Model tmp;
        Grip g = build(tmp, k, tier, mixPose(a, b, from + (1 - from) * i / N), false);
        V t = toView(g.hand + g.dir * g.reach), c = toView(g.hand + g.dir * (g.reach * (.86f - .5f * i / N)));
        auto px = [&](V v) { return V{cell.ax + v.x * size / cell.unit, cell.ay - v.y * size / cell.unit, 0}; };
        tip.push_back(px(t)); mid.push_back(px(c));
    }
    V edge = rgb(0xFFFFFF), body = k == GOBLIN ? rgb(0xCFE89A) : k == KING ? rgb(0xFF7A66) : k == SKELETON ? rgb(0xE8D9B0) : rgb(0xA9DCFF);
    for (int i = 0; i < N; i++) for (int q = 0; q <= 60; q++) for (int s = 0; s < 6; s++) {
        float u = q / 60.f, f = (i + s / 6.f) / N;
        V p = lerp(lerp(tip[i], tip[i + 1], s / 6.f), lerp(mid[i], mid[i + 1], s / 6.f), u);
        int x = int(p.x), y = int(p.y);
        if (x < 1 || y < 1 || x >= cell.w - 1 || y >= cell.h - 1) continue;
        static const int B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        if (f * (1.25f - u * .6f) < (B[(y & 3) * 4 + (x & 3)] + .5f) / 22) continue;
        int X = ox + x, Y = oy + y;
        if (out.c.get(X, Y) >> 24 == 255 && f > .93f) continue;
        out.c.set(X, Y, (color(u < .28f ? edge : body) & 0xFFFFFF) | u32(120 + 110 * f) << 24);
        out.l.set(X, Y, pack(1, 0, 1)); out.m.set(X, Y, pack(.5f, 1, 0));
    }
}

static Pose idle(float t) { Pose p; float s = std::sin(t * 6.2832f), c = std::sin(t * 6.2832f - .9f); p.crouch = .6f + s * .6f; p.ru += c * 2.5f; p.rf += c * 3; p.lu += c * 2.5f; p.lf += c * 2; p.w += c * 2; p.head = c * 1.5f; p.cape = 5 + c * 2.2f; return p; }
static Pose walk(float t) {
    Pose p; float a = t * 6.2832f, c = std::sin(a), k = std::cos(a);
    p.lt = 4 + c * 27; p.rt = 4 - c * 27; p.ls = p.lt - 8 - std::max(0.f, k) * 46; p.rs = p.rt - 8 - std::max(0.f, -k) * 46;
    p.lean = 8; p.twist = -c * 7; p.ru = c * 20; p.rf = p.ru + 48; p.lu = -c * 24; p.lf = p.lu + 42; p.w = 132 + c * 5; p.cape = 8 + std::fabs(k) * 4; p.crouch = std::fabs(c) * .8f; p.head = -3;
    return p;
}
struct Key { Pose p; };
static std::vector<Pose> attackPoses() {
    Pose wind = idle(0); wind.lean = -8; wind.twist = 34; wind.ru = 172; wind.rf = 215; wind.ra = 24; wind.w = 238; wind.lu = 45; wind.lf = 78; wind.crouch = 2; wind.cape = -1; wind.lt = 24; wind.ls = 0; wind.rt = -20; wind.rs = -38;
    Pose hit = wind; hit.lean = 17; hit.twist = -26; hit.ru = 74; hit.rf = 82; hit.ra = 4; hit.w = 84; hit.wz = 2; hit.lu = -38; hit.lf = -8; hit.lt = 47; hit.ls = -3; hit.rt = -34; hit.rs = -50; hit.cape = 17; hit.crouch = 0; hit.head = -8;
    Pose follow = hit; follow.lean = 21; follow.twist = -40; follow.ru = 34; follow.rf = 38; follow.w = 50; follow.cape = 13; follow.ra = -8;
    Pose rest = idle(0);
    Pose ready = mixPose(idle(0), wind, .55f);
    return {ready, wind, mixPose(wind, hit, .62f), hit, follow, mixPose(follow, rest, .45f), mixPose(follow, rest, .82f)};
}

static const Cell BIG{224, 192, 112, 176, 1}, SMALL{112, 96, 56, 88, 2};

static bool write(const std::string& dir, const std::string& n, const Sheet& s) {
    std::string m = dir + "/maps/" + n;
    return savePng(dir + "/" + n + ".png", s.c) && savePng(m + "_n.png", s.n) && savePng(m + "_m.png", s.m) && savePng(m + "_l.png", s.l);
}

// ------------------------------------------------------------ bestias
struct Beast {
    float x = 0, lift = 0, body = 0, roll = 0;      // avance, altura extra, inclinacion (+ = hocico abajo), giro para caer
    float neck = 38, head = 8, jaw = 4;              // angulo del cuello sobre el horizonte, cabeza hacia abajo, boca abierta
    float leg[4] = {0, 0, 0, 0};                     // delanteras (lejos, cerca) y traseras: balanceo
    float fold = 0, tail = -30, sway = 0;            // patas encogidas, cola
};
static Beast mixBeast(const Beast& a, const Beast& b, float t) {
    Beast o;
    const float *p = &a.x, *q = &b.x;
    float* r = &o.x;
    for (size_t i = 0; i < sizeof(Beast) / sizeof(float); i++) r[i] = p[i] + (q[i] - p[i]) * t;
    return o;
}

static void wolf(Model& m, bool great, const Beast& p) {
    const Mat fur = great ? PELTD : PELT, dark = great ? DARK : PELTD;
    struct Leg { V top, a, b, paw; bool front; int s; } legs[4];
    Frame tilt = Frame{}.roll(p.roll).pitch(p.body);
    float low = 0;
    for (int i = 0; i < 4; i++) {
        Leg& l = legs[i];
        l.front = i < 2; l.s = i % 2 ? 1 : -1;
        float g = p.leg[i], f = p.fold;
        if (l.front) { l.top = {12, -3, 6.2f * l.s}; l.a = l.top + swing(g - 8 - f * .9f) * 13; l.b = l.a + swing(g + 6 + f * 1.1f) * 12; l.paw = l.b + swing(g + 14 + f * .4f) * 5; }
        else { l.top = {-15, -1, 5.8f * l.s}; l.a = l.top + swing(g + 30 + f * .8f) * 13; l.b = l.a + swing(g - 42 - f * .9f) * 12; l.paw = l.b + swing(g + 8 + f * .3f) * 8; }
        low = std::min(low, tilt.dir(l.paw).y);
    }
    Frame b = tilt;
    b.o = {p.x, std::max(10.f, 2.2f - low) + p.lift, 0};
    auto B = [&](V q) { return b.out(q); };
    for (auto& l : legs) {
        m.next();
        if (l.front) { m.ell(b.at(l.top + V{0, 1, 0}), {5.6f, 7.5f, 4}, fur); m.cone(B(l.top), B(l.a), 4.6f, 3.2f, fur, 2.5f); }
        else { m.ell(b.at(l.top + V{1, 0, 0}), {6.8f, 7.6f, 4}, fur); m.cone(B(l.top + V{1, -2, 0}), B(l.a), 5.6f, 3.3f, fur, 3); }
        m.cone(B(l.a), B(l.b), 3, 2.1f, fur, 1.5f); m.cone(B(l.b), B(l.paw), 2.2f, 2.3f, fur, 1.2f);
        V f = unit(b.dir({1, 0, 0}) + V{0, p.roll ? 0 : -b.dir({1, 0, 0}).y, 0});
        m.cone(B(l.paw), B(l.paw) + f * 3.4f, 2.7f, 2.3f, dark, 1.5f);
        m.next(); for (int k = -1; k <= 1; k++) m.cone(B(l.paw) + f * 4.6f + b.dir({0, 0, 1.4f * k}), B(l.paw) + f * 7.2f + b.dir({0, -1.2f, 1.6f * k}), .7f, .2f, BONE);
    }
    m.next();
    m.ell(b.at({11, 0, 0}), {12, 11, 8.8f}, fur, 0, BELLY); m.ell(b.at({-4, 1, 0}), {14, 8.4f, 7}, fur, 5, BELLY); m.ell(b.at({-16, .5f, 0}), {10, 8, 7}, fur, 5, BELLY);
    const V n0{17, 5, 0}, up = swing(p.neck + 90) * 15.f, n1 = n0 + V{up.x, up.y, 0};
    m.cone(B(n0), B(n1), 8.6f, 6, fur, 4);
    m.ell(b.at(n0 + V{2, -4, 0}), {6.5f, 9, 6.6f}, fur, 4, BELLY);
    // pelo erizado: de la nuca a la cola
    m.next();
    for (int i = 0; i < 9; i++) { float t = i / 8.f, len = (great ? 9 : 5) * (1 - t * .55f); V at = i < 3 ? lerp(n1, n0, i / 3.f) + V{-3, 5, 0} : V{17 - (i - 3) * 6.4f, 9.4f - std::fabs(i - 5.f) * .5f, 0};
        for (int s = -1; s <= 1; s++) m.cone(B(at + V{0, -2, s * 2.6f}), B(at + V{-len * .9f, len * .75f - std::abs(s) * 1.5f, s * 4.2f}), 2.6f, .4f, dark, 1); }
    if (great) { m.next(); for (int i = 0; i < 9; i++) { float a = (-70 + i * 35) * RAD; V c = lerp(n0, n1, .35f); m.cone(B(c + V{0, std::cos(a) * 7, std::sin(a) * 6.5f}), B(c + V{-9, std::cos(a) * 15 - 2, std::sin(a) * 12}), 4.4f, .6f, i % 2 ? PELT : PELTD, 1.5f); } }
    // cola
    m.next();
    V t0{-23, 4, 0}, d1 = swing(p.tail - 90, 16 + p.sway * .5f) * 13, d2 = swing(p.tail - 66, 20 + p.sway) * 17;
    m.cone(B(t0), B(t0 + d1), 2.8f, 4.8f, fur, 0); m.cone(B(t0 + d1), B(t0 + d1 + d2 * .5f), 4.8f, 3.8f, fur, 2); m.cone(B(t0 + d1 + d2 * .5f), B(t0 + d1 + d2), 3.8f, .7f, dark, 2);
    // cabeza
    Frame h = b.at(n1 + unit(V{up.x, up.y, 0}) * 4).pitch(p.head - p.body * .5f);
    m.next();
    m.ell(h, {7.8f, 6.8f, 6.6f}, fur); m.cone(h.out({4, -1.2f, 0}), h.out({14.5f, -2.6f, 0}), 4.2f, 2.7f, fur, 2.5f); m.ell(h.at({1, -3, 0}), {6, 4.4f, 7}, fur, 2);
    for (int s = -1; s <= 1; s += 2) { m.cone(h.out({-2.4f, 3.4f, 4.2f * s}), h.out({-6.4f, 10.8f, 6.2f * s}), 3.7f, .5f, dark, 1.2f); m.cone(h.out({-1, 0, 5.6f * s}), h.out({-7, -3.4f, 9.f * s}), 3, .5f, fur, 1.5f); }
    m.next(); m.ell(h.at({16.6f, -1.4f, 0}), {1.7f, 1.6f, 1.9f}, DARK);
    m.next(); for (int s = -1; s <= 1; s += 2) m.ell(h.at({5.4f, 1.8f, 4.5f * s}), {1.8f, 1.1f, 1.3f}, great ? GEM : EYE);
    Frame j = h.at({3, -4.4f, 0}).pitch(p.jaw);
    m.next(); m.cone(j.out({0, -.6f, 0}), j.out({10.4f, -.8f, 0}), 2.7f, 1.7f, fur);
    m.next(); m.box(j.at({6, .9f, 0}), {4.6f, .5f, 1.6f}, .4f, PLUME);  // lengua
    m.next();
    for (int s = -1; s <= 1; s += 2) {
        for (float u : {7.f, 10.f, 13.f}) m.cone(h.out({u, -3.6f, 2.2f * s}), h.out({u + .4f, u > 12 ? -8.4f : -6.2f, 2.f * s}), 1, .25f, BONE);
        for (float u : {6.f, 9.6f}) m.cone(j.out({u, .2f, 1.7f * s}), j.out({u + .3f, u > 8 ? 4.f : 2.6f, 1.6f * s}), .85f, .25f, BONE);
    }
    if (great) {  // collar con la llave del castillo
        Frame c = b.at(lerp(n0, n1, .72f)).pitch(-(p.neck - 90) - 180);
        m.next(); m.ring(c, 8, 7.8f, 1.7f, LEATHER, 1.5f);
        m.next(); for (int i = 0; i < 9; i++) { float a = i * 40 * RAD; m.cone(c.out({std::cos(a) * 8.6f, 0, std::sin(a) * 8.4f}), c.out({std::cos(a) * 13, 0, std::sin(a) * 12.6f}), 1.3f, .3f, STEEL); }
        V k = B(lerp(n0, n1, .5f) + V{6.5f, -8.5f, 5.5f});
        Frame kf; kf.o = k;
        m.next(); m.ring(kf.pitch(90).yaw(35), 2.9f, 2.9f, 1, GOLD); m.cone(k + V{0, -3, 0}, k + V{0, -12, 0}, 1, 1, GOLD); m.cone(k + V{0, -11, 0}, k + V{3, -11, 1}, 1, .9f, GOLD); m.cone(k + V{0, -8.4f, 0}, k + V{2.4f, -8.4f, 1}, .9f, .8f, GOLD);
    }
}

static void spider(Model& m, const Beast& p) {
    Frame b = Frame{}.roll(p.roll).pitch(p.body);
    b.o = {p.x, (p.roll ? 22 : 20) + p.lift - (p.roll ? 0 : p.fold * .2f), 0};
    auto B = [&](V q) { return b.out(q); };
    for (int i = 0; i < 8; i++) {
        int s = i % 2 ? 1 : -1, n = i / 2;
        static const float az[4] = {38, 74, 108, 146};
        float a = (az[n] + p.leg[(n + (s > 0)) % 4]) * RAD, raise = n == 0 ? p.jaw : 0, in = 1 - p.fold / 100;
        V dir{std::cos(a), 0, std::sin(a) * s}, base = V{8, 0, 0} + V{dir.x * 7, -1, dir.z * 6};
        V knee = base + dir * (15 * in + 2) + V{0, 17 + raise * .35f, 0}, foot;
        if (p.roll) foot = base + dir * (17 * in) + V{0, 30 - p.fold * .16f, 0};              // patas arriba, encogidas
        else { foot = b.in(V{B(base).x, 1.2f, B(base).z} + dir * (32 * in + (n == 0 || n == 3 ? 5 : 0))); if (raise) foot = foot + V{raise * .25f, raise * .9f, 0}; }
        V mid = lerp(knee, foot, .62f) + V{0, 1.5f, 0};
        m.next();
        m.cone(B(base), B(knee), 2.4f, 2.1f, SHELLD, 0, LEGS); m.cone(B(knee), B(mid), 2.1f, 1.5f, SHELLD, .8f, LEGS); m.cone(B(mid), B(foot), 1.5f, .6f, SHELLD, .8f);
    }
    m.next(); m.ell(b.at({8, 0, 0}), {10, 7, 8.6f}, SHELL); m.cone(B({12, 1, 0}), B({17, 0, 0}), 6, 4.6f, SHELL, 3);
    m.next(); m.cone(B({0, 1, 0}), B({-5, 3, 0}), 3, 3, SHELLD);
    m.next(); m.ell(b.at({-15, 7, 0}).pitch(14), {16, 13.5f, 13.5f}, SHELL, 0, MARK); m.cone(B({-28, 3, 0}), B({-33, .5f, 0}), 3.4f, .8f, SHELLD, 2);
    m.next();
    for (int i = 0; i < 26; i++) { float u = hash2(i, 1, 5) * 2 - 1, a = hash2(i, 2, 5) * 6.28f, r = std::sqrt(1 - u * u); V d{u * 16, r * std::cos(a) * 13.5f, r * std::sin(a) * 13.5f}; if (d.y < -6) continue; Frame f = b.at({-15, 7, 0}).pitch(14); m.cone(f.out(d * .96f), f.out(d * 1.2f + V{-2, 0, 0}), .7f, .2f, SHELLD); }
    m.next(); for (int s = -1; s <= 1; s += 2) { m.ell(b.at({20, 3, 2.2f * s}), {1.5f, 1.6f, 1.6f}, GEM); m.ell(b.at({18, 4.6f, 4.6f * s}), {1.3f, 1.4f, 1.4f}, GEM); m.ell(b.at({20.4f, .2f, 4.f * s}), {1, 1, 1}, GEM); m.ell(b.at({15.6f, 5.8f, 5.6f * s}), {1, 1, 1}, GEM); }
    m.next(); for (int s = -1; s <= 1; s += 2) { m.cone(B({19, -3, 2.6f * s}), B({22, -6, 3.f * s}), 2.6f, 2.2f, SHELLD); m.cone(B({22, -6, 3.f * s}), B({21.5f + p.jaw * .03f, -13, 1.6f * s}), 1.7f, .3f, BONE, .8f); }
}

static void beast(Model& m, Kind k, const Beast& p) { if (k == SPIDER) spider(m, p); else wolf(m, k == GREAT_WOLF, p); }

static Beast beastIdle(Kind k, float t) {
    Beast p; float s = std::sin(t * 6.2832f), c = std::sin(t * 6.2832f - 1.1f);
    if (k == SPIDER) { p.lift = s * .9f; p.body = -3 + c; for (int i = 0; i < 4; i++) p.leg[i] = c * (i % 2 ? 1.6f : -1.6f); p.jaw = std::max(0.f, s) * 5; return p; }
    p.neck = 26 + c * 2.5f; p.head = 6 + c * 2; p.jaw = 9 + s * 4; p.fold = 9 + s * 1.5f; p.tail = -22 + c * 4; p.sway = c * 12;
    p.leg[0] = 9; p.leg[1] = -7; p.leg[2] = -5; p.leg[3] = 8;
    return p;
}
static Beast beastWalk(Kind k, float t) {
    Beast p = beastIdle(k, t); float a = t * 6.2832f;
    if (k == SPIDER) { for (int i = 0; i < 4; i++) p.leg[i] = std::sin(a + i * 1.57f) * 14; return p; }
    p.leg[0] = std::sin(a) * 24; p.leg[1] = -p.leg[0]; p.leg[2] = -std::sin(a + .5f) * 24; p.leg[3] = -p.leg[2]; p.fold = 6; p.lift = std::fabs(std::cos(a)) * 1.2f;
    return p;
}
static std::vector<Beast> beastPoses(Kind k) {
    std::vector<Beast> f;
    for (int i = 0; i < 6; i++) f.push_back(beastIdle(k, i / 6.f));
    const Beast rest = f[0];
    Beast coil = rest, bite = rest, land, hurt = rest, howl = rest, side = rest, drop = rest, guard = rest;
    if (k == SPIDER) {
        coil.x = -7; coil.body = -20; coil.lift = 3; coil.jaw = 34;
        bite.x = 17; bite.body = 12; bite.lift = 3; bite.jaw = 10; bite.leg[0] = -10;
        land = bite; land.x = 13; land.body = 5; land.lift = -3; land.jaw = 0;
        hurt.x = -9; hurt.body = -13; hurt.lift = -3; hurt.jaw = 16; for (int i = 0; i < 4; i++) hurt.leg[i] = i * 5.f;
        howl.body = -24; howl.lift = 5; howl.jaw = 42;
        drop.body = -30; drop.lift = 8; drop.fold = 25; drop.jaw = 30;
        side.roll = 180; side.fold = 62; side.lift = 0; side.body = 0;
        guard.lift = -6; guard.fold = 26; guard.body = 6;
    } else {
        coil.x = -9; coil.fold = 30; coil.body = 7; coil.neck = 6; coil.head = -4; coil.jaw = 14; coil.tail = -8;
        bite.x = 15; bite.lift = 9; bite.body = -9; bite.fold = 4; bite.neck = 20; bite.head = 4; bite.jaw = 44; bite.leg[0] = 52; bite.leg[1] = 40; bite.leg[2] = -42; bite.leg[3] = -34; bite.tail = 10;
        land = rest; land.x = 13; land.body = 10; land.fold = 16; land.neck = 10; land.head = 16; land.jaw = 6; land.leg[0] = 24; land.leg[1] = 14; land.leg[2] = -16; land.leg[3] = -8; land.tail = 14;
        hurt.x = -8; hurt.body = -10; hurt.neck = 52; hurt.head = -22; hurt.jaw = 26; hurt.fold = 16; hurt.tail = -52; hurt.leg[0] = 22; hurt.leg[1] = 10;
        howl.body = -9; howl.neck = 66; howl.head = -56; howl.jaw = 24; howl.fold = 7; howl.tail = -4;
        drop.fold = 42; drop.body = 9; drop.neck = 2; drop.head = 24; drop.jaw = 12; drop.tail = -56;
        side.roll = 82; side.fold = 14; side.neck = 4; side.head = 4; side.jaw = 18; side.tail = -14; side.leg[0] = 26; side.leg[1] = 10; side.leg[2] = -20; side.leg[3] = -6; side.x = -4;
        guard = coil; guard.x = 0;
    }
    f.push_back(mixBeast(rest, coil, .55f)); f.push_back(coil); f.push_back(mixBeast(coil, bite, .6f)); f.push_back(bite); f.push_back(land);
    f.push_back(mixBeast(land, rest, .45f)); f.push_back(mixBeast(land, rest, .82f));
    f.push_back(hurt); f.push_back(mixBeast(hurt, rest, .6f));
    f.push_back(mixBeast(rest, howl, .5f)); f.push_back(howl); f.push_back(mixBeast(rest, howl, .9f));
    Beast fall = mixBeast(drop, side, .5f);
    if (k == SPIDER) { fall = side; fall.roll = 100; fall.lift = 12; }
    Beast bounce = side; bounce.lift = 3; bounce.jaw += 8;
    f.push_back(hurt); f.push_back(drop); f.push_back(fall); f.push_back(bounce); f.push_back(side);
    f.push_back(guard);
    return f;
}

static float sizeOf(Kind k) { return k == KING ? 1.17f : k == SOLDIER ? 1.05f : k == GOBLIN ? .92f : k == TOM ? .7f : k == ELDA ? .9f : k == GREAT_WOLF ? 1.85f : k == WOLF ? 1.2f : k == SPIDER ? 1.5f : 1; }

static bool beastSheet(const std::string& dir, const std::string& name, Kind k, bool small) {
    std::vector<Beast> f = beastPoses(k);
    if (small) { f.resize(6); for (int i = 0; i < 8; i++) f.push_back(beastWalk(k, i / 8.f)); }
    const Cell& cell = small ? SMALL : BIG;
    const int cols = small ? 7 : 6;
    Sheet out(cell.w * cols, cell.h * int((f.size() + cols - 1) / cols));
    for (size_t i = 0; i < f.size(); i++) { Model m; beast(m, k, f[i]); raster(out, int(i % cols) * cell.w, int(i / cols) * cell.h, m, cell, sizeOf(k), k); }
    return write(dir, name, out);
}

// Hoja grande: 6 columnas. idle 0-5, ataque 6-12, herido 13-14, esquivar 15-17, muerte 18-22, guardia 23.
static bool bigSheet(const std::string& dir, const std::string& name, Kind k, int tier) {
    float size = sizeOf(k);
    std::vector<Pose> f;
    for (int i = 0; i < 6; i++) f.push_back(idle(i / 6.f));
    auto atk = attackPoses();
    if (k == SHOPKEEPER) for (auto& p : f) { p.lt = 5; p.ls = 0; p.rt = -3; p.rs = -4; p.ru = 34; p.rf = 78; p.lu = 30; p.lf = 74; p.ra = 24; p.la = 24; p.lean = 5; }
    else {
        f.insert(f.end(), atk.begin(), atk.end());
        Pose h = idle(0); h.lean = -20; h.head = -14; h.twist = 12; h.ru = 40; h.rf = 95; h.ra = 34; h.lu = 55; h.lf = 105; h.la = 38; h.w = 112; h.cape = -8; h.lt = 34; h.ls = 16; h.rt = -8; h.rs = -36;
        f.push_back(h); f.push_back(mixPose(h, idle(0), .4f));
        Pose d = idle(0); d.lean = -24; d.crouch = 0; d.lt = 58; d.ls = -28; d.rt = 14; d.rs = -66; d.twist = 26; d.ru = -14; d.rf = 60; d.w = 138; d.lu = 58; d.lf = 98; d.cape = 15; d.head = 10;
        f.push_back(mixPose(idle(0), d, .5f)); f.push_back(d); f.push_back(mixPose(idle(0), d, .45f));
        Pose s = h; s.lean = -26; s.w = 190; s.ru = 70; s.rf = 120;
        Pose kn = idle(0); kn.lt = 74; kn.ls = -30; kn.rt = -4; kn.rs = -86; kn.lean = 24; kn.head = 24; kn.ru = 22; kn.rf = 34; kn.w = 66; kn.lu = 14; kn.lf = 24; kn.cape = -2;
        Pose lie; lie.lt = 10; lie.ls = -8; lie.rt = -4; lie.rs = -6; lie.lean = -3; lie.ru = 18; lie.rf = 12; lie.ra = 34; lie.la = 38; lie.lu = -6; lie.lf = 4; lie.w = 22; lie.wz = 30; lie.root = -88; lie.x = 38; lie.lift = 0; lie.cape = -6; lie.head = -4;
        Pose fall = mixPose(kn, lie, .5f); fall.root = -46; fall.x = 20; fall.lift = 0;
        Pose bounce = lie; bounce.root = -80; bounce.lift = 5; bounce.ru = 40; bounce.lu = 20;
        f.push_back(s); f.push_back(kn); f.push_back(fall); f.push_back(bounce); f.push_back(lie);
        Pose g = idle(0); g.lean = -4; g.crouch = 0; g.lt = 40; g.ls = -6; g.rt = -26; g.rs = -46; g.ru = 62; g.rf = 118; g.ra = -14; g.w = 196; g.wz = -16; g.lu = 58; g.lf = 128; g.la = -6; g.twist = -16; g.head = 8; g.cape = 9;
        f.push_back(g);
    }
    int rows = (int(f.size()) + 5) / 6;
    Sheet out(BIG.w * 6, BIG.h * rows);
    for (size_t i = 0; i < f.size(); i++) {
        Model m; build(m, k, tier, f[i]);
        int ox = int(i % 6) * BIG.w, oy = int(i / 6) * BIG.h;
        raster(out, ox, oy, m, BIG, size, k);
        if (k != SHOPKEEPER && (i == 8 || i == 9)) trail(out, ox, oy, BIG, size, k, tier, i == 8 ? atk[1] : atk[2], i == 8 ? atk[2] : atk[3], i == 8 ? .25f : 0);
    }
    return write(dir, name, out);
}
// Hoja chica: 7 columnas. idle 0-5, caminar 6-13.
static bool smallSheet(const std::string& dir, const std::string& name, Kind k, int tier) {
    float size = sizeOf(k);
    Sheet out(SMALL.w * 7, SMALL.h * 2);
    for (int i = 0; i < 14; i++) { Model m; build(m, k, tier, i < 6 ? idle(i / 6.f) : walk((i - 6) / 8.f)); raster(out, i % 7 * SMALL.w, i / 7 * SMALL.h, m, SMALL, size, k); }
    return write(dir, name, out);
}

// ------------------------------------------------------------ vecinos, cofres y objetos
static Pose folkPose(Kind k, float t) {
    Pose p = idle(t);
    float c = std::sin(t * 6.2832f - .9f);
    p.lt = 6; p.ls = 0; p.rt = -5; p.rs = -6; p.la = 14; p.ra = 14;
    if (k == ELDA) { p.lean = 13 + c; p.head = -4 + c * 2; p.ru = 26 + c * 2; p.rf = 76 + c * 2; p.lu = 22; p.lf = 92; }
    if (k == TOM) { p.lean = -2; p.head = -8 + c * 5; p.ru = -10 + c * 9; p.rf = 24 + c * 12; p.lu = -10 - c * 9; p.lf = 24 - c * 12; p.crouch = c * .9f + .6f; }
    if (k == BRAM) { p.lean = 7; p.ru = 12; p.rf = 62 + c * 1.5f; p.ra = 22; p.lu = -6; p.lf = 14 + c * 2; p.rt = 4; p.rs = -26; p.lt = 2; p.ls = -2; }
    return p;
}
static bool folkSheet(const std::string& dir, const std::string& name, Kind k) {
    Sheet out(SMALL.w * 6, SMALL.h);
    for (int i = 0; i < 6; i++) { Model m; build(m, k, 0, folkPose(k, i / 6.f)); raster(out, i * SMALL.w, 0, m, SMALL, sizeOf(k), k); }
    return write(dir, name, out);
}
static bool portraits(const std::string& dir) {  // 48x48: Elda, Tom, Bram, tendero
    Sheet out(48 * 4, 48);
    const Kind who[4] = {ELDA, TOM, BRAM, SHOPKEEPER};
    for (int i = 0; i < 4; i++) {
        Model m; Pose p = folkPose(who[i], .25f);
        if (i == 0) { p.lean = 6; p.head = 0; }
        if (i == 1) p.head = -4;
        p.x = -4;
        build(m, who[i], 0, p);
        raster(out, i * 48, 0, m, {48, 48, 24, 24 + int(70 / .62f), .62f}, 1, who[i]);
    }
    return savePng(dir + "/portraits.png", out.c);
}
// Objetos del mundo, 48x40 apoyados en (24,35): cofre, cofre abierto, caja fuerte, caja abierta, hongo dorado, caballito.
static bool props(const std::string& dir) {
    const Cell cell{48, 40, 24, 35, 1.7f};
    Sheet out(cell.w * 6, cell.h);
    for (int i = 0; i < 6; i++) {
        Model m; Frame o;
        if (i < 4) {
            const bool open = i % 2, strong = i >= 2;
            const Mat body = strong ? DSTEEL : WOOD, band = strong ? GOLD : DSTEEL;
            m.box(o.at({0, 8.5f, 0}), {10, 8.5f, 16}, 1, body, 0, strong ? PLAIN : BANDS);
            for (int s = -1; s <= 1; s += 2) { m.next(); m.box(o.at({0, 8.5f, 11.f * s}), {10.8f, 8.8f, 1.7f}, .5f, band); }
            m.next();
            if (!open) {
                if (strong) m.box(o.at({0, 19, 0}), {10.6f, 2.6f, 16.6f}, 1, body); else m.cone({0, 16, -12}, {0, 16, 12}, 9.6f, 9.6f, body);
                for (int s = -1; s <= 1; s += 2) { m.next(); if (strong) m.box(o.at({0, 19, 11.f * s}), {11.2f, 3, 1.7f}, .5f, band); else m.cone({0, 16.2f, 10.2f * s}, {0, 16.2f, 12.6f * s}, 10.2f, 10.2f, band); }
                m.next(); m.box(o.at({11.4f, 15, 0}), {1.2f, 3.4f, 2.8f}, .6f, strong ? RED : GOLD);
            } else {
                Frame lid = o.at({-11, 18, 0}).pitch(-68);
                m.box(lid.at({9, 1, 0}), {10, 2.6f, 16}, 1.4f, body);
                for (int s = -1; s <= 1; s += 2) { m.next(); m.box(lid.at({9, 1, 11.f * s}), {10.4f, 3.2f, 1.7f}, .5f, band); }
                m.next(); m.box(o.at({0, 16.6f, 0}), {8, .9f, 14}, .4f, DARK);
            }
        } else if (i == 4) {
            m.cone({0, 0, 0}, {.8f, 9, 0}, 2.6f, 1.9f, BONE); m.next(); m.cup(o.at({.8f, 7.6f, 0}), {8.6f, 7.4f, 8.6f}, 0, GLOW);
            m.next(); m.cone({6, 0, 5}, {6.4f, 5, 5.4f}, 1.7f, 1.3f, BONE); m.next(); m.cup(o.at({6.4f, 4, 5.4f}), {5, 4.4f, 5}, 0, GLOW);
        } else {
            for (int a = -1; a <= 1; a += 2) for (int s = -1; s <= 1; s += 2) m.cone({5.5f * a, 11, 2.6f * s}, {7.5f * a, 3, 3.4f * s}, 1.8f, 1.5f, WOOD);
            m.next(); m.cone({-7, 12, 0}, {6, 12, 0}, 4, 4, WOOD); m.cone({6, 13, 0}, {10.5f, 21, 0}, 3.4f, 2.6f, WOOD, 2); m.cone({10.5f, 21, 0}, {15, 18.6f, 0}, 2.8f, 2, WOOD, 1.5f);
            m.next(); m.cone({5, 18, 0}, {8.6f, 25, 0}, 1.8f, 1.4f, PLUME); m.next(); m.cone({-10, 13, 0}, {-13.5f, 7, 0}, 1.8f, .8f, PLUME); m.next(); m.box(o.at({-.6f, 15.4f, 0}), {3.6f, 1.6f, 4.2f}, .8f, RED);
            for (int s = -1; s <= 1; s += 2) { m.next(); m.cone({-11, 3, 3.8f * s}, {0, 1.2f, 3.8f * s}, 1.2f, 1.2f, MUSTARD); m.cone({0, 1.2f, 3.8f * s}, {12, 3.4f, 3.8f * s}, 1.2f, 1.2f, MUSTARD); }
        }
        raster(out, i * cell.w, 0, m, cell, 1, HERO);
    }
    return write(dir, "props", out);
}
static bool relics(const std::string& dir) {  // iconos de 32x32, en el orden de RELIC_INFO
    Sheet out(32 * 5, 32);
    Frame v; v.x = toModel({1, 0, 0}); v.z = toModel({0, 0, 1});
    Frame side = v; side.x = toModel({.2f, 0, .98f}); side.z = toModel({.98f, 0, -.2f});  // de frente al jugador
    for (int i = 0; i < 5; i++) {
        Model m;
        auto P = [&](float x, float y, float z = 0) { return v.out({x, y, z}); };
        if (i == 0) {
            for (int k = -2; k <= 2; k++) { m.next(); m.cone(P(k * .6f, -12), P(k * 3.2f, 6), 1, .8f, LEAF); m.ell(v.at({k * 3.6f, 8.f - std::abs(k), float(k & 1)}).pitch(k * 12.f), {2.7f, 5, 1.6f}, LEAF, 1); }
            m.next(); m.ring(v.at({0, -4, 0}), 3, 3, 1.3f, RED);
        } else if (i == 1) {
            m.ell(v, {11, 11, 2.4f}, GOLD); m.next(); Frame f = v; f.y = v.z; f.z = v.y * -1; m.ring(f, 10.2f, 10.2f, 1.3f, GOLD);
            m.next(); m.box(v.at({0, 0, 2}), {1.3f, 5.6f, 1.2f}, .4f, RUST); m.box(v.at({0, 1.6f, 2}), {4.2f, 1.3f, 1.2f}, .4f, RUST);
        } else if (i == 2) m.add({SHIELD, side.at({0, 2, 0}), {10, 14, 0}, {}, 0, 0, STEEL, 0, 0, CROSS, {}, 0});
        else if (i == 3) {
            m.add({CAPE, side.at({0, 10, 0}), {1, -10, 0}, {2, -22, 0}, 6, 11, TEAL, 0, 0, HEM, {}, 0});
            m.next(); m.ring(v.at({0, 10.5f, 0}).pitch(0), 5, 4, 1.9f, TEAL, 1.2f); m.next(); m.ell(v.at({0, 9.5f, 5}), {2.2f, 2.2f, 1.6f}, GOLD);
        } else {
            Frame f = v; f.y = v.z; f.z = v.y * -1; m.ring(f.at({-3, 0, -7}), 6, 6, .8f, LEATHER);
            m.next(); m.cone(P(-4, 5, 2), P(-1, -3, 2), 4.4f, 3.4f, BONE); m.cone(P(-1, -3, 2), P(6, -12, 2), 3.4f, .4f, BONE, 2); m.next(); m.cone(P(-5, 7, 2), P(-3.6f, 3.6f, 2), 4.4f, 5, GOLD);
        }
        raster(out, i * 32, 0, m, {32, 32, 16, 16, 1}, 1, SOLDIER);
    }
    return savePng(dir + "/relics.png", out.c);
}

bool makeActors(const std::string& dir, const std::string& only) {
    CreateDirectoryA((dir + "/maps").c_str(), nullptr);
    struct Job { const char* name; Kind k; int tier; };
    static const Job jobs[] = {{"hero_rod", HERO, 0}, {"hero_dagger", HERO, 1}, {"hero_axe", HERO, 2}, {"hero_sword", HERO, 3}, {"skeleton", SKELETON, 0}, {"soldier", SOLDIER, 0},
        {"king", KING, 0}, {"shopkeeper", SHOPKEEPER, 0}, {"goblin", GOBLIN, 0}, {"spider", SPIDER, 0}, {"wolf", WOLF, 0}, {"great_wolf", GREAT_WOLF, 0}};
    std::vector<std::future<bool>> all;
    if (only.empty() || only == "vecinos") {
        const std::pair<const char*, Kind> folk[] = {{"elda", ELDA}, {"tom", TOM}, {"bram", BRAM}};
        for (auto& [n, k] : folk) all.push_back(std::async(std::launch::async, folkSheet, dir, std::string(n), k));
        for (auto f : {portraits, props, relics}) all.push_back(std::async(std::launch::async, f, dir));
    }
    for (auto& j : jobs) {
        std::string n = j.name;
        if (!only.empty() && only != n) continue;
        if (j.k >= SPIDER) { for (bool small : {false, true}) all.push_back(std::async(std::launch::async, beastSheet, dir, n + (small ? "_small" : ""), j.k, small)); continue; }
        all.push_back(std::async(std::launch::async, bigSheet, dir, n, j.k, j.tier));
        if (j.k != SHOPKEEPER && j.k != KING) all.push_back(std::async(std::launch::async, smallSheet, dir, n + "_small", j.k, j.tier));
    }
    bool ok = true;
    for (auto& f : all) ok &= f.get();
    return ok;
}

Image weaponIcon(int w) {
    Model m;
    V d = unit(toModel({1, 1, 0}));
    float L = weaponReach(w), back = w == 0 ? 18 : w == 2 ? 13 : 10, s = 36.f / (L + back);
    weapon(m, w, d * (-(L - back) / 2), d, toModel({0, 0, 1}));
    Sheet out(32, 32);
    raster(out, 0, 0, m, {32, 32, 16, 16, 1}, s, HERO);
    return out.c;
}
