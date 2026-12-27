// Imagen ARGB en memoria + carga/guardado de PNG usando GDI+ (incluido en Windows).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

using u32 = uint32_t;

struct Image {
    int w = 0, h = 0;
    std::vector<u32> px;
    Image() = default;
    Image(int w_, int h_, u32 c = 0) : w(w_), h(h_), px(size_t(w_) * h_, c) {}
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    u32 get(int x, int y) const { return in(x, y) ? px[size_t(y) * w + x] : 0; }
    void set(int x, int y, u32 c) { if (in(x, y)) px[size_t(y) * w + x] = c; }
};

// Mezcla c sobre d (alpha normal). El destino queda opaco si ya lo era.
inline u32 blend(u32 d, u32 c, int a) {
    if (a >= 255) return c | 0xFF000000;
    if (a <= 0) return d;
    int r = ((d >> 16 & 255) * (255 - a) + (c >> 16 & 255) * a) / 255;
    int g = ((d >> 8 & 255) * (255 - a) + (c >> 8 & 255) * a) / 255;
    int b = ((d & 255) * (255 - a) + (c & 255) * a) / 255;
    int da = int(d >> 24);
    int oa = da + (255 - da) * a / 255;
    return u32(oa) << 24 | r << 16 | g << 8 | b;
}

void imagingStart();
void imagingStop();
bool loadPng(const std::string& path, Image& out);
bool savePng(const std::string& path, const Image& img);
