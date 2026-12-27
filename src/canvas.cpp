#include "canvas.h"
#include <algorithm>

Canvas::Canvas() {
    dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    px = static_cast<u32*>(bits);
    SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    auto font = [](int h, int weight, const char* name) {
        return CreateFontA(h, 0, 0, 0, weight, 0, 0, 0, ANSI_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, name);
    };
    fonts[Small] = font(13, FW_NORMAL, "MS Sans Serif");
    fonts[Bold] = font(13, FW_BOLD, "MS Sans Serif");
    fonts[Title] = font(24, FW_BOLD, "Georgia");
}
Canvas::~Canvas() {
    DeleteDC(dc);
    DeleteObject(bmp);
    for (HFONT f : fonts) DeleteObject(f);
}

void Canvas::clear(u32 c) { std::fill(px, px + W * H, c); }

void Canvas::rect(int x, int y, int w, int h, u32 c, int alpha) {
    int x1 = std::min(W, x + w), y1 = std::min(H, y + h);
    x = std::max(0, x); y = std::max(0, y);
    for (int j = y; j < y1; j++) for (int i = x; i < x1; i++) px[j * W + i] = blend(px[j * W + i], c, alpha);
}
void Canvas::frame(int x, int y, int w, int h, u32 fill, u32 border, int alpha) {
    rect(x + 1, y + 1, w - 2, h - 2, fill, alpha);
    rect(x + 1, y, w - 2, 1, border); rect(x + 1, y + h - 1, w - 2, 1, border);
    rect(x, y + 1, 1, h - 2, border); rect(x + w - 1, y + 1, 1, h - 2, border);
}

void Canvas::sprite(const Image& s, int sx, int sy, int w, int h, int dx, int dy, bool flip, int flash, int alpha) {
    for (int j = std::max(0, -dy); j < h && dy + j < H; j++)
        for (int i = std::max(0, -dx); i < w && dx + i < W; i++) {
            u32 c = s.get(sx + (flip ? w - 1 - i : i), sy + j);
            int a = int(c >> 24) * alpha / 255;
            if (!a) continue;
            if (flash) c = blend(c, 0xFFFFFFFF, flash);
            u32& d = px[(dy + j) * W + dx + i];
            d = blend(d, c, a);
        }
}

int Canvas::textWidth(const std::string& s, Font f) {
    SelectObject(dc, fonts[f]);
    SIZE z{};
    GetTextExtentPoint32A(dc, s.data(), int(s.size()), &z);
    return z.cx;
}
void Canvas::text(int x, int y, const std::string& s, u32 c, Font f, int align) {
    if (align) { int w = textWidth(s, f); x -= align == 1 ? w / 2 : w; }
    SelectObject(dc, fonts[f]);
    SetTextColor(dc, RGB(18, 13, 28));
    TextOutA(dc, x + 1, y + 1, s.data(), int(s.size()));
    SetTextColor(dc, RGB(c >> 16 & 255, c >> 8 & 255, c & 255));
    TextOutA(dc, x, y, s.data(), int(s.size()));
    GdiFlush();
}
std::vector<std::string> Canvas::wrap(const std::string& s, int width) {
    std::vector<std::string> out;
    std::string cur;
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find(' ', i);
        if (e == std::string::npos) e = s.size();
        std::string word = s.substr(i, e - i), next = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && textWidth(next) > width) { out.push_back(cur); cur = word; } else cur = next;
        i = e + 1;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
int Canvas::paragraph(int x, int y, int width, const std::string& s, u32 c, size_t maxChars) {
    for (auto& l : wrap(s, width)) {
        text(x, y, l.substr(0, maxChars), c);
        maxChars -= std::min(maxChars, l.size());
        y += 13;
    }
    return y;
}

Image Canvas::copy() {
    GdiFlush();
    Image o(W, H);
    for (int i = 0; i < W * H; i++) o.px[i] = px[i] | 0xFF000000;
    return o;
}
