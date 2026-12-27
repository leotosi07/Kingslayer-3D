#include "image.h"
#include <windows.h>
#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>

static ULONG_PTR token = 0;

static std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, w.data(), n);
    w.resize(n ? n - 1 : 0);
    return w;
}

void imagingStart() {
    Gdiplus::GdiplusStartupInput in;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
}
void imagingStop() { Gdiplus::GdiplusShutdown(token); }

bool loadPng(const std::string& path, Image& out) {
    Gdiplus::Bitmap bmp(widen(path).c_str());
    if (bmp.GetLastStatus() != Gdiplus::Ok) return false;
    out = Image(bmp.GetWidth(), bmp.GetHeight());
    Gdiplus::BitmapData d;
    Gdiplus::Rect r(0, 0, out.w, out.h);
    if (bmp.LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &d) != Gdiplus::Ok) return false;
    for (int y = 0; y < out.h; y++) {
        const u32* src = reinterpret_cast<const u32*>(static_cast<const char*>(d.Scan0) + y * d.Stride);
        std::copy(src, src + out.w, out.px.begin() + size_t(y) * out.w);
    }
    bmp.UnlockBits(&d);
    return true;
}

bool savePng(const std::string& path, const Image& img) {
    Gdiplus::Bitmap bmp(img.w, img.h, img.w * 4, PixelFormat32bppARGB,
                        reinterpret_cast<BYTE*>(const_cast<u32*>(img.px.data())));
    // CLSID fijo del codificador PNG de GDI+
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return bmp.Save(widen(path).c_str(), &png, nullptr) == Gdiplus::Ok;
}
