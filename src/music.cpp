#include "music.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

static constexpr float RATE = AUDIO_RATE, TAU = 6.2831853f;

// ------------------------------------------------------------ mezcla en bucle
// Lo que se pasa del final vuelve al principio, asi el tema se repite sin cortes.
struct Loop {
    int n;
    std::vector<float> l, r, wetL, wetR;
    explicit Loop(float seconds) : n(int(seconds * RATE)), l(n), r(n), wetL(n), wetR(n) {}
    void add(int i, float v, float gl, float gr, float wet) {
        i %= n;
        l[i] += v * gl; r[i] += v * gr;
        wetL[i] += v * gl * wet; wetR[i] += v * gr * wet;
    }
};
struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed) : s(seed * 2654435761u + 77) {}
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s) / 2147483648.f - 1; }
};
static void panGains(float pan, float& l, float& r) { l = std::cos((pan + 1) * TAU / 8); r = std::sin((pan + 1) * TAU / 8); }

// ------------------------------------------------------------ instrumentos
struct Voice { float vol, pan, wet, attack, release, vibrato; };

// Cuerda pulsada (Karplus-Strong) con retardo fraccionario para que afine.
static void pluck(Loop& m, float at, float f, float vol, float pan, float wet, float bright, float ring) {
    float period = RATE / f - .5f;
    int N = int(period - .2f);
    float frac = period - N, ap = (1 - frac) / (1 + frac);
    Noise noise(uint32_t(at * 1000) + uint32_t(f * 10));
    std::vector<float> d(N);
    float lp = 0, mean = 0;
    float apex = std::max(1.f, N * (.03f + .3f * (1 - bright)));  // forma de la cuerda estirada por el dedo, con algo de roce
    for (int i = 0; i < N; i++) { lp += (noise() - lp) * .3f; d[i] = (i < apex ? i / apex : (N - i) / (N - apex)) + lp * .35f; mean += d[i] / N; }
    float peak = 1e-4f;
    for (float& v : d) { v -= mean; peak = std::max(peak, std::fabs(v)); }
    for (float& v : d) v /= peak;
    float gl, gr, decay = std::pow(.001f, 1 / (f * ring)), prev = 0, x1 = 0, y1 = 0;
    panGains(pan, gl, gr);
    int start = int(at * RATE), total = std::min(int(ring * RATE), m.n - 1), p = 0;
    for (int i = 0; i < total; i++) {
        float out = d[p], avg = (out + prev) * .5f * decay;
        prev = out;
        float y = ap * avg + x1 - ap * y1;
        x1 = avg; y1 = y;
        d[p] = y;
        p = p + 1 == N ? 0 : p + 1;
        float fade = std::min({1.f, i / 40.f, (total - i) / 2000.f});
        m.add(start + i, out * vol * fade, gl, gr, wet);
    }
}

// Ondas de un ciclo con los armonicos de cada instrumento, limitadas para no chillar.
static std::vector<float> cycle(Instrument kind, float f, bool bright) {
    std::vector<float> t(2049);
    int K = std::clamp(int(RATE * .45f / f), 1, 40);
    float peak = 0;
    for (int k = 1; k <= K; k++) {
        float a = 0, h = f * k;
        auto bump = [&](float c, float w) { float d = (h - c) / w; return std::exp(-d * d); };
        switch (kind) {
        case Instrument::Flute: a = k == 1 ? 1 : k == 2 ? .32f : k == 3 ? .13f : k == 4 ? .04f : 0; break;
        case Instrument::Strings: a = 1.f / k * std::exp(-h / 2600); break;
        case Instrument::Choir: a = 1.f / std::sqrt(float(k)) * (bump(520, 260) + .55f * bump(1000, 260) + .16f * bump(2500, 500) + (k == 1 ? .35f : 0)); break;
        case Instrument::Brass: a = 1.f / std::pow(float(k), .75f) * std::exp(-h / (bright ? 2300.f : 650.f)); break;
        default: a = k == 1 ? 1 : k == 2 ? .55f : k == 3 ? .28f : k == 4 ? .12f : 0;
        }
        if (a < 1e-4f) continue;
        for (int i = 0; i < 2048; i++) t[i] += a * std::sin(TAU * k * i / 2048 + k * k * .7f);
    }
    for (int i = 0; i < 2048; i++) peak = std::max(peak, std::fabs(t[i]));
    for (float& v : t) v /= peak;
    t[2048] = t[0];
    return t;
}

