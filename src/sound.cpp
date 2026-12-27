#include "sound.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>

static std::vector<float> bank[int(Sfx::Count)];
static std::vector<int16_t> songs[int(Track::Count)];
static std::atomic<bool> songReady[int(Track::Count)];
static std::atomic<bool> running{false};

// Estado compartido entre el juego y el hilo de audio.
static std::mutex lock;
struct Playing { int sfx; size_t at; };
static std::vector<Playing> effects;
static Track wanted = Track::None;
static bool softer = false;
static int mode = 0;       // 0 todo, 1 solo efectos, 2 silencio
static int startDelay = 0; // cuadros de audio que espera el tema nuevo (deja sonar la fanfarria)
static bool rewind_ = false;

namespace {
struct Note { double at, len, f0, f1, vol; bool noise; };
}

static std::vector<float> render(const std::vector<Note>& notes) {
    double total = 0;
    for (auto& n : notes) total = std::max(total, n.at + n.len);
    std::vector<double> mix(size_t(total * AUDIO_RATE) + 1);
    uint32_t seed = 12345;
    for (auto& n : notes) {
        double phase = 0, held = 0;
        int count = int(n.len * AUDIO_RATE), start = int(n.at * AUDIO_RATE);
        for (int i = 0; i < count; i++) {
            double t = double(i) / count, f = n.f0 + (n.f1 - n.f0) * t;
            phase += f / AUDIO_RATE;
            double v;
            if (n.noise) {
                if (phase >= 1) { phase -= 1; seed = seed * 1664525 + 1013904223; held = (seed >> 16) / 32768.0 - 1; }
                v = held;
            } else v = std::fmod(phase, 1) < .5 ? 1 : -1;
            double attack = std::min(1.0, i / (AUDIO_RATE * .0027));
            mix[start + i] += v * n.vol * attack * (1 - t) * (1 - t);
        }
    }
    return std::vector<float>(mix.begin(), mix.end());
}

static void makeEffects() {
    auto set = [](Sfx s, const std::vector<Note>& n) { bank[int(s)] = render(n); };
    set(Sfx::Select, {{0, .05, 520, 640, .15, false}});
    set(Sfx::Swing, {{0, .16, 9000, 2500, .22, true}});
    set(Sfx::Hit, {{0, .16, 7000, 900, .45, true}, {0, .14, 220, 70, .3, false}});
    set(Sfx::Hurt, {{0, .2, 4000, 500, .45, true}, {0, .22, 160, 50, .35, false}});
    set(Sfx::Dodge, {{0, .22, 3000, 11000, .2, true}});
    set(Sfx::Coin, {{0, .08, 988, 988, .2, false}, {.07, .3, 1319, 1319, .2, false}});
    set(Sfx::Buy, {{0, .08, 523, 523, .2, false}, {.07, .08, 659, 659, .2, false}, {.14, .25, 784, 784, .2, false}});
    set(Sfx::Deny, {{0, .1, 170, 160, .25, false}, {.11, .16, 130, 115, .25, false}});
    set(Sfx::Die, {{0, .5, 420, 60, .25, false}, {.05, .45, 5000, 400, .25, true}});
    set(Sfx::Win, {{0, .18, 523, 523, .2, false}, {.15, .18, 659, 659, .2, false}, {.3, .18, 784, 784, .2, false}, {.45, .9, 1047, 1047, .22, false}, {.45, .9, 659, 659, .14, false}});
    set(Sfx::Lose, {{0, .3, 330, 325, .22, false}, {.28, .3, 294, 288, .22, false}, {.56, .3, 262, 256, .22, false}, {.84, .9, 196, 170, .24, false}});
    set(Sfx::Howl, {{0, .5, 190, 430, .10, false}, {.22, 1.1, 430, 330, .13, false}, {.24, 1.1, 434, 326, .10, false}, {.1, 1.0, 2400, 1500, .05, true}});
    set(Sfx::Block, {{0, .05, 9000, 4000, .3, true}, {0, .22, 1480, 1440, .12, false}, {0, .3, 2210, 2170, .08, false}});
    set(Sfx::Heal, {{0, .12, 523, 523, .1, false}, {.08, .12, 659, 659, .1, false}, {.16, .12, 784, 784, .1, false}, {.24, .35, 1047, 1047, .1, false}});
    set(Sfx::Level, {{0, .12, 392, 392, .17, false}, {.1, .12, 523, 523, .17, false}, {.2, .12, 659, 659, .17, false}, {.3, .5, 784, 784, .18, false}, {.3, .5, 523, 523, .12, false}});
}

void play(Sfx s) {
    if (!running) return;
    std::lock_guard<std::mutex> g(lock);
    if (mode == 2) return;
    if (effects.size() >= 12) effects.erase(effects.begin());
    effects.push_back({int(s), 0});
}
void music(Track t, bool soft) {
    std::lock_guard<std::mutex> g(lock);
    softer = soft;
    if (t == wanted) return;
    wanted = t;
    startDelay = int(AUDIO_RATE * (t == Track::Win ? 1.2 : t == Track::Lose ? 1.6 : 0));
    // Los lugares siguen por donde iban; el resto empieza de cero.
    rewind_ = t != Track::Town && t != Track::Store && t != Track::Dungeon && t != Track::Forest;
}
Track currentMusic() { std::lock_guard<std::mutex> g(lock); return wanted; }
const char* cycleSound() {
    std::lock_guard<std::mutex> g(lock);
    mode = (mode + 1) % 3;
    if (mode == 2) effects.clear();
    return mode == 0 ? "Music and effects on" : mode == 1 ? "Music off" : "Sound off";
}

