// Ruido procedural: ruido de valores y su suma en octavas (fbm).
#pragma once
#include <cmath>
#include <cstdint>

inline float hash2(int x, int y, int s = 0) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(s) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65536.f;
}
inline float noise2(float x, float y, int s = 0) {
    int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - i, v = y - j;
    u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    float a = hash2(i, j, s), b = hash2(i + 1, j, s), c = hash2(i, j + 1, s), d = hash2(i + 1, j + 1, s);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
inline float fbm(float x, float y, int octaves, int s = 0) {
    float v = 0, a = .5f, n = 0;
    for (int o = 0; o < octaves; o++) { v += a * noise2(x, y, s + o * 17); n += a; x *= 2.03f; y *= 2.03f; a *= .5f; }
    return v / n;
}
inline float smooth(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}