static void sustain(Loop& m, Instrument kind, float at, float len, float f, Voice v) {
    std::vector<float> dull = cycle(kind, f, false), shine = kind == Instrument::Brass ? cycle(kind, f, true) : std::vector<float>();
    int layers = kind == Instrument::Strings || kind == Instrument::Choir ? 3 : 1;
    int start = int(at * RATE), hold = int(len * RATE), total = std::min(hold + int(v.release * RATE), m.n - 1);
    Noise breath(uint32_t(at * 977) + 5);
    for (int q = 0; q < layers; q++) {
        float cents = layers == 1 ? 0 : (q - 1) * 7.f, base = f * std::pow(2.f, cents / 1200) / RATE, phase = std::fmod(q * .37f + at * .618f * (q + 1), 1.f), air = 0, gl, gr;
        panGains(std::clamp(v.pan + (layers == 1 ? 0 : (q - 1) * .45f), -1.f, 1.f), gl, gr);
        for (int i = 0; i < total; i++) {
            float t = i / RATE;
            float vib = 1 + v.vibrato * std::sin(TAU * (5.1f + q * .3f) * t) * std::min(1.f, t * 2.5f);
            phase += base * vib;
            if (phase >= 1) phase -= 1;
            float x = phase * 2048;
            int j = int(x);
            float w = dull[j] + (dull[j + 1] - dull[j]) * (x - j);
            if (!shine.empty()) { float b = shine[j] + (shine[j + 1] - shine[j]) * (x - j), k = std::min(1.f, t / .09f) * (.35f + .5f * std::exp(-t * 1.6f)); w += (b - w) * k; }
            if (kind == Instrument::Flute) { air += (breath() - air) * .35f; w += air * (.05f + .25f * std::exp(-t * 28)); }
            float env = std::min(1.f, t / v.attack);
            env = env * env * (3 - 2 * env);
            if (i > hold) env *= std::pow(1 - float(i - hold) / std::max(1, total - hold), 2.f);
            else if (total == m.n - 1 && total - i < 2000) env *= (total - i) / 2000.f;
            m.add(start + i, w * env * v.vol / std::sqrt(float(layers)), gl, gr, v.wet);
        }
    }
}
static void bell(Loop& m, float at, float f, float vol, float pan, float ring) {
    static const float ratio[5] = {1, 2.0f, 2.76f, 4.07f, 5.4f}, amp[5] = {1, .45f, .4f, .2f, .12f};
    float gl, gr;
    panGains(pan, gl, gr);
    int start = int(at * RATE), total = std::min(int(ring * RATE), m.n - 1);
    for (int i = 0; i < total; i++) {
        float t = i / RATE, v = 0;
        for (int k = 0; k < 5; k++) if (f * ratio[k] < RATE * .45f) v += amp[k] * std::sin(TAU * f * ratio[k] * t) * std::exp(-t * (4.6f / ring) * (1 + k * .9f));
        m.add(start + i, v * vol * std::min(1.f, i / 60.f) * std::min(1.f, (total - i) / 2000.f), gl, gr, .8f);
    }
}
// Percusion: parche grave (bombo o timbal) y sonaja aguda.
static void drum(Loop& m, float at, float f, float vol, float len, float snap = .3f) {
    Noise n(uint32_t(at * 991) + 3);
    int start = int(at * RATE), total = int(len * RATE);
    float phase = 0, lp = 0;
    for (int i = 0; i < total; i++) {
        float t = i / RATE, e = std::exp(-t * 5.5f / len);
        phase += f * (1 + 1.3f * std::exp(-t * 38)) / RATE;
        lp += (n() - lp) * .25f;
        m.add(start + i, (std::sin(TAU * phase) * e + lp * snap * std::exp(-t * 55)) * vol * std::min(1.f, i / 24.f) * std::min(1.f, (total - i) / 300.f), .71f, .71f, .22f);
    }
}
static void shaker(Loop& m, float at, float vol, float len, float pan) {
    Noise n(uint32_t(at * 787) + 9);
    int start = int(at * RATE), total = int(len * RATE);
    float gl, gr, a = 0, b = 0;
    panGains(pan, gl, gr);
    for (int i = 0; i < total; i++) {
        float x = n(); a += (x - a) * .55f; b += (a - b) * .5f;  // deja solo agudos
        m.add(start + i, (x - b) * vol * std::exp(-i / RATE * 5 / len) * std::min(1.f, i / 40.f), gl, gr, .15f);
    }
}

// ------------------------------------------------------------ partituras
static float pitch(const std::string& s) {  // "F#4", "Bb3"
    static const int semis[7] = {9, 11, 0, 2, 4, 5, 7};
    int n = semis[s[0] - 'A'];
    size_t i = 1;
    if (s[i] == '#') { n++; i++; } else if (s[i] == 'b') { n--; i++; }
    int octave = std::stoi(s.substr(i));
    return 440 * std::pow(2.f, (n - 9 + (octave - 4) * 12) / 12.f);
}
struct Note { float at, len, f; };
struct Score {
    float unit;            // segundos por corchea
    int bar;               // corcheas por compas
    std::string* problems;
    std::vector<Note> melody(const std::string& text, int firstBar, int bars) const {  // "A4/3 G4 -/2" = nota/duracion, - es silencio
        std::vector<Note> o;
        std::istringstream in(text);
        std::string w;
        float t = 0;
        while (in >> w) {
            size_t k = w.find('/');
            float d = k == std::string::npos ? 1.f : std::stof(w.substr(k + 1));
            if (w[0] != '-') o.push_back({(firstBar * bar + t) * unit, d * unit, pitch(w.substr(0, k))});
            t += d;
        }
        if (problems && std::fabs(t - bars * bar) > .01f) *problems += "melodia de " + std::to_string(t) + " corcheas en " + std::to_string(bars * bar) + "; ";
        return o;
    }
    struct Chord { float root, third, fifth; };  // en la octava 3
    std::vector<Chord> chords(const std::string& text, int bars) const {
        std::vector<Chord> o;
        std::istringstream in(text);
        std::string w;
        while (in >> w) {
            bool minor = w.back() == 'm', dim = w.back() == 'o';
            if (minor || dim) w.pop_back();
            float r = pitch(w + "3");
            o.push_back({r, r * std::pow(2.f, (minor || dim ? 3 : 4) / 12.f), r * std::pow(2.f, (dim ? 6 : 7) / 12.f)});
        }
        if (problems && int(o.size()) != bars) *problems += "hay " + std::to_string(o.size()) + " acordes en " + std::to_string(bars) + " compases; ";
        return o;
    }
    float t(int b, float u) const { return (b * bar + u) * unit; }
};
static float near(float f, float lo) { while (f < lo) f *= 2; while (f >= lo * 2) f /= 2; return f; }  // lleva la nota al registro pedido

