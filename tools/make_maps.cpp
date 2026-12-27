// Calcula los mapas de luz de cada escenario (los de personajes los crea actors.cpp) y los guarda en assets/maps/:
//   X_n.png  normal (R,G) y altura (B)
//   X_m.png  rugosidad (R), oclusion ambiental (G), dispersion subsuperficial (B)
//   X_l.png  brillo propio (R), metal (G), sombra propia del sol (B)
// Lee X.png y, si existe, assets/relief/X.png (relieve grande del escenario: gris 64 = pared, 4 niveles = 1 pixel).
#include "../src/image.h"
#include "../src/noise.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <future>

struct Mat { u32 color; float rough, metal, sss, emis; bool edge; };
// Materiales reconocidos por color (paleta de make_sprites.cpp). edge = linea que separa piezas.
static const Mat MATS[] = {
    {0x120D1C, .8f, 0, 0, 0, true}, {0x2A2F42, .5f, .6f, 0, 0, true}, {0x1D1C2B, .5f, .6f, 0, 0, true}, {0x152047, .9f, 0, 0, 0, true},
    {0x3E0E1E, .9f, 0, 0, 0, true}, {0x260A24, .9f, 0, 0, 0, true}, {0x4A3D3E, .7f, 0, .2f, 0, true}, {0x2C1810, .8f, 0, 0, 0, true},
    {0x4E2C12, .4f, .7f, 0, 0, true}, {0x5A2B22, .7f, 0, .5f, 0, true}, {0x38201C, .8f, 0, 0, 0, true}, {0x133322, .9f, 0, 0, 0, true},
    // acero, acero oscuro, oro, oxido
    {0x5B6580, .3f, 1, 0, 0, false}, {0x8E9BB3, .27f, 1, 0, 0, false}, {0xD3DEEA, .24f, 1, 0, 0, false},
    {0x3A3A52, .38f, .9f, 0, 0, false}, {0x5C5D7B, .36f, .9f, 0, 0, false}, {0x9496B0, .32f, .9f, 0, 0, false},
    {0x9E6420, .28f, 1, 0, 0, false}, {0xE0A63A, .24f, 1, 0, 0, false}, {0xFFE38A, .2f, 1, 0, 0, false},
    {0x6E4433, .7f, .4f, 0, 0, false}, {0xA36A45, .68f, .4f, 0, 0, false}, {0xC9A27C, .6f, .4f, 0, 0, false},
    // telas
    {0x24408A, .85f, 0, .25f, 0, false}, {0x3566C4, .85f, 0, .25f, 0, false}, {0x63A0EE, .85f, 0, .25f, 0, false},
    {0x7E1B2C, .85f, 0, .35f, 0, false}, {0xB92E37, .85f, 0, .35f, 0, false}, {0xE65D4E, .85f, 0, .35f, 0, false},
    {0x4C1440, .8f, 0, .3f, 0, false}, {0x7A2156, .8f, 0, .3f, 0, false}, {0xAA3A6B, .8f, 0, .3f, 0, false},
    {0x22563A, .85f, 0, .2f, 0, false}, {0x33784A, .85f, 0, .2f, 0, false}, {0x5CA865, .85f, 0, .2f, 0, false},
    // hueso, piel, pelo, barba, cuero y madera
    {0x9C8D7C, .55f, 0, .5f, 0, false}, {0xD2C6A6, .5f, 0, .6f, 0, false}, {0xF6EFD5, .48f, 0, .6f, 0, false},
    {0xB06B4B, .5f, 0, 1, 0, false}, {0xE2A074, .48f, 0, 1, 0, false}, {0xF9CDA0, .45f, 0, 1, 0, false}, {0x9C4B3C, .5f, 0, 1, 0, false},
    {0xA9693A, .55f, 0, .3f, 0, false}, {0x7B4526, .55f, 0, .3f, 0, false}, {0x4C2819, .6f, 0, .2f, 0, false},
    {0xC9CAD6, .7f, 0, .4f, 0, false}, {0x858699, .7f, 0, .4f, 0, false},
    {0x56321F, .62f, 0, 0, 0, false}, {0x82502E, .58f, 0, 0, 0, false}, {0xB47B46, .52f, 0, 0, 0, false},
    // piedra, revoque, tejas
    {0x3A3354, .72f, 0, 0, 0, false}, {0x544B73, .7f, 0, 0, 0, false}, {0x7C7299, .66f, 0, 0, 0, false}, {0x383850, .6f, 0, 0, 0, false},
    {0x25243A, .6f, 0, 0, 0, false}, {0x444462, .55f, 0, 0, 0, false}, {0x5C4478, .45f, 0, 0, 0, false}, {0x43305A, .6f, 0, 0, 0, false},
    {0xB89880, .92f, 0, 0, 0, false}, {0x84685F, .92f, 0, 0, 0, false}, {0x93383A, .55f, 0, 0, 0, false}, {0x652431, .6f, 0, 0, 0, false},
    // follaje y pasto
    {0x16263A, .8f, 0, .7f, 0, false}, {0x21404A, .75f, 0, .9f, 0, false}, {0x3C6655, .7f, 0, 1, 0, false}, {0x2B4A48, .8f, 0, .9f, 0, false}, {0x4E7A58, .75f, 0, 1, 0, false},
    // luz propia: ventanas, saeteras, arcos encendidos, ojos y gemas
    {0xFFF0A8, .4f, 0, 0, 1, false}, {0xFFCB5C, .4f, 0, 0, 1, false}, {0xE8913A, .4f, 0, 0, .9f, false}, {0xFF5A3C, .4f, 0, 0, 1, false},
    {0xE0512F, .5f, 0, 0, .8f, false}, {0x90242A, .5f, 0, 0, .7f, false}, {0xFF4A3A, .3f, 0, 0, 1, false},
    {0xFFDC95, .5f, 0, 0, .9f, false}, {0xF7B36C, .5f, 0, 0, .9f, false}, {0xC05568, .5f, 0, 0, .8f, false}, {0xFFB347, .2f, 0, 0, .8f, false},
    {0xE0412F, .2f, 0, 0, .8f, false}, {0x8C2AA0, .2f, 0, 0, .8f, false}, {0xD8305A, .2f, 0, 0, .8f, false},
    {0x7CF0D0, .4f, 0, 0, .85f, false}, {0x69494A, .8f, 0, 0, 0, false}, {0x44303A, .85f, 0, 0, 0, false}, {0x2A1C2C, .9f, 0, 0, 0, false}, {0x6A6B90, .6f, 0, 0, 0, false}};

