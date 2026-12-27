// Mide la musica sin escucharla: partituras completas, afinacion, volumen, picos, silencios, union del bucle y mezcla.
// Uso: test_music [carpeta]  -> con carpeta guarda ademas cada tema en WAV.
#include "../src/sound.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>

static int bad = 0;
static void check(bool ok, const char* what, const char* who) { if (!ok) { printf("  FALLO %s: %s\n", who, what); bad++; } }

static float frequency(const std::vector<float>& s, float expected) {  // autocorrelacion con interpolacion
    int from = AUDIO_RATE / 5, len = AUDIO_RATE / 4;
    auto corr = [&](int lag) { double c = 0, e = 0, f = 0; for (int i = from; i < from + len; i++) { c += s[i] * s[i + lag]; e += s[i] * s[i]; f += s[i + lag] * s[i + lag]; } return c / std::sqrt(e * f + 1e-20); };
    // varios periodos juntos dan mas precision
    int periods = std::max(1, int(expected / 60)), mid = int(AUDIO_RATE / expected * periods), best = mid;
    int w = std::max(2, int(AUDIO_RATE / expected * .45f));
    double top = -9;
    for (int l = mid - w; l <= mid + w; l++) if (double c = corr(l); c > top) { top = c; best = l; }
    double a = corr(best - 1), b = corr(best + 1), d = (a - b) / (2 * (a - 2 * top + b));
    return float(AUDIO_RATE * periods / (best + d));
}
static void saveWav(const std::string& path, const std::vector<int16_t>& s) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    uint32_t bytes = uint32_t(s.size() * 2), h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, uint32_t(AUDIO_RATE), uint32_t(AUDIO_RATE) * 4, 0x00100004, 0x61746164, bytes};
    fwrite(h, 1, 44, f); fwrite(s.data(), 2, s.size(), f); fclose(f);
}

int main(int argc, char** argv) {
    const char* names[] = {"laud", "arpa", "flauta", "cuerdas", "coro", "trompa", "bajo", "campana"};
    for (int i = 0; i < int(Instrument::Count); i++) {
        printf("%-8s", names[i]);
        for (float f : {82.41f, 146.83f, 293.66f, 440.f, 880.f}) {
            if ((i == int(Instrument::Bass) && f > 200) || (i == int(Instrument::Bell) && f < 200)) continue;
            float cents = 1200 * std::log2(frequency(testNote(Instrument(i), f, 1.5f), f) / f);
            printf(" %6.1f", cents);
            check(std::fabs(cents) < 9, "desafinado (cents)", names[i]);
        }
        printf("\n");
    }
    // Control: una nota corrida a proposito 17 cents tiene que detectarse.
    float shifted = 1200 * std::log2(frequency(testNote(Instrument::Flute, 444.4f, 1.5f), 440) / 440);
    check(std::fabs(shifted - 17.2f) < 1.5f, "el medidor no detecta desafinacion", "control");
    struct Result { std::vector<int16_t> s; std::string problems; double ms; };
    std::vector<std::future<Result>> work;
    for (int t = 1; t < int(Track::Count); t++) work.push_back(std::async(std::launch::async, [t] {
        Result r;
        auto a = std::chrono::steady_clock::now();
        r.s = composeTrack(Track(t), &r.problems);
        r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        return r;
    }));
    printf("tema      seg    ms  volumen  pico  >0.8  minimo  union/max  izq-der\n");
    for (int t = 1; t < int(Track::Count); t++) {
        Result r = work[t - 1].get();
        const char* n = trackName(Track(t));
        int c = int(r.s.size() / 2), hot = 0, peak = 0, step = 0, win = AUDIO_RATE / 2;
        double sl = 0, sr = 0, quiet = 9, dc = 0;
        for (int i = 0; i < c; i++) {
            int l = r.s[i * 2], q = r.s[i * 2 + 1];
            peak = std::max({peak, std::abs(l), std::abs(q)}); hot += std::abs(l) > 26214 || std::abs(q) > 26214;
            if (i) step = std::max(step, std::abs(l - r.s[i * 2 - 2]));
            sl += double(l) * l; sr += double(q) * q; dc += l;
        }
        for (int i = 0; i + win <= c; i += win) { double e = 0; for (int k = i; k < i + win; k++) e += double(r.s[k * 2]) * r.s[k * 2]; quiet = std::min(quiet, std::sqrt(e / win) / 32768); }
        int seam = std::abs(r.s[0] - r.s[size_t(c - 1) * 2]);
        double rms = std::sqrt((sl + sr) / (2.0 * c)) / 32768, bal = 10 * std::log10(sl / sr);
        printf("%-8s %5.1f %5.0f   %.3f   %.2f  %.2f%%  %.4f  %5d/%-5d %+.1f dB\n", n, double(c) / AUDIO_RATE, r.ms, rms, peak / 32768., 100. * hot / c, quiet, seam, step, bal);
        check(r.problems.empty(), r.problems.c_str(), n);
        check(peak < 30500, "satura", n);
        check(hot < c / 200, "demasiado comprimido", n);
        check(rms > .06 && rms < .14, "volumen fuera de rango", n);
        check(seam <= step, "chasquido en la union", n);
        check(step < 15000, "ataque aspero", n);
        check(quiet > .003, "hay un hueco en silencio", n);
        check(std::fabs(bal) < 2.5, "desbalance izquierda/derecha", n);
        check(std::fabs(dc / c) < 200, "corrimiento de continua", n);
        if (argc > 1) saveWav(std::string(argv[1]) + "/" + n + ".wav", r.s);
    }
    // Mezclador: cruce entre zonas, efectos encima y modos de sonido.
    soundPrepare();
    std::vector<int16_t> b(1024 * 2);
    auto run = [&](double seconds) { double e = 0; int blocks = int(seconds * AUDIO_RATE / 1024), top = 0; for (int i = 0; i < blocks; i++) { mixAudio(b.data(), 1024); for (int16_t v : b) { e += double(v) * v; top = std::max(top, std::abs(v)); } } check(top < 32600, "la mezcla satura", "mezclador"); return std::sqrt(e / std::max(1, blocks) / 2048) / 32768; };
    music(Track::Town); double full = run(4);
    music(Track::Town, true); run(1); double soft = run(4);
    music(Track::King); double cross = run(1);
    for (int i = 0; i < 12; i++) { play(Sfx::Hit); play(Sfx::Hurt); } run(1);
    cycleSound(); run(1.5); double fxOnly = run(.5); play(Sfx::Coin); double coin = run(.4);
    cycleSound(); run(.2); play(Sfx::Coin); double off = run(.5);
    cycleSound(); double on = run(2);
    music(Track::None); run(1); double none = run(1);
    printf("mezcla: normal %.3f, con menu %.3f, cruce %.3f, solo efectos %.4f/%.3f, silencio %.4f, vuelve %.3f, sin tema %.4f\n", full, soft, cross, fxOnly, coin, off, on, none);
    check(soft < full * .85 && soft > full * .3, "no baja con el menu", "mezclador");
    check(cross > .03, "corte en el cruce", "mezclador");
    check(fxOnly == 0 && coin > .01, "modo solo efectos", "mezclador");
    check(off == 0 && none == 0 && on > .02, "modo silencio", "mezclador");
    soundStop();
    printf(bad ? "%d errores\n" : "Musica sin errores\n", bad);
    return bad != 0;
}