static void lead(Loop& m, Instrument k, const std::vector<Note>& notes, Voice v, float octave = 1, float legato = .95f) {
    for (auto& n : notes) sustain(m, k, n.at, n.len * legato, n.f * octave, v);
}
static void pads(Loop& m, const Score& s, Instrument k, const std::vector<Score::Chord>& c, int first, Voice v, float low) {
    for (size_t i = 0; i < c.size(); i++) for (float f : {c[i].root, c[i].third, c[i].fifth}) sustain(m, k, s.t(first + int(i), 0), s.bar * s.unit, near(f, low), v);
}

static Loop town(std::string* e) {  // Re dorico, 3/4: laud y flauta al atardecer
    Score s{.30f, 6, e};
    Loop m(32 * 6 * s.unit);
    const std::string A = "A4/3 G4 F4/2  E4/3 F4 G4/2  F4/2 E4/2 D4/2  E4/4 C4/2  F4/3 G4 A4/2  G4/2 C5/3 B4  A4/2 F4/2 E4/2  D4/6 ";
    const std::string B = "C5/3 D5 C5/2  B4/3 A4 G4/2  A4/2 D5/2 F5/2  E5/4 C5/2  D5/3 C5 Bb4/2  C5/2 G4/2 C5/2  A4/3 G4 E4/2  D4/6 ";
    const std::string ca = "Dm C Dm Am F C Dm Dm ", cb = "F G Dm C Bb C Dm Dm ";
    auto c = s.chords(ca + ca + cb + ca, 32);
    for (int b = 0; b < 32; b++) {
        float r = near(c[b].root, 98), t = near(c[b].third, 196), f = near(c[b].fifth, 165), o = near(c[b].root, 220);
        float pat[6] = {r, f, o, t, o, f};
        for (int i = 0; i < 6; i++) pluck(m, s.t(b, i) + (i % 2) * .008f, pat[i], i ? .20f : .34f, i ? -.25f : 0, .35f, .55f, 2.6f);
    }
    for (auto& n : s.melody(A, 0, 8)) pluck(m, n.at, n.f, .46f, .12f, .4f, .8f, 2.4f);
    Voice fl{.27f, .06f, .6f, .07f, .16f, .006f};
    lead(m, Instrument::Flute, s.melody(A, 8, 8), fl); lead(m, Instrument::Flute, s.melody(B, 16, 8), fl); lead(m, Instrument::Flute, s.melody(A, 24, 8), fl);
    pads(m, s, Instrument::Strings, {c.begin() + 8, c.end()}, 8, {.075f, 0, .7f, .5f, .6f, .002f}, 175);
    lead(m, Instrument::Strings, s.melody("F4/6 E4/6 A3/6 C4/6 C4/6 E4/6 F4/6 D4/6", 24, 8), {.14f, -.3f, .6f, .25f, .4f, .004f});
    for (int b = 8; b < 32; b++) drum(m, s.t(b, 0), 74, .17f, .5f, .15f);
    return m;
}
static Loop store(std::string* e) {  // Sol mayor, 6/8: danza alegre
    Score s{.19f, 6, e};
    Loop m(32 * 6 * s.unit);
    const std::string A = "D5/2 B4 G4/2 B4  C5/2 E5 D5/2 C5  B4/2 D5 B4/2 G4  A4/3 D4/3  D5/2 B4 G4/2 B4  C5/2 E5 D5/2 C5  B4/2 A4 F#4/2 A4  G4/6 ";
    const std::string B = "E5/2 G5 F#5/2 E5  D5/2 C5 E5/3  D5/2 B4 D5/2 G5  F#5/3 D5/3  E5/2 G5 F#5/2 E5  C5/2 E5 G5/3  F#5/2 E5 D5/2 C5  B4/2 A4 G4/3 ";
    const std::string ca = "G C G D G C D G ", cb = "Em C G D Em C D G ";
    auto c = s.chords(ca + ca + cb + ca, 32);
    for (int b = 0; b < 32; b++) {
        pluck(m, s.t(b, 0), near(c[b].root, 82), .36f, 0, .15f, .4f, 1.3f); pluck(m, s.t(b, 3), near(c[b].fifth, 82), .27f, 0, .15f, .4f, 1.1f);
        for (int u : {2, 5}) for (float f : {c[b].root, c[b].third, c[b].fifth}) pluck(m, s.t(b, float(u)), near(f, 220), .11f, -.4f, .2f, .6f, .7f);
        if (b >= 8) { shaker(m, s.t(b, 0), .05f, .10f, .4f); shaker(m, s.t(b, 2), .028f, .07f, .4f); shaker(m, s.t(b, 3), .045f, .10f, .4f); shaker(m, s.t(b, 5), .028f, .07f, .4f); drum(m, s.t(b, 0), 92, .16f, .28f); drum(m, s.t(b, 3), 124, .09f, .2f); }
    }
    Voice fl{.24f, .06f, .35f, .025f, .08f, .004f};
    for (auto& n : s.melody(A, 0, 8)) pluck(m, n.at, n.f, .40f, .1f, .3f, .85f, 1.4f);
    lead(m, Instrument::Flute, s.melody(A, 8, 8), fl, 1, .85f); lead(m, Instrument::Flute, s.melody(B, 16, 8), fl, 1, .85f); lead(m, Instrument::Flute, s.melody(A, 24, 8), fl, 1, .85f);
    for (auto& n : s.melody(A, 24, 8)) pluck(m, n.at, n.f, .22f, -.3f, .3f, .85f, 1.2f);
    return m;
}
static Loop title(std::string* e) {  // Re menor, 4/4 lento: trompa, cuerdas y arpa
    Score s{.36f, 8, e};
    Loop m(16 * 8 * s.unit);
    auto c = s.chords("Dm Bb F C Dm Bb Gm A Bb C Dm F Gm Bb A A", 16);
    pads(m, s, Instrument::Strings, c, 0, {.12f, 0, .7f, .7f, .8f, .002f}, 175);
    pads(m, s, Instrument::Choir, {c.begin() + 8, c.end()}, 8, {.07f, 0, .8f, .8f, .8f, .003f}, 262);
    for (int b = 0; b < 16; b++) {
        sustain(m, Instrument::Bass, s.t(b, 0), 7.5f * s.unit, near(c[b].root, 49), {.24f, 0, .2f, .08f, .4f, 0});
        float n[8] = {near(c[b].root, 147), near(c[b].fifth, 147), near(c[b].root, 294), near(c[b].third, 294), near(c[b].fifth, 294), near(c[b].third, 294), near(c[b].root, 294), near(c[b].fifth, 147)};
        for (int i = 0; i < 8; i++) pluck(m, s.t(b, float(i)), n[i], .15f, .35f, .5f, .6f, 2.5f);
        drum(m, s.t(b, 0), 55, b % 4 == 0 ? .34f : .2f, .9f);
        if (b % 4 == 3) for (int i = 0; i < 4; i++) drum(m, s.t(b, 6 + i * .5f), 58, .08f + i * .04f, .5f);
    }
    lead(m, Instrument::Brass, s.melody("D4/4 F4/2 A4/2  Bb4/4 A4/2 F4/2  C5/5 Bb4 A4/2  G4/8  D4/4 F4/2 A4/2  D5/4 C5/2 Bb4/2  Bb4/3 A4 G4/4  A4/8", 0, 8), {.25f, -.15f, .65f, .09f, .3f, .003f});
    auto high = s.melody("D5/4 F5/4  E5/3 D5 C5/4  D5/3 E5 F5/4  C5/8  Bb4/4 D5/4  D5/3 C5 Bb4/4  A4/4 C#5/4  E5/4 C#5/4", 8, 8);
    lead(m, Instrument::Strings, high, {.2f, .1f, .65f, .16f, .35f, .005f}); lead(m, Instrument::Brass, high, {.15f, -.15f, .65f, .1f, .3f, .003f}, .5f);
    return m;
}
static Loop dungeon(std::string* e) {  // casi sin melodia: bordon, coro grave, campanas y latidos
    Score s{.55f, 8, e};
    Loop m(12 * 8 * s.unit);
    for (int b = 0; b < 12; b += 2) {  // el bordon se renueva cada dos compases, encimado
        sustain(m, Instrument::Strings, s.t(b, 0), 16 * s.unit, pitch("D2"), {.24f, 0, .4f, 2.2f, 2.4f, .001f});
        sustain(m, Instrument::Bass, s.t(b, 0), 16 * s.unit, pitch("A2"), {.09f, 0, .4f, 2.4f, 2.4f, .003f});
    }
    pads(m, s, Instrument::Choir, s.chords("Dm Eb Dm Dbo Dm Bb Gm Eb Dm Eb Bb Ao", 12), 0, {.085f, 0, .9f, 1.8f, 1.8f, .004f}, 131);
    for (auto& n : s.melody("-/3 A5/5  -/8  -/2 F5/2 E5/4  -/8  -/5 D5/3  -/8  -/1 Bb5/3 A5/4  -/8  -/4 Eb5/4  -/8  -/2 D5/3 C#5/3  -/8", 0, 12)) bell(m, n.at, n.f, .10f, std::sin(n.at) * .6f, 4.5f);
    for (int b = 0; b < 12; b++) { drum(m, s.t(b, 0), 44, .34f, .9f, .1f); drum(m, s.t(b, .7f), 42, .2f, .8f, .1f); if (b % 3 == 2) drum(m, s.t(b, 5), 40, .16f, 1.1f, .1f); }
    Noise r(4);
    for (int i = 0; i < 16; i++) { float t = (r() * .5f + .5f) * m.n / RATE, f = 900 + r() * 260, p = r() * .8f; bell(m, t, f, .035f, p, .35f); bell(m, t + .24f, f * .98f, .014f, -p, .35f); }  // gotas
    return m;
}
static Loop battle(std::string* e) {  // Mi menor, 4/4 rapido
    Score s{.2f, 8, e};
    Loop m(24 * 8 * s.unit);
    const std::string A = "E4/3 G4/3 F#4/2  E4/2 D4/2 E4/4  G4/3 A4/3 G4/2  F#4/4 D4/4  E4/3 G4/3 B4/2  A4/2 G4/2 E4/4  C5/3 B4/3 A4/2  B4/4 D#4/4 ";
    const std::string B = "E5/4 G4/2 C5/2  D5/4 F#4/2 A4/2  B4/3 C5 B4/2 G4/2  D5/6 B4/2  C5/3 B4 A4/2 C5/2  E5/4 C5/4  B4/3 C5 B4/2 A4/2  F#4/2 A4/2 B4/4 ";
    const std::string ca = "Em Em C D Em Em Am B ", cb = "C D Em G Am C B B ";
    auto c = s.chords(ca + cb + ca, 24);
    for (int b = 0; b < 24; b++) {
        float r = near(c[b].root, 62), f = near(c[b].fifth, 82), n[8] = {r, r, r * 2, r, f, r, r * 2, f};
        for (int i = 0; i < 8; i++) {
            sustain(m, Instrument::Bass, s.t(b, float(i)), s.unit * .6f, n[i], {i % 4 ? .19f : .27f, 0, .08f, .008f, .07f, 0});
            float q[4] = {near(c[b].root, 165), near(c[b].third, 165), near(c[b].fifth, 165), near(c[b].third, 165)};
            sustain(m, Instrument::Strings, s.t(b, float(i)), s.unit * .45f, q[i % 4], {.11f, -.3f, .3f, .012f, .1f, 0});
            shaker(m, s.t(b, float(i)), i % 2 ? .05f : .026f, .07f, .35f);
        }
        for (float u : {0.f, 3.f, 6.f}) drum(m, s.t(b, u), 62, u == 0 ? .42f : .3f, .35f);
        for (float u : {2.f, 6.f}) drum(m, s.t(b, u), 165, .15f, .16f, 1.4f);
        if (b % 8 == 7) for (int i = 0; i < 8; i++) drum(m, s.t(b, 4 + i * .5f), 95 + i * 6.f, .09f + i * .016f, .25f, .7f);
    }
    pads(m, s, Instrument::Choir, {c.begin() + 8, c.begin() + 16}, 8, {.075f, 0, .6f, .15f, .3f, .003f}, 247);
    lead(m, Instrument::Brass, s.melody(A, 0, 8), {.24f, .1f, .4f, .03f, .12f, .002f});
    lead(m, Instrument::Strings, s.melody(B, 8, 8), {.24f, .1f, .45f, .05f, .16f, .005f});
    lead(m, Instrument::Brass, s.melody(A, 16, 8), {.22f, .1f, .4f, .03f, .12f, .002f}); lead(m, Instrument::Strings, s.melody(A, 16, 8), {.16f, -.1f, .45f, .04f, .14f, .004f}, 2);
    return m;
}
static Loop king(std::string* e) {  // Do menor: el duelo final, con coro, timbales y campana
    Score s{.185f, 8, e};
    Loop m(32 * 8 * s.unit);
    const std::string A = "C4/3 Eb4/3 G4/2  F#4/2 G4/6  Ab4/3 G4/3 Eb4/2  D4/4 B3/4  C4/3 Eb4/3 G4/2  C5/2 B4/2 G4/4  Ab4/3 C5/3 Ab4/2  G4/8 ";
    const std::string B = "C5/4 Eb5/4  D5/3 C5/3 Bb4/2  C5/2 D5/2 Eb5/4  G5/6 Eb5/2  F5/4 C5/2 Ab4/2  F5/3 Eb5 Db5/4  D5/4 B4/4  G4/4 D5/2 F5/2 ";
    const std::string ca = "Cm Cm Ab G Cm Cm Fm G ", cb = "Ab Bb Cm Eb Fm Db G G ";
    auto c = s.chords(ca + ca + cb + ca, 32);
    for (int b = 0; b < 32; b++) {
        float r = near(c[b].root, 52), h = near(c[b].fifth, 73);
        for (int i = 0; i < 8; i++) {
            float n = i == 3 || i == 6 ? h : i == 7 ? r * 2 : r;
            sustain(m, Instrument::Bass, s.t(b, float(i)), s.unit * .65f, n, {i % 4 ? .19f : .28f, 0, .08f, .008f, .07f, 0});
            float q[8] = {c[b].root, c[b].fifth, c[b].third, c[b].fifth, c[b].root, c[b].fifth, c[b].third, c[b].fifth};
            sustain(m, Instrument::Strings, s.t(b, float(i)), s.unit * .45f, near(q[i], i % 2 ? 262.f : 175.f), {.10f, .35f, .3f, .012f, .1f, 0});
        }
        drum(m, s.t(b, 0), 52, .46f, .5f); drum(m, s.t(b, 3), 52, .3f, .4f); drum(m, s.t(b, 4), 70, .3f, .4f); drum(m, s.t(b, 7), 70, .2f, .3f);
        for (float u : {2.f, 6.f}) drum(m, s.t(b, u), 150, .15f, .18f, 1.6f);
        if (b % 4 == 3) for (int i = 0; i < 8; i++) drum(m, s.t(b, 4 + i * .5f), i % 2 ? 78.f : 62.f, .10f + i * .02f, .35f);
        if (b % 8 == 0) bell(m, s.t(b, 0), pitch("C4"), .2f, 0, 4.5f);
    }
    pads(m, s, Instrument::Choir, {c.begin() + 8, c.end()}, 8, {.10f, 0, .7f, .1f, .35f, .004f}, 233);
    Voice br{.25f, -.1f, .45f, .03f, .14f, .002f};
    lead(m, Instrument::Brass, s.melody(A, 0, 8), br); lead(m, Instrument::Brass, s.melody(A, 8, 8), br); lead(m, Instrument::Brass, s.melody(A, 8, 8), {.14f, .2f, .45f, .03f, .14f, .002f}, .5f);
    lead(m, Instrument::Strings, s.melody(B, 16, 8), {.24f, 0, .5f, .05f, .2f, .005f}); lead(m, Instrument::Brass, s.melody(B, 16, 8), {.18f, -.1f, .45f, .04f, .14f, .002f}, .5f);
    lead(m, Instrument::Brass, s.melody(A, 24, 8), br); lead(m, Instrument::Strings, s.melody(A, 24, 8), {.19f, .1f, .5f, .04f, .16f, .005f}, 2);
    return m;
}
static Loop secret(std::string* e) {  // La menor armonica: juego misterioso en puntas de pie
    Score s{.2f, 8, e};
    Loop m(16 * 8 * s.unit);
    auto c = s.chords("Am E Am Dm Am E F E Dm Am E Am Dm Am E Am", 16);
    auto n = s.melody("A4 - C5 - E5 D#5 E5/2  G#4 - B4 - E5/4  A4 - C5 - E5 F5 E5/2  D5 - F5 - A5/4  E5 - C5 - A4 B4 C5/2  B4 - G#4 - E4/4  A4 C5 F5 - E5 - C5/2  B4/2 G#4/2 E4/4 "
                      "F5 - D5 - A4 D5 F5/2  E5 - C5 - A4/4  G#4 B4 D5 - E5 - D5/2  C5/2 B4/2 A4/4  F5 - D5 - A4 D5 F5/2  E5 - C5 - A4/4  G#4 - B4 - D5 - B4/2  A4/4 -/4", 0, 16);
    for (auto& q : n) { pluck(m, q.at, q.f, .4f, .2f, .45f, .8f, .8f); bell(m, q.at, q.f * 2, .035f, -.3f, 1.1f); }
    for (int b = 0; b < 16; b++) {
        pluck(m, s.t(b, 0), near(c[b].root, 104), .38f, -.1f, .25f, .4f, .8f); pluck(m, s.t(b, 4), near(c[b].fifth, 104), .32f, -.1f, .25f, .4f, .8f);
        for (float u : {2.f, 6.f}) { pluck(m, s.t(b, u), near(c[b].third, 208), .15f, -.35f, .3f, .5f, .5f); pluck(m, s.t(b, u), near(c[b].root, 208), .15f, -.35f, .3f, .5f, .5f); shaker(m, s.t(b, u), .025f, .06f, .4f); }
    }
    return m;
}
static Loop win(std::string* e) {  // Do mayor: celebracion
    Score s{.25f, 8, e};
    Loop m(16 * 8 * s.unit);
    auto c = s.chords("C G Am F C F G C F C F G Am F G C", 16);
    auto a = s.melody("G4/2 C5/4 D5/2  D5/3 E5 D5/4  E5/4 C5/2 E5/2  F5/3 E5 D5/2 C5/2  G5/6 E5/2  F5/2 E5/2 D5/2 A4/2  D5/4 G4/2 B4/2  C5/8 ", 0, 8);
    auto b2 = s.melody("A4/4 C5/4  G4/4 C5/4  A4/2 C5/2 F5/4  E5/2 D5/6  E5/4 A4/4  F5/4 C5/4  D5/3 C5 B4/2 G4/2  C5/8", 8, 8);
    lead(m, Instrument::Brass, a, {.26f, -.1f, .5f, .03f, .18f, .002f}); lead(m, Instrument::Strings, a, {.13f, .2f, .5f, .06f, .2f, .004f}, 2);
    lead(m, Instrument::Flute, b2, {.24f, .2f, .5f, .05f, .16f, .005f}); lead(m, Instrument::Strings, b2, {.15f, -.1f, .5f, .08f, .2f, .004f});
    pads(m, s, Instrument::Strings, c, 0, {.085f, 0, .6f, .2f, .4f, .002f}, 196);
    pads(m, s, Instrument::Choir, c, 0, {.055f, 0, .7f, .3f, .4f, .003f}, 262);
    for (int b = 0; b < 16; b++) {
        for (float u : {0.f, 4.f}) sustain(m, Instrument::Bass, s.t(b, u), s.unit * 3.4f, near(u > 0 ? c[b].fifth : c[b].root, 62), {.25f, 0, .1f, .02f, .15f, 0});
        float n[4] = {c[b].root, c[b].third, c[b].fifth, c[b].third};
        for (int i = 0; i < 8; i++) { pluck(m, s.t(b, float(i)), near(n[i % 4], 262), .13f, .4f, .4f, .7f, 1.4f); shaker(m, s.t(b, float(i)), i % 2 ? .022f : .035f, .08f, -.4f); }
        for (float u : {0.f, 3.f, 4.f}) drum(m, s.t(b, u), 66, u == 0 ? .32f : .18f, .4f);
        if (b % 4 == 0) bell(m, s.t(b, 0), pitch("C5"), .09f, .3f, 3);
    }
    return m;
}
static Loop lose(std::string* e) {  // La menor: lamento
    Score s{.42f, 8, e};
    Loop m(8 * 8 * s.unit);
    auto c = s.chords("Am F C E Am Dm E Am", 8);
    lead(m, Instrument::Strings, s.melody("A4/4 C5/2 B4/2  A4/6 F4/2  G4/4 E4/4  G#4/4 B4/4  C5/4 B4/2 A4/2  F4/4 A4/4  G#4/3 A4 B4/4  A4/8", 0, 8), {.24f, .03f, .7f, .22f, .45f, .006f}, .5f);
    pads(m, s, Instrument::Choir, c, 0, {.05f, 0, .8f, 1, 1, .003f}, 220);
    for (int b = 0; b < 8; b++) {
        float n[8] = {near(c[b].root, 104), near(c[b].fifth, 147), near(c[b].root, 208), near(c[b].third, 208), near(c[b].fifth, 294), near(c[b].third, 208), near(c[b].root, 208), near(c[b].fifth, 147)};
        for (int i = 0; i < 8; i++) pluck(m, s.t(b, float(i)), n[i], i ? .17f : .28f, -.2f, .5f, .45f, 3);
        drum(m, s.t(b, 0), 48, .2f, .9f, .1f);
    }
    return m;
}

