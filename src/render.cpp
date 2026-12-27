#include "render.h"
#include "noise.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

static constexpr int W = Canvas::W;

static Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static Vec operator*(Vec a, Vec b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec unit(Vec a) { return a * (1 / std::sqrt(dot(a, a) + 1e-6f)); }
static Vec mix(Vec a, Vec b, float t) { return a + (b - a) * t; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float pow5(float v) { float s = v * v; return s * s * v; }

// Reparte filas entre pocos hilos que quedan esperando entre cuadros. Cada fila es independiente.
namespace {
class Rows {
public:
    Rows() {
        int n = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 4) - 1;
        for (int i = 0; i < n; i++) threads.emplace_back([this] { loop(); });
    }
    ~Rows() {
        { std::lock_guard l(m); stop = true; }
        wake.notify_all();
        for (auto& t : threads) t.join();
    }
    void run(int from, int to, const std::function<void(int)>& f) {
        { std::lock_guard l(m); job = &f; next = from; end = to; busy = int(threads.size()); round++; }
        wake.notify_all();
        work();
        std::unique_lock l(m);
        done.wait(l, [&] { return busy == 0; });
    }
private:
    void work() { for (int y; (y = next.fetch_add(4)) < end;) for (int i = y; i < std::min(y + 4, end); i++) (*job)(i); }
    void loop() {
        unsigned seen = 0;
        for (;;) {
            { std::unique_lock l(m); wake.wait(l, [&] { return stop || round != seen; }); if (stop) return; seen = round; }
            work();
            { std::lock_guard l(m); busy--; }
            done.notify_one();
        }
    }
    std::vector<std::thread> threads;
    std::mutex m;
    std::condition_variable wake, done;
    const std::function<void(int)>* job = nullptr;
    std::atomic<int> next{0};
    int end = 0, busy = 0;
    unsigned round = 0;
    bool stop = false;
};
}

// ------------------------------------------------------------ texturas
static std::vector<uint8_t> blurAlpha(const std::vector<uint8_t>& a, int w, int h, int r) {
    std::vector<uint8_t> t(a.size()), o(a.size());
    int n = 2 * r + 1;
    for (int y = 0; y < h; y++) {
        int s = 0;
        for (int i = -r; i <= r; i++) s += a[y * w + std::clamp(i, 0, w - 1)];
        for (int x = 0; x < w; x++) { t[y * w + x] = uint8_t(s / n); s += a[y * w + std::min(w - 1, x + r + 1)] - a[y * w + std::max(0, x - r)]; }
    }
    for (int x = 0; x < w; x++) {
        int s = 0;
        for (int i = -r; i <= r; i++) s += t[std::clamp(i, 0, h - 1) * w + x];
        for (int y = 0; y < h; y++) { o[y * w + x] = uint8_t(s / n); s += t[std::min(h - 1, y + r + 1) * w + x] - t[std::max(0, y - r) * w + x]; }
    }
    return o;
}

bool Texture::load(const std::string& dir, const std::string& name, bool silhouette) {
    Image c, n, m, l;
    std::string p = dir + "/maps/" + name;
    if (!loadPng(dir + "/" + name + ".png", c) || !loadPng(p + "_n.png", n) || !loadPng(p + "_m.png", m) || !loadPng(p + "_l.png", l)) return false;
    if (n.px.size() != c.px.size() || m.px.size() != c.px.size() || l.px.size() != c.px.size()) return false;
    w = c.w; h = c.h;
    px.resize(c.px.size());
    std::vector<uint8_t> alpha(px.size());
    for (size_t i = 0; i < px.size(); i++) {
        Texel& t = px[i];
        t.color = c.px[i];
        alpha[i] = uint8_t(t.color >> 24);
        float x = (n.px[i] >> 16 & 255) / 127.5f - 1, y = (n.px[i] >> 8 & 255) / 127.5f - 1;
        t.nx = int8_t(x * 127); t.ny = int8_t(y * 127); t.nz = int8_t(std::sqrt(std::max(0.f, 1 - x * x - y * y)) * 127);
        t.height = uint8_t(n.px[i]);
        t.rough = uint8_t(m.px[i] >> 16); t.ao = uint8_t(m.px[i] >> 8); t.sss = uint8_t(m.px[i]);
        t.emis = uint8_t(l.px[i] >> 16); t.metal = uint8_t(l.px[i] >> 8); t.sun = uint8_t(l.px[i]);
    }
    if (silhouette) { softNear = blurAlpha(alpha, w, h, 1); softFar = blurAlpha(blurAlpha(alpha, w, h, 5), w, h, 4); }
    return true;
}

// Piso procedural en perspectiva: cada fila es una franja del plano, con altura, normal, rugosidad y charcos.
void Floor::bake(Ground g, int world, float zoom) {
    w = world + W * 2;
    px.assign(size_t(w) * Renderer::ROWS, {});
    struct S { float h; Vec c; float rough; };
    auto stones = [](float u, float v, float bw, float bh, int seed, float& cell) {
        int row = int(std::floor(v / bh));
        float uu = u + hash2(row, 1, seed) * bw, a = uu / bw - std::floor(uu / bw), b = v / bh - row;
        cell = hash2(int(std::floor(uu / bw)), row, seed + 3);
        float ex = std::min(a, 1 - a) * bw, ey = std::min(b, 1 - b) * bh;
        float d = std::min(ex, ey);
        return smooth(.3f, 3.2f, d);
    };
    auto sample = [&](float u, float v) -> S {
        S s{};
        float cell = 0, n = fbm(u * .13f, v * .13f, 4, 50), fine = fbm(u * .7f, v * .7f, 2, 51);
        if (g == Ground::Cobble) {
            float k = stones(u, v, 17, 13, 7, cell), puddle = smooth(.53f, .60f, fbm(u * .012f + 9, v * .022f, 3, 60));
            s.h = (k * (2.2f + cell * 1.1f) + n * 1.6f + fine * .7f) * (1 - puddle);
            s.c = mix({.075f, .05f, .10f}, mix({.17f, .125f, .21f}, {.25f, .185f, .27f}, cell), k) * (.7f + n * .6f);
            float moss = smooth(.55f, .7f, fbm(u * .03f, v * .05f, 3, 70)) * (1 - k * .6f);
            s.c = mix(s.c, {.05f, .11f, .07f}, moss * .8f);
            s.c = s.c * (1 - puddle * .72f);
            s.rough = std::max(.07f, .78f - fine * .2f - puddle * .72f);
        } else if (g == Ground::Dungeon) {
            float k = stones(u, v, 34, 22, 17, cell), wet = smooth(.50f, .60f, fbm(u * .014f, v * .02f + 40, 3, 61));
            s.h = (k * (2.f + cell) + n * 2.2f + fine * .8f) * (1 - wet * .93f);
            s.c = mix({.03f, .03f, .045f}, mix({.085f, .085f, .13f}, {.13f, .13f, .18f}, cell), k) * (.65f + n * .7f);
            s.c = s.c * (1 - wet * .6f);
            s.rough = std::max(.08f, .62f - fine * .15f - wet * .52f);
        } else if (g == Ground::Marble) {
            const float T = 30;
            int a = int(std::floor(u / T)), b = int(std::floor(v / T));
            float fu = u / T - a, fv = v / T - b, d = std::min({fu, 1 - fu, fv, 1 - fv}) * T;
            float warp = fbm(u * .05f, v * .05f, 4, 80), vein = std::fabs(std::sin((u * .06f + v * .09f + warp * 7)));
            vein = smooth(.12f, 0, vein);
            bool dark = (a + b) & 1;
            s.c = mix(dark ? Vec{.035f, .022f, .06f} : Vec{.26f, .20f, .34f}, dark ? Vec{.16f, .11f, .24f} : Vec{.10f, .06f, .16f}, vein * .7f);
            s.h = smooth(0, 1.2f, d) * .8f + warp * .25f;
            s.rough = .11f + vein * .1f + (1 - smooth(0, 1.2f, d)) * .5f;
            float t = v / 78;                                     // alfombra
            if (t > .08f && t < .80f) {
                float e = std::min(t - .08f, .80f - t) * 78;
                float weave = noise2(u * 1.3f, v * 1.3f, 90);
                bool gold = e > 2.5f && e < 6;
                float dia = std::fabs(std::fmod(u + 4000, 36.f) - 18) + std::fabs(v - .44f * 78) * .8f;
                bool motif = dia < 9 && dia > 5;
                s.c = gold || motif ? Vec{.62f, .36f, .08f} : Vec{.40f, .028f, .045f};
                s.c = s.c * (.72f + weave * .5f);
                s.h = 2.6f * smooth(0, 2.5f, e) + weave * .9f;
                s.rough = gold || motif ? .5f : .95f;
            }
        } else if (g == Ground::Forest) {  // tierra pisada, pasto a los costados, hojas caidas y charcos
            float path = smooth(.30f, .52f, 1 - std::fabs(v / 78 - .52f) + (fbm(u * .02f, v * .03f, 3, 33) - .5f) * .7f), puddle = smooth(.60f, .66f, fbm(u * .011f + 30, v * .024f, 3, 62)) * path;
            float blade = noise2(u * 1.1f, v * .45f, 35), pebble = smooth(.72f, .80f, noise2(u * .33f, v * .33f, 36));
            s.h = (n * 2.6f + fine * .9f + pebble * 1.6f + (1 - path) * blade * 2.6f) * (1 - puddle);
            s.c = mix(mix({.028f, .06f, .035f}, {.075f, .13f, .055f}, blade), mix({.075f, .045f, .045f}, {.17f, .11f, .09f}, n), path) * (.65f + fine * .6f);
            if (pebble > .5f) s.c = mix(s.c, {.17f, .15f, .19f}, path * .7f);
            float leaf = hash2(int(std::floor(u / 5 + n * 3)), int(std::floor(v / 3.2f + n * 3)), 37);
            if (leaf > .93f) { s.c = leaf > .975f ? Vec{.34f, .13f, .035f} : Vec{.24f, .085f, .04f}; s.h += .8f; }
            s.c = s.c * (1 - puddle * .7f);
            s.rough = std::max(.07f, .86f - fine * .15f - puddle * .78f);
        } else {
            int row = int(std::floor(v / 17));
            float fv = v / 17 - row, d = std::min(fv, 1 - fv) * 17, L = 130, off = hash2(row, 4, 2) * L;
            int plank = int(std::floor((u + off) / L));
            float e = (u + off) / L - plank; d = std::min(d, std::min(e, 1 - e) * L);
            float tone = hash2(plank, row, 6), grain = fbm(u * .035f, v * .8f + plank * 9, 4, 91);
            s.c = mix({.10f, .042f, .018f}, {.27f, .125f, .05f}, clamp01(grain * .9f + tone * .35f)) * (.35f + .65f * smooth(0, 1.6f, d));
            s.h = smooth(0, 1.8f, d) * 1.8f + grain * 1.5f;
            s.rough = .30f + grain * .28f;
        }
        return s;
    };
    for (int r = 0; r < Renderer::ROWS; r++) {
        float k = 1 + (r - 12) * .006f, v = 330 * (1 / .928f - 1 / k);
        for (int x = 0; x < w; x++) {
            float u = float(x - W) / zoom, w0 = v / zoom, e = 1 / zoom;
            S s = sample(u, w0), su = sample(u + e, w0), sv = sample(u, w0 + 1.2f * e);
            s.h *= zoom; su.h *= zoom; sv.h *= zoom;
            Vec n = unit({-(su.h - s.h) * .55f, 1, -(sv.h - s.h) * .46f});
            Texel& t = px[size_t(r) * w + x];
            auto b = [](float f) { return u32(std::sqrt(clamp01(f)) * 255); };
            t.color = 0xFF000000 | b(s.c.x) << 16 | b(s.c.y) << 8 | b(s.c.z);
            t.nx = int8_t(n.x * 127); t.ny = int8_t(n.y * 127); t.nz = int8_t(n.z * 127);
            t.rough = uint8_t(clamp01(s.rough) * 255);
            t.ao = uint8_t(clamp01(.55f + s.h / zoom * .16f + (s.rough < .2f ? .4f : 0)) * 255);
        }
    }
}

// ------------------------------------------------------------ iluminacion
Renderer::Renderer() : wallLit(size_t(W) * BASE), out(size_t(W) * Canvas::H), shadow(size_t(W) * ROWS), noiseTex(256 * 256) {
    for (int i = 0; i < 256; i++) linear[i] = (i / 255.f) * (i / 255.f);
    // Ruido fbm que se repite sin costuras cada 256 pixeles.
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        float u = x / 32.f, v = y / 32.f, a = x / 256.f, b = y / 256.f;
        float n = (fbm(u, v, 4, 3) * (1 - a) + fbm(u - 8, v, 4, 3) * a) * (1 - b) + (fbm(u, v - 8, 4, 3) * (1 - a) + fbm(u - 8, v - 8, 4, 3) * a) * b;
        noiseTex[y * 256 + x] = uint8_t(clamp01((n - .5f) * 1.7f + .5f) * 255);
    }
}
const char* Renderer::viewName(int v) {
    static const char* names[VIEWS] = {"Final image", "Normal map", "Roughness map", "Ambient occlusion", "Shadows", "Subsurface scattering"};
    return names[v];
}
float Renderer::cloud(float x, float y) const {
    int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - i, v = y - j;
    auto t = [&](int a, int b) { return noiseTex[(b & 255) * 256 + (a & 255)] / 255.f; };
    float p = t(i, j), q = t(i, j + 1);
    p += (t(i + 1, j) - p) * u; q += (t(i + 1, j + 1) - q) * u;
    return p + (q - p) * v;
}