static const Mat& material(u32 c, bool actor) {
    const Mat* best = &MATS[0];
    int bd = 1 << 30;
    for (auto& m : MATS) {
        int r = int(c >> 16 & 255) - int(m.color >> 16 & 255), g = int(c >> 8 & 255) - int(m.color >> 8 & 255), b = int(c & 255) - int(m.color & 255);
        int d = r * r * 2 + g * g * 3 + b * b * 2;
        if ((m.emis > 0 || m.edge || (!actor && (m.metal > 0 || m.sss > 0))) && d > 60) continue;  // solo si el color coincide
        if (d < bd) { bd = d; best = &m; }
    }
    return *best;
}

using Field = std::vector<float>;
static Field blur(const Field& f, int w, int h, int r) {
    Field t(f.size()), o(f.size());
    float k = 1.f / (2 * r + 1);
    for (int y = 0; y < h; y++) {
        float s = 0;
        for (int i = -r; i <= r; i++) s += f[y * w + std::clamp(i, 0, w - 1)];
        for (int x = 0; x < w; x++) { t[y * w + x] = s * k; s += f[y * w + std::min(w - 1, x + r + 1)] - f[y * w + std::max(0, x - r)]; }
    }
    for (int x = 0; x < w; x++) {
        float s = 0;
        for (int i = -r; i <= r; i++) s += t[std::clamp(i, 0, h - 1) * w + x];
        for (int y = 0; y < h; y++) { o[y * w + x] = s * k; s += t[std::min(h - 1, y + r + 1) * w + x] - t[std::max(0, y - r) * w + x]; }
    }
    return o;
}
// Distancia (aprox. euclidea) al pixel vacio o de borde mas cercano.
static Field distance(const std::vector<char>& solid, int w, int h) {
    Field d(solid.size());
    for (size_t i = 0; i < d.size(); i++) d[i] = solid[i] ? 1e6f : 0;
    auto rel = [&](int x, int y, int dx, int dy, float c) {
        int u = x + dx, v = y + dy;
        float n = u < 0 || v < 0 || u >= w || v >= h ? 0 : d[v * w + u];
        d[y * w + x] = std::min(d[y * w + x], n + c);
    };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { rel(x, y, -1, 0, 1); rel(x, y, 0, -1, 1); rel(x, y, -1, -1, 1.414f); rel(x, y, 1, -1, 1.414f); }
    for (int y = h - 1; y >= 0; y--) for (int x = w - 1; x >= 0; x--) { rel(x, y, 1, 0, 1); rel(x, y, 0, 1, 1); rel(x, y, 1, 1, 1.414f); rel(x, y, -1, 1, 1.414f); }
    return d;
}
static float dome(float d, float r) { float t = 1 - std::min(d, r) / r; return std::sqrt(std::max(0.f, 1 - t * t)) * r; }
static u32 pack(float r, float g, float b) {
    auto f = [](float v) { return u32(std::clamp(v, 0.f, 1.f) * 255 + .5f); };
    return 0xFF000000 | f(r) << 16 | f(g) << 8 | f(b);
}