static Loop forest(std::string* e) {  // Mi dorico, 3/4 lento: arpa y flauta entre los arboles
    Score s{.34f, 6, e};
    Loop m(24 * 6 * s.unit);
    const std::string A = "E4/2 G4 B4/3  A4/3 C#5/3  B4/4 G4/2  F#4/3 D4/3  E4/2 G4 B4/3  D5/3 B4/3  C#5/2 A4 E4/3  F#4/6 ";
    const std::string B = "E5/3 D5 C5/2  B4/4 D5/2  C5/2 A4 E5/3  B4/6  G4/3 C5/3  D5/2 A4 F#4/3  D#5/3 B4/3  F#4/6 ";
    const std::string ca = "Em A Em D Em G A Bm ", cb = "C G Am Em C D B B ";
    auto c = s.chords(ca + cb + ca, 24);
    for (int b = 0; b < 24; b++) {
        float r = near(c[b].root, 82), f = near(c[b].fifth, 123), o = near(c[b].root, 165), t = near(c[b].third, 247), pat[6] = {r, f, o, t, o, f};
        for (int i = 0; i < 6; i++) pluck(m, s.t(b, float(i)) + (i % 2) * .012f, pat[i], i ? .15f : .26f, .3f - i * .1f, .5f, .7f, 3);
        if (b % 4 == 0) bell(m, s.t(b, 3), near(c[b].fifth, 659), .035f, b % 8 ? .5f : -.5f, 3.5f);
        if (b >= 8) drum(m, s.t(b, 0), 52, .13f, .8f, .1f);
    }
    pads(m, s, Instrument::Strings, c, 0, {.07f, 0, .8f, .8f, .8f, .002f}, 165);
    pads(m, s, Instrument::Choir, {c.begin() + 8, c.begin() + 16}, 8, {.045f, 0, .9f, 1, 1, .003f}, 247);
    Voice fl{.24f, -.08f, .7f, .08f, .2f, .006f};
    lead(m, Instrument::Flute, s.melody(A, 0, 8), fl); lead(m, Instrument::Strings, s.melody(B, 8, 8), {.19f, .1f, .7f, .15f, .3f, .005f}); lead(m, Instrument::Flute, s.melody(A, 16, 8), fl);
    for (auto& n : s.melody(A, 16, 8)) pluck(m, n.at, n.f, .2f, .2f, .5f, .85f, 2.2f);
    return m;
}
static Loop beast(std::string* e) {  // Re menor, 6/8 veloz: el Gran Lobo, todo tambores y metales
    Score s{.158f, 6, e};
    Loop m(32 * 6 * s.unit);
    const std::string A = "D4/2 E4 F4/3  A4/2 G4 F4/3  F4/2 D4 Bb4/3  A4/6  D4/2 F4 A4/3  C5/2 A4 F4/3  Bb4/2 A4 G4/3  A4/3 C#5/3 ";
    const std::string B = "D5/3 Bb4/3  A4/4 F4/2  G4/2 Bb4 Eb5/3  D5/6  D5/3 G5/3  F5/3 D5/3  E5/3 C#5/3  A4/6 ";
    const std::string ca = "Dm Dm Bb A Dm F Gm A ", cb = "Gm Dm Eb Dm Gm Bb A A ";
    auto c = s.chords(ca + ca + cb + ca, 32);
    for (int b = 0; b < 32; b++) {
        float r = near(c[b].root, 58), f = near(c[b].fifth, 87), n[6] = {r, r, f, r, r * 2, f};
        for (int i = 0; i < 6; i++) {
            sustain(m, Instrument::Bass, s.t(b, float(i)), s.unit * .65f, n[i], {i % 3 ? .18f : .28f, 0, .08f, .008f, .06f, 0});
            float q[3] = {c[b].root, c[b].fifth, c[b].third};
            sustain(m, Instrument::Strings, s.t(b, float(i)), s.unit * .45f, near(q[i % 3], 165), {.10f, .3f, .3f, .012f, .08f, 0});
        }
        drum(m, s.t(b, 0), 50, .46f, .5f); drum(m, s.t(b, 2), 72, .22f, .25f); drum(m, s.t(b, 3), 58, .36f, .4f); drum(m, s.t(b, 5), 72, .26f, .25f);
        if (b % 2) drum(m, s.t(b, 3), 160, .13f, .15f, 1.5f);
        if (b % 8 == 7) for (int i = 0; i < 6; i++) drum(m, s.t(b, i * .5f + 3), 80 + i * 8.f, .12f + i * .025f, .22f, .6f);
        if (b % 8 == 0) bell(m, s.t(b, 0), pitch("D4"), .13f, 0, 3);
    }
    pads(m, s, Instrument::Choir, {c.begin() + 16, c.begin() + 24}, 16, {.09f, 0, .7f, .12f, .3f, .004f}, 220);
    Voice br{.25f, -.1f, .4f, .025f, .1f, .002f};
    lead(m, Instrument::Brass, s.melody(A, 0, 8), br, .5f); lead(m, Instrument::Brass, s.melody(A, 8, 8), br);
    lead(m, Instrument::Strings, s.melody(B, 16, 8), {.25f, .1f, .5f, .05f, .16f, .005f}); lead(m, Instrument::Brass, s.melody(B, 16, 8), {.15f, -.1f, .4f, .04f, .12f, .002f}, .5f);
    lead(m, Instrument::Brass, s.melody(A, 24, 8), br); lead(m, Instrument::Strings, s.melody(A, 24, 8), {.18f, .15f, .45f, .04f, .14f, .005f}, 2);
    return m;
}

