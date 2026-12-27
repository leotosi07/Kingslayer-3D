// Lienzo de 480x270 donde se dibuja todo; la ventana lo agranda sin perder los pixeles.
#pragma once
#include "image.h"
#include <windows.h>

class Canvas {
public:
    static constexpr int W = 480, H = 270;
    enum Font { Small, Bold, Title };
    Canvas();
    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void clear(u32 c);
    void rect(int x, int y, int w, int h, u32 c, int alpha = 255);
    void frame(int x, int y, int w, int h, u32 fill, u32 border, int alpha = 255);
    // Dibuja un recorte de la imagen. flash > 0 lo pinta de blanco (golpes).
    void sprite(const Image& s, int sx, int sy, int w, int h, int dx, int dy, bool flip = false, int flash = 0, int alpha = 255);
    void pixel(int x, int y, u32 c, int alpha = 255) { if (x >= 0 && y >= 0 && x < W && y < H) px[y * W + x] = blend(px[y * W + x], c, alpha); }

    int textWidth(const std::string& s, Font f = Small);
    void text(int x, int y, const std::string& s, u32 c, Font f = Small, int align = 0);  // align: 0 izq, 1 centro, 2 der
    std::vector<std::string> wrap(const std::string& s, int width);
    int paragraph(int x, int y, int width, const std::string& s, u32 c, size_t maxChars = size_t(-1));

    HDC hdc() const { return dc; }
    u32* data() { GdiFlush(); return px; }
    Image copy();

private:
    HDC dc;
    HBITMAP bmp;
    HFONT fonts[3];
    u32* px = nullptr;
};