static bool process(const std::string& dir, const std::string& name, bool actor) {
    Image img, relief;
    if (!loadPng(dir + "/" + name + ".png", img)) { printf("falta %s.png\n", name.c_str()); return false; }
    bool hasRelief = loadPng(dir + "/relief/" + name + ".png", relief) && relief.w == img.w && relief.h == img.h;
    int w = img.w, h = img.h;
    size_t n = size_t(w) * h;
    std::vector<Mat> mat(n);
    std::vector<char> solid(n), part(n), leaf(n);
    Field lum(n), H(n);
    u32 last = 0; Mat lm = MATS[0];
    for (size_t i = 0; i < n; i++) {
        u32 c = img.px[i];
        if (!(c >> 24)) continue;
        if ((c | 0xFF000000) != last) { last = c | 0xFF000000; lm = material(c, actor); }
        mat[i] = lm;
        if (actor && c >> 24 < 255) mat[i] = {0, .5f, 0, 0, 1, false};  // estela del ataque
        solid[i] = 1;
        part[i] = !mat[i].edge;
        leaf[i] = !actor && mat[i].sss >= .7f;
        lum[i] = ((c >> 16 & 255) * .3f + (c >> 8 & 255) * .59f + (c & 255) * .11f) / 255;
    }
    if (actor) {  // cada pieza del cuerpo se infla como un volumen redondeado
        Field a = distance(solid, w, h), b = distance(part, w, h);
        for (size_t i = 0; i < n; i++) if (solid[i]) H[i] = dome(a[i], 9) * .55f + dome(b[i], 3.2f) * .9f;
        H = blur(H, w, h, 1);
    } else {      // escenario: relieve grande + detalle del dibujo + ruido fino
        Field soft = blur(lum, w, h, 4), l = distance(leaf, w, h);
        Field big(n);
        for (size_t i = 0; i < n; i++) {
            big[i] = hasRelief ? (int(relief.px[i] & 255) - 64) / 4.f : 0;
            if (leaf[i]) big[i] += dome(l[i], 16) * .8f + (lum[i] > .3f ? 5 : lum[i] > .2f ? 2.5f : 0);
        }
        big = blur(big, w, h, 1);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            size_t i = size_t(y) * w + x;
            float grain = fbm(x * .45f, y * .45f, 3, 5) - .5f;
            H[i] = big[i] + (lum[i] - soft[i]) * 7 * (1 - mat[i].emis) + grain * (1.2f + mat[i].rough);
        }
    }
    // Oclusion: cuanto sobresalen los alrededores respecto del punto, a tres escalas.
    Field ao(n, 1);
    const int radii[3] = {2, 6, 14};
    for (int r : radii) {
        Field b = blur(H, w, h, r);
        for (size_t i = 0; i < n; i++) ao[i] -= std::clamp((b[i] - H[i]) / (r * .55f + 1.5f), 0.f, 1.f) * .34f;
    }
    // Sombra del sol sobre el propio relieve: se avanza hacia la luz (arriba a la izquierda).
    Field sun(n, 1);
    if (!actor) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t i = size_t(y) * w + x;
        if (!solid[i]) continue;
        float occ = 0;
        for (float t = 1.5f; t < 34; t += 1.5f) {
            int u = int(x - t * .79f), v = int(y - t * .61f);
            if (u < 0 || v < 0) break;
            size_t j = size_t(v) * w + u;
            if (solid[j]) occ = std::max(occ, (H[j] - H[i] - t * .62f) / (1 + t * .12f));  // mas lejos = borde mas suave
        }
        sun[i] = 1 - std::clamp(occ * .7f, 0.f, 1.f);
    }
    if (!actor) sun = blur(sun, w, h, 1);

    Image N(w, h, 0xFF808000), M(w, h, 0xFFFFFF00), L(w, h, 0xFF0000FF);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t i = size_t(y) * w + x;
        if (!solid[i]) continue;
        auto at = [&](int u, int v) { u = std::clamp(u, 0, w - 1); v = std::clamp(v, 0, h - 1); size_t j = size_t(v) * w + u; return solid[j] || actor ? H[j] : H[i]; };
        float gx = std::clamp((at(x + 1, y) - at(x - 1, y)) * .5f, -2.2f, 2.2f), gy = std::clamp((at(x, y + 1) - at(x, y - 1)) * .5f, -2.2f, 2.2f);
        float k = 1 / std::sqrt(gx * gx + gy * gy + 1);
        const Mat& m = mat[i];
        float rough = m.rough + (fbm(x * .16f, y * .16f, 3, 31) - .5f) * (actor ? .12f : .4f);
        N.px[i] = pack(-gx * k * .5f + .5f, gy * k * .5f + .5f, (H[i] + 16) / 64);
        M.px[i] = pack(std::clamp(rough, .12f, 1.f), std::max(.25f, ao[i]), m.sss);
        L.px[i] = pack(m.emis, m.metal, sun[i]);
    }
    std::string o = dir + "/maps/" + name;
    return savePng(o + "_n.png", N) && savePng(o + "_m.png", M) && savePng(o + "_l.png", L);
}

int main(int argc, char** argv) {
    std::string d = argc > 1 ? argv[1] : "assets";
    CreateDirectoryA((d + "/maps").c_str(), nullptr);
    imagingStart();
    bool ok = true;
    std::vector<std::future<bool>> all;
    for (auto n : {"town", "store", "counter", "dungeon", "battle_dungeon", "battle_throne", "forest", "battle_forest", "battle_den"}) all.push_back(std::async(std::launch::async, process, d, std::string(n), false));
    for (auto& f : all) ok &= f.get();
    imagingStop();
    printf(ok ? "Mapas guardados en %s/maps\n" : "ERROR al crear mapas en %s\n", d.c_str());
    return !ok;
}