// ------------------------------------------------------------ sala y volumen final
static void reverb(Loop& m) {
    // Ocho ecos realimentados y dos difusores por canal. Se recorre el bucle dos veces para que la cola del final suene al principio.
    auto side = [&](const std::vector<float>& in, std::vector<float>& out, int spread) {
        static const int C[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, A[2] = {556, 341};
        std::vector<float> comb[8], ap[2];
        float lp[8] = {};
        int p[8] = {}, q[2] = {};
        for (int i = 0; i < 8; i++) comb[i].assign(C[i] + spread, 0);
        for (int i = 0; i < 2; i++) ap[i].assign(A[i] + spread, 0);
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < m.n; i++) {
            float x = in[i] * .12f, s = 0;
            for (int k = 0; k < 8; k++) {
                float y = comb[k][p[k]];
                lp[k] = y * .7f + lp[k] * .3f;
                comb[k][p[k]] = x + lp[k] * .84f;
                if (++p[k] == int(comb[k].size())) p[k] = 0;
                s += y;
            }
            for (int k = 0; k < 2; k++) { float y = ap[k][q[k]], z = s + y * .5f; ap[k][q[k]] = z; s = y - z * .5f; if (++q[k] == int(ap[k].size())) q[k] = 0; }
            if (pass) out[i] += s * .9f;
        }
    };
    side(m.wetL, m.l, 0);
    side(m.wetR, m.r, 23);
}