Vec Renderer::shade(const Texel& t, Vec n, Vec pos, Vec eye, float sunLight, float ambientScale, bool rim, const Mood& m) const {
    Vec alb{linear[t.color >> 16 & 255], linear[t.color >> 8 & 255], linear[t.color & 255]};
    float emis = t.emis / 255.f;
    float rough = t.rough / 255.f, ao = t.ao / 255.f * ambientScale, sss = t.sss / 255.f, metal = t.metal / 255.f;
    float a2 = rough * rough; a2 = std::max(.006f, a2 * a2);
    Vec f0 = mix({.04f, .04f, .04f}, alb * 1.3f, metal), body = alb * (1 - metal * .45f);
    float nv = std::max(.05f, dot(n, eye));
    float thin = 1 - clamp01((t.height / 4.f - 16) / 11);  // partes finas dejan pasar mas luz

    Vec c = body * mix(m.groundAmbient, m.skyAmbient, n.y * .5f + .5f) * ao;
    c = c + f0 * m.skyAmbient * (metal * ao * (.4f + .6f * n.y * n.y) * 1.4f);

    auto light = [&](Vec l, Vec col, float vis) {
        float nl = dot(n, l), wrap = sss * .45f;
        float diff = std::max(0.f, (nl + wrap) / ((1 + wrap) * (1 + wrap)));
        c = c + body * col * (diff * vis);
        if (sss > 0) {
            // Dispersion subsuperficial: la luz entra, se tine de rojo en el borde de la sombra y atraviesa lo fino.
            float band = clamp01(1 - std::fabs(nl + .08f) * 2.4f);
            Vec tint = alb.y > alb.x ? Vec{.7f, 1.f, .25f} : Vec{1.f, .32f, .16f};
            c = c + (alb * tint + tint * .03f) * col * (sss * vis * (band * .30f + clamp01(-nl + .25f) * thin * .5f));
        }
        if (nl > 0) {
            Vec h = unit(l + eye);
            float nh = std::max(0.f, dot(n, h)), d = nh * nh * (a2 - 1) + 1;
            float spec = std::min(14.f, a2 / (3.14f * d * d)) * .25f / (nv * .7f + .3f);
            float fr = pow5(1 - std::max(0.f, dot(h, eye)));
            c = c + (f0 + (Vec{1, 1, 1} - f0) * fr) * col * (spec * nl * vis);
        }
    };
    if (sunLight > .01f) light(m.sunDir, m.sunColor, sunLight * (t.sun / 255.f));
    for (size_t i = 0; i < m.torches.size(); i++) {
        const Torch& p = m.torches[i];
        Vec d{p.x - pos.x, (BASE - p.y) - pos.y, 30 - pos.z};
        float q = dot(d, d) / (p.radius * p.radius);
        if (q >= 1) continue;
        light(unit(d), p.color, (1 - q) * (1 - q) * p.power * flicker[i] * (.45f + .55f * ao));
    }
    if (rim) {  // borde de Fresnel: brilla lo que se ve de canto, del lado de la luz
        float g = 1 - clamp01(n.z), f = pow5(g) * .6f + .75f * g * g;
        float side = clamp01(n.x * (m.sunDir.x < 0 ? -.8f : .8f) + n.y * .6f + .15f);
        c = c + m.rimColor * (f * side * (1.1f - rough * .5f) * (.35f + .65f * sunLight));
    }
    return mix(c, alb * 1.55f, emis);
}