// ------------------------------------------------------------ mezclador
void mixAudio(int16_t* out, int frames) {
    static float gain[int(Track::Count)] = {};
    static size_t at[int(Track::Count)] = {};
    static float master = 1;
    static std::vector<float> l, r;
    l.assign(frames, 0); r.assign(frames, 0);
    std::lock_guard<std::mutex> g(lock);
    if (rewind_) { if (gain[int(wanted)] < .001f) at[int(wanted)] = 0; rewind_ = false; }
    int wait = std::min(startDelay, frames);
    startDelay -= wait;
    const float up = 1 / (AUDIO_RATE * .5f), down = 1 / (AUDIO_RATE * .7f);
    for (int t = 1; t < int(Track::Count); t++) {
        float goal = t == int(wanted) && mode == 0 && startDelay == 0 ? (softer ? .45f : 1.f) : 0;
        if ((goal == 0 && gain[t] == 0) || !songReady[t]) continue;
        const std::vector<int16_t>& s = songs[t];
        size_t n = s.size() / 2;
        for (int i = goal > 0 && gain[t] == 0 ? wait : 0; i < frames; i++) {
            gain[t] = gain[t] < goal ? std::min(goal, gain[t] + up) : std::max(goal, gain[t] - down);
            float k = std::sin(gain[t] * 1.5707963f) * .75f / 32768;  // cruce a potencia constante
            l[i] += s[at[t] * 2] * k; r[i] += s[at[t] * 2 + 1] * k;
            if (++at[t] == n) at[t] = 0;
        }
    }
    for (auto& e : effects) {
        const std::vector<float>& s = bank[e.sfx];
        for (int i = 0; i < frames && e.at < s.size(); i++, e.at++) { float v = s[e.at] * .85f; l[i] += v; r[i] += v; }
    }
    std::erase_if(effects, [](const Playing& e) { return e.at >= bank[e.sfx].size(); });
    auto limit = [](float v) { float a = std::fabs(v); if (a > .7f) a = .7f + .28f * std::tanh((a - .7f) / .28f); return int16_t(std::copysign(a, v) * 32767); };
    for (int i = 0; i < frames; i++) {
        master = mode == 2 ? std::max(0.f, master - 1 / (AUDIO_RATE * .05f)) : std::min(1.f, master + 1 / (AUDIO_RATE * .05f));
        out[i * 2] = limit(l[i] * master); out[i * 2 + 1] = limit(r[i] * master);
    }
}

// ------------------------------------------------------------ hilos
static std::thread composer, speaker;

static void compose() {
    // El titulo primero, asi suena apenas abre; el resto se prepara mientras tanto.
    for (int t = 1; t < int(Track::Count) && running; t++) { songs[t] = composeTrack(Track(t)); songReady[t] = true; }
}
static void speak() {
    static constexpr int BLOCKS = 5, FRAMES = 448;  // 14 ms cada uno
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = AUDIO_RATE; f.wBitsPerSample = 16;
    f.nBlockAlign = 4; f.nAvgBytesPerSec = AUDIO_RATE * 4;
    HANDLE done = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    std::vector<int16_t> data(BLOCKS * FRAMES * 2);
    while (running) {  // si se desconecta la placa, se vuelve a abrir
        HWAVEOUT dev = nullptr;
        if (waveOutOpen(&dev, WAVE_MAPPER, &f, DWORD_PTR(done), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            for (int i = 0; i < 20 && running; i++) Sleep(100);
            continue;
        }
        WAVEHDR h[BLOCKS] = {};
        bool ok = true;
        for (int i = 0; i < BLOCKS; i++) {
            h[i].lpData = reinterpret_cast<LPSTR>(&data[size_t(i) * FRAMES * 2]);
            h[i].dwBufferLength = FRAMES * 4;
            ok = ok && waveOutPrepareHeader(dev, &h[i], sizeof h[i]) == MMSYSERR_NOERROR;
            h[i].dwFlags |= WHDR_DONE;
        }
        for (int i = 0; ok && running; i = (i + 1) % BLOCKS) {
            int waits = 0;
            while (!(h[i].dwFlags & WHDR_DONE) && running && waits < 40) if (WaitForSingleObject(done, 50) == WAIT_TIMEOUT) waits++;
            if (waits == 40) break;
            if (!running) break;
            h[i].dwFlags &= ~DWORD(WHDR_DONE);
            mixAudio(reinterpret_cast<int16_t*>(h[i].lpData), FRAMES);
            ok = waveOutWrite(dev, &h[i], sizeof h[i]) == MMSYSERR_NOERROR;
        }
        waveOutReset(dev);
        for (auto& b : h) waveOutUnprepareHeader(dev, &b, sizeof b);
        waveOutClose(dev);
        if (running) Sleep(300);
    }
    CloseHandle(done);
}

void soundPrepare() { makeEffects(); running = true; compose(); }
void soundInit() {
    makeEffects();
    running = true;
    composer = std::thread(compose);
    speaker = std::thread(speak);
    SetThreadPriority(HANDLE(speaker.native_handle()), THREAD_PRIORITY_HIGHEST);
    SetThreadPriority(HANDLE(composer.native_handle()), THREAD_PRIORITY_BELOW_NORMAL);
}
void soundStop() {
    running = false;
    if (composer.joinable()) composer.join();
    if (speaker.joinable()) speaker.join();
}
