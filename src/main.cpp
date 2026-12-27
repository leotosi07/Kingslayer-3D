// Ventana de Windows: teclado, mouse, escalado y reloj del juego.
#include "game.h"
#include "sound.h"
#include <mmsystem.h>
#include <windowsx.h>
#include <algorithm>
#include <random>

static Input input;
static bool running = true;
static WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT), 0, 0, {}, {}, {}};

static RECT viewport(HWND w) {
    RECT r;
    GetClientRect(w, &r);
    double k = std::min(r.right / double(Canvas::W), r.bottom / double(Canvas::H));
    if (k >= 1) k = std::floor(k * 2) / 2;  // pasos de medio pixel para que se vea parejo
    int cw = int(Canvas::W * k), ch = int(Canvas::H * k), x = (r.right - cw) / 2, y = (r.bottom - ch) / 2;
    return {x, y, x + cw, y + ch};
}

static void present(HWND w, HDC dc, Canvas& c) {
    RECT r, v = viewport(w);
    GetClientRect(w, &r);
    HBRUSH black = HBRUSH(GetStockObject(BLACK_BRUSH));
    for (RECT b : {RECT{0, 0, r.right, v.top}, RECT{0, v.bottom, r.right, r.bottom}, RECT{0, v.top, v.left, v.bottom}, RECT{v.right, v.top, r.right, v.bottom}})
        FillRect(dc, &b, black);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, v.left, v.top, v.right - v.left, v.bottom - v.top, c.hdc(), 0, 0, Canvas::W, Canvas::H, SRCCOPY);
}

static void toggleFullscreen(HWND w) {
    LONG style = GetWindowLongA(w, GWL_STYLE);
    if (style & WS_OVERLAPPEDWINDOW) {
        MONITORINFO m{};
        m.cbSize = sizeof m;
        GetWindowPlacement(w, &placement);
        GetMonitorInfoA(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m);
        SetWindowLongA(w, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(w, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left,
                     m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongA(w, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(w, &placement);
        SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    auto mouse = [&] {
        RECT v = viewport(w);
        input.mx = (GET_X_LPARAM(b) - v.left) * Canvas::W / std::max(1L, v.right - v.left);
        input.my = (GET_Y_LPARAM(b) - v.top) * Canvas::H / std::max(1L, v.bottom - v.top);
    };
    switch (m) {
    case WM_KEYDOWN:
        if (a < 256) {
            if (!(b & (1 << 30))) input.hit[a] = true;
            input.down[a] = true;
        }
        if (a == VK_F11 && !(b & (1 << 30))) toggleFullscreen(w);
        return 0;
    case WM_KEYUP: if (a < 256) input.down[a] = false; return 0;
    case WM_CHAR: input.text += char(a); return 0;
    case WM_MOUSEMOVE: mouse(); input.moved = true; return 0;
    case WM_LBUTTONDOWN: mouse(); input.click = true; return 0;
    case WM_KILLFOCUS: std::fill(std::begin(input.down), std::end(input.down), false); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: running = false; PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(w, m, a, b);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    SetProcessDPIAware();
    imagingStart();
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir(exe);
    dir.resize(dir.find_last_of("\\/"));
    {
        Canvas canvas;
        Game game(dir + "/assets", dir + "/saves.txt", std::random_device{}());
        if (!game.error.empty()) {
            MessageBoxA(nullptr, ("Missing sprites in the assets folder:\n" + game.error).c_str(), "King Slayer", MB_ICONERROR);
            return 1;
        }
        soundInit();
        WNDCLASSA wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        wc.lpszClassName = "KingSlayer";
        RegisterClassA(&wc);
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        int k = std::max(1, std::min(int((work.right - work.left) * .92) / Canvas::W, int((work.bottom - work.top) * .92) / Canvas::H));
        RECT r{0, 0, Canvas::W * k, Canvas::H * k};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        int ww = r.right - r.left, wh = r.bottom - r.top;
        HWND w = CreateWindowA("KingSlayer", "King Slayer", WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - ww) / 2,
                               work.top + (work.bottom - work.top - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
        ShowWindow(w, SW_SHOW);
        HDC dc = GetDC(w);
        timeBeginPeriod(1);
        LARGE_INTEGER freq, last, now;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&last);
        double lag = 0;
        const double step = 1 / 60.0;
        while (running) {
            MSG msg;
            while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
            if (!running) break;
            QueryPerformanceCounter(&now);
            lag = std::min(.1, lag + double(now.QuadPart - last.QuadPart) / freq.QuadPart);
            last = now;
            bool drawn = false;
            while (lag >= step) {
                game.tick(input, canvas);
                std::fill(std::begin(input.hit), std::end(input.hit), false);
                input.click = input.moved = false;
                input.text.clear();
                lag -= step;
                drawn = true;
            }
            if (drawn) present(w, dc, canvas);
            if (game.quit) DestroyWindow(w);
            Sleep(1);
        }
        soundStop();
        timeEndPeriod(1);
    }
    imagingStop();
    return 0;
}