void Renderer::drawTorches(const Mood& m, int time) {
    for (size_t i = 0; i < m.torches.size(); i++) {
        const Torch& p = m.torches[i];
        if (!p.flame) continue;
        int cx = int(p.x), cy = int(p.y);
        for (int y = std::max(0, cy - 34); y < std::min(BASE, cy + 26); y++) for (int x = std::max(0, cx - 30); x <= std::min(W - 1, cx + 30); x++) {
            float dx = float(x - cx), dy = float(y - (cy - 5)), r = std::sqrt(dx * dx + dy * dy) / 30;
            Vec& c = wallLit[size_t(y) * W + x];
            if (r < 1) c = c + p.color * ((1 - r) * (1 - r) * .16f * flicker[i]);
            float up = float(cy - y) / 15;
            if (up < -.1f || up > 1.15f) continue;
            float n = cloud(x * 7.f + i * 71, y * 5.f + time * 6.f) - .5f;       // ruido que sube
            float width = 3.9f * (1 - up * .8f) * (up < .15f ? .75f : 1), sway = n * up * 9;
            float v = 1 - std::fabs(dx + sway) / width - up * .55f + n * .5f;
            if (v > 0) c = mix(c, v > .5f ? Vec{2.6f, 2.2f, 1.1f} : v > .24f ? Vec{2.1f, 1.05f, .2f} : Vec{1.4f, .32f, .06f}, clamp01(v * 6));
        }
    }
}