const char* trackName(Track t) {
    static const char* n[] = {"none", "title", "town", "store", "dungeon", "battle", "king", "secret", "win", "lose", "forest", "beast"};
    return n[int(t)];
}

std::vector<int16_t> composeTrack(Track t, std::string* problems) {
    Loop (*make[])(std::string*) = {nullptr, title, town, store, dungeon, battle, king, secret, win, lose, forest, beast};
    if (t <= Track::None || t >= Track::Count) return {};
    Loop m = make[int(t)](problems);
    reverb(m);
    // Mismo volumen medio para todos; los picos se redondean en vez de recortarse.
    double sum = 0;
    for (int i = 0; i < m.n; i++) sum += m.l[i] * m.l[i] + m.r[i] * m.r[i];
    float target = t == Track::Dungeon || t == Track::Lose ? .085f : t == Track::Battle || t == Track::King || t == Track::Beast ? .125f : t == Track::Forest ? .09f : .105f;
    float gain = target / float(std::sqrt(sum / (2.0 * m.n)) + 1e-9);
    std::vector<int16_t> out(size_t(m.n) * 2);
    auto limit = [](float v) { float a = std::fabs(v); if (a > .5f) a = .5f + .4f * std::tanh((a - .5f) / .4f); return int16_t(std::copysign(a, v) * 32767); };
    for (int i = 0; i < m.n; i++) { out[i * 2] = limit(m.l[i] * gain); out[i * 2 + 1] = limit(m.r[i] * gain); }
    return out;
}

std::vector<float> testNote(Instrument i, float f, float seconds) {
    Loop m(seconds + 1);
    if (i == Instrument::Lute) pluck(m, 0, f, .5f, 0, 0, .55f, seconds);
    else if (i == Instrument::Harp) pluck(m, 0, f, .5f, 0, 0, .85f, seconds);
    else if (i == Instrument::Bell) bell(m, 0, f, .5f, 0, seconds);
    else sustain(m, i, 0, seconds * .9f, f, {.5f, 0, 0, .03f, .1f, 0});
    return m.l;
}