void Renderer::render(Canvas& c, const Mood& m, const std::vector<std::pair<const Image*, int>>& behind, const Texture& wall,
                      const Floor& floor, float camX, const std::vector<Actor>& actors, int time, int bottom) {
    const int cam = int(camX), DY = 196 - BASE;  // los dibujos tienen la linea del piso en la fila 196
    const Vec front{0, 0, 1};
    static Rows pool;
    flicker.resize(m.torches.size());
    for (size_t i = 0; i < flicker.size(); i++) flicker[i] = m.torches[i].flame ? .78f + .44f * cloud(time * 3.1f + i * 90, i * 37.f) : 1;

    // --- pared y cielo
    pool.run(0, BASE, [&](int y) {
        float crease = 1 - .45f * std::exp(-(BASE - y) / 7.f);   // oclusion en la union con el piso
        for (int x = 0; x < W; x++) {
            Vec& o = wallLit[size_t(y) * W + x];
            const Texel* t = wall.at(x + cam, y + DY);
            u32 a = t ? t->color >> 24 : 0;
            if (a < 255) {
                for (auto& [img, off] : behind) {
                    u32 p = img->get(x + off, y + DY);
                    if (p >> 24) o = Vec{linear[p >> 16 & 255], linear[p >> 8 & 255], linear[p & 255]} * 1.12f;
                }
                if (!a) continue;
            }
            Vec n{t->nx / 127.f, t->ny / 127.f, t->nz / 127.f};
            o = shade(*t, n, {float(x), float(BASE - y), t->height / 4.f - 16}, front, 1, crease, m.outdoors && t->sss > 120, m);
        }
    });
    if (m.mist > 0) pool.run(40, BASE, [&](int y) {  // niebla en dos capas que se mueven
        float low = smooth(40, float(BASE), float(y));
        for (int x = 0; x < W; x++) {
            float f = cloud((x + cam) * .7f + time * .22f, y * 1.7f) * cloud((x + cam) * .4f - time * .13f, y * 1.1f + 90);
            Vec& o = wallLit[size_t(y) * W + x];
            o = mix(o, m.mistColor, clamp01((f - .12f) * 2.f) * low * m.mist);
        }
    });
    drawTorches(m, time);

    // --- sombra direccional de edificios y arboles sobre el piso (penumbra que crece con la distancia)
    std::fill(shadow.begin(), shadow.end(), 1.f);
    int rows = bottom - BASE;
    if (m.outdoors) for (int r = 0; r < rows; r++) for (int x = 0; x < W; x++) {
        int u = std::clamp(int(x - r * m.shadowSkew) + cam, 0, wall.w - 1), v = 194 - int(r * m.shadowLength);
        if (v < 0) continue;
        size_t i = size_t(v) * wall.w + u;
        float k = clamp01(r / 40.f);
        shadow[size_t(r) * W + x] = 1 - (wall.softNear[i] * (1 - k) + wall.softFar[i] * k) / 255.f * .92f;
    }

    // --- personajes: se iluminan aparte para poder reflejarlos y proyectar su sombra
    lit.resize(std::max(lit.size(), actors.size()));
    std::vector<float> sunAt(actors.size(), 1);
    for (size_t k = 0; k < actors.size(); k++) {
        const Actor& a = actors[k];
        Lit& L = lit[k];
        L.color.assign(size_t(a.w) * a.h, {});
        L.alpha.assign(size_t(a.w) * a.h, 0);
        int fx = std::clamp(a.x + a.w / 2, 0, W - 1), fr = std::clamp(a.feet - BASE, 0, ROWS - 1);
        if (m.outdoors) {
            float s = 0;
            for (int i = -4; i <= 4; i++) s += shadow[size_t(fr) * W + std::clamp(fx + i * 3, 0, W - 1)];
            sunAt[k] = .25f + .75f * s / 9;
        }
        pool.run(0, a.h, [&](int j) { for (int i = 0; i < a.w; i++) {
            const Texel* t = a.tex->at(a.sx + (a.flip ? a.w - 1 - i : i), a.sy + j);
            if (!t || !(t->color >> 24)) continue;
            Vec n{(a.flip ? -t->nx : t->nx) / 127.f, t->ny / 127.f, t->nz / 127.f};
            float up = float(a.feet - (a.y + j));
            float contact = 1 - .35f * std::exp(-std::max(0.f, up) / 5);
            Vec col = shade(*t, n, {float(a.x + i), up, 17 + t->height / 4.f - 16}, front, sunAt[k], contact, true, m);
            if (a.flash) col = mix(col, {1.7f, 1.6f, 1.5f}, a.flash / 255.f);
            L.color[size_t(j) * a.w + i] = col;
            L.alpha[size_t(j) * a.w + i] = uint8_t(t->color >> 24);
        } });
    }
    auto cover = [&](size_t k, float x, float y) {  // silueta del personaje k en ese punto
        const Actor& a = actors[k];
        int i = int(std::floor(x)) - a.x, j = int(std::floor(y)) - a.y;
        return i >= 0 && j >= 0 && i < a.w && j < a.h && lit[k].alpha[size_t(j) * a.w + i] == 255 ? 1.f : 0.f;
    };

    // --- piso
    std::vector<float> dim(size_t(W) * std::max(1, rows), 1.f);  // sombras de antorchas y de contacto
    for (size_t k = 0; k < actors.size(); k++) {
        const Actor& a = actors[k];
        struct Cast { float skew, length, strength; bool sun; } casts[3];
        int n = 0;
        if (m.outdoors) casts[n++] = {m.shadowSkew, m.shadowLength, .92f, true};
        else {
            float mid = a.x + a.w * .5f, total = .35f, best[2] = {0, 0};
            int id[2] = {-1, -1};
            for (size_t i = 0; i < m.torches.size(); i++) {
                float d = (mid - m.torches[i].x) / (m.torches[i].radius * .6f), w = m.torches[i].power / (1 + d * d * d * d);
                total += w;
                if (w > best[0]) { best[1] = best[0]; id[1] = id[0]; best[0] = w; id[0] = int(i); } else if (w > best[1]) { best[1] = w; id[1] = int(i); }
            }
            for (int q = 0; q < 2; q++) if (id[q] >= 0)
                casts[n++] = {std::clamp((mid - m.torches[id[q]].x) / 45.f, -2.6f, 2.6f), 1.5f, std::min(.8f, best[q] / total * 1.1f), false};
        }
        for (int q = 0; q < n; q++) for (int r = std::max(0, a.feet - BASE - 1); r < rows; r++) {
            float d = float(r + BASE - a.feet) + .5f, soft = .5f + std::max(0.f, d) * .10f;
            if (d * casts[q].length > a.h) break;
            int off = int(d * casts[q].skew);
            for (int x = std::max(0, a.x + off - 4); x < std::min(W, a.x + a.w + off + 4); x++) {
                float s = 0;
                static const float tx[9] = {0, -1, 1, 0, 0, -.7f, .7f, -.7f, .7f}, ty[9] = {0, 0, 0, -1, 1, -.7f, -.7f, .7f, .7f};
                for (int e = 0; e < 9; e++) s += cover(k, x - d * casts[q].skew + tx[e] * soft * 1.6f, a.feet - d * casts[q].length + ty[e] * soft);
                if (s <= 0) continue;
                float vis = 1 - s / 9 * casts[q].strength;
                size_t i = size_t(r) * W + x;
                if (casts[q].sun) shadow[i] = std::min(shadow[i], vis); else dim[i] *= vis;
            }
        }
        if (a.blob) for (int r = std::max(0, a.feet - BASE - 5); r < std::min(rows, a.feet - BASE + 6); r++) for (int i = -a.blob; i <= a.blob; i++) {
            int x = a.x + a.w / 2 + i;
            if (x < 0 || x >= W) continue;
            float dy = (r + BASE - a.feet) / 5.f, e = float(i * i) / float(a.blob * a.blob) + dy * dy;
            if (e < 1) dim[size_t(r) * W + x] *= 1 - .5f * (1 - e);
        }
    }
    pool.run(0, rows, [&](int r) {
        float rate = floorRate(r), depth = r * 1.5f;
        Vec eye = unit({0, .32f + r * .004f, 1});
        float grazing = pow5(1 - eye.y * .8f), crease = 1 - .5f * std::exp(-r / 5.f);
        for (int x = 0; x < W; x++) {
            int fx = std::clamp(int((x - 240) * rate) + cam + 240 + W, 0, floor.w - 1);
            const Texel& t = floor.px[size_t(r) * floor.w + fx];
            Vec n{t.nx / 127.f, t.ny / 127.f, t.nz / 127.f};
            size_t i = size_t(r) * W + x;
            Vec col = shade(t, n, {float(x), 0, depth}, eye, shadow[i], crease, false, m) * dim[i];
            // Reflejo plano: la escena dada vuelta, deformada por el relieve y mas borrosa si es rugoso.
            float rough = t.rough / 255.f, gloss = clamp01(1 - rough * 1.45f);
            if (gloss > .02f) {
                float wave = (cloud((x + cam) * 2.2f + time * .8f, r * 9.f + time * .5f) - .5f) * (m.outdoors ? 3.2f : 1.4f);
                float ox = n.x * 16 + wave, spread = .4f + rough * 9;
                Vec sum{};
                for (int e = -1; e <= 1; e++) {
                    int u = std::clamp(int(x + ox + e * spread), 0, W - 1);
                    int v = std::clamp(BASE - 1 - int((r + e * spread * .7f) * 1.9f), 0, BASE - 1);
                    Vec s = wallLit[size_t(v) * W + u];
                    for (size_t k = 0; k < actors.size(); k++) {
                        const Actor& a = actors[k];
                        int below = r + BASE - a.feet;
                        if (below < 0) continue;
                        int ii = u - a.x, jj = a.feet - below - 1 + int(e * spread * .5f) - a.y;
                        if (ii < 0 || jj < 0 || ii >= a.w || jj >= a.h) continue;
                        size_t q = size_t(jj) * a.w + ii;
                        if (lit[k].alpha[q]) s = lit[k].color[q];
                    }
                    sum = sum + s;
                }
                float fres = std::min(.85f, (.05f + .95f * grazing) * 2.6f + .16f) * gloss * gloss;  // Fresnel
                col = mix(col, sum * (1 / 3.f), fres * (.55f + .45f * dim[i]));
            }
            out[size_t(r + BASE) * W + x] = col;
        }
    });
    std::copy(wallLit.begin(), wallLit.end(), out.begin());
    for (size_t k = 0; k < actors.size(); k++) {
        const Actor& a = actors[k];
        for (int j = std::max(0, -a.y); j < a.h && a.y + j < bottom; j++) for (int i = std::max(0, -a.x); i < a.w && a.x + i < W; i++) {
            size_t q = size_t(j) * a.w + i;
            if (lit[k].alpha[q]) { Vec& o = out[size_t(a.y + j) * W + a.x + i]; o = mix(o, lit[k].color[q], lit[k].alpha[q] / 255.f); }
        }
    }

    // --- vistas de cada mapa (F2)
    if (view) {
        auto show = [&](const Texel& t, Vec n, float sh) -> Vec {
            float v = view == 2 ? t.rough / 255.f : view == 3 ? t.ao / 255.f : view == 4 ? sh * t.sun / 255.f : t.sss / 255.f;
            return view == 1 ? Vec{(n.x * .5f + .5f) * (n.x * .5f + .5f), (n.y * .5f + .5f) * (n.y * .5f + .5f), n.z * n.z} : Vec{v * v, v * v, v * v};
        };
        for (int y = 0; y < bottom; y++) for (int x = 0; x < W; x++) {
            Vec& o = out[size_t(y) * W + x];
            if (y < BASE) {
                const Texel* t = wall.at(x + cam, y + DY);
                o = t && t->color >> 24 ? show(*t, {t->nx / 127.f, t->ny / 127.f, t->nz / 127.f}, 1) : Vec{.01f, .01f, .02f};
            } else {
                int r = y - BASE;
                const Texel& t = floor.px[size_t(r) * floor.w + std::clamp(int((x - 240) * floorRate(r)) + cam + 240 + W, 0, floor.w - 1)];
                o = show(t, {t.nx / 127.f, t.ny / 127.f, t.nz / 127.f}, shadow[size_t(r) * W + x] * dim[size_t(r) * W + x]);
            }
        }
        for (size_t k = 0; k < actors.size(); k++) {
            const Actor& a = actors[k];
            for (int j = 0; j < a.h; j++) for (int i = 0; i < a.w; i++) {
                const Texel* t = a.tex->at(a.sx + (a.flip ? a.w - 1 - i : i), a.sy + j);
                int x = a.x + i, y = a.y + j;
                if (t && t->color >> 24 && x >= 0 && y >= 0 && x < W && y < bottom)
                    out[size_t(y) * W + x] = show(*t, {(a.flip ? -t->nx : t->nx) / 127.f, t->ny / 127.f, t->nz / 127.f}, sunAt[k]);
            }
        }
    }

    // --- a pantalla: compresion de brillos altos y gamma
    u32* px = c.data();
    for (int i = 0; i < W * bottom; i++) {
        auto f = [](float v) {
            v = v < .6f ? v : .6f + (v - .6f) / (1 + (v - .6f) * 1.6f);
            return u32(std::sqrt(clamp01(v)) * 255.f);
        };
        px[i] = 0xFF000000 | f(out[i].x) << 16 | f(out[i].y) << 8 | f(out[i].z);
    }
}
