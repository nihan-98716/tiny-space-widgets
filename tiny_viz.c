#define UNICODE
#define _UNICODE
#define COBJMACROS
#define CINTERFACE
#include <windows.h>
#include <mmdeviceapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

static const GUID MY_CLSID_MMDeviceEnumerator = {0xBCDE0395,0xE52F,0x467C,{0x8E,0x3D,0xC4,0x57,0x92,0x91,0x69,0x2E}};
static const GUID MY_IID_IMMDeviceEnumerator = {0xA95664D2,0x9614,0x4F35,{0xA7,0x46,0xDE,0x8D,0xB6,0x36,0x17,0xE6}};
static const GUID MY_IID_IAudioMeterInformation = {0xC02216F6,0x8C67,0x4B5B,{0x9D,0x00,0xD0,0x08,0xE7,0x3E,0x00,0x64}};
typedef struct MyMeter MyMeter;
typedef struct MyMeterVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(MyMeter*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(MyMeter*);
    ULONG   (STDMETHODCALLTYPE *Release)(MyMeter*);
    HRESULT (STDMETHODCALLTYPE *GetPeakValue)(MyMeter*, float*);
} MyMeterVtbl;
struct MyMeter { MyMeterVtbl *lpVtbl; };

#define TIMER_TICK 1
#define BARS       18

enum { IDM_MODE_BARS = 1001, IDM_MODE_MIRROR = 1002, IDM_SIZE_UP = 1003, IDM_SIZE_DOWN = 1004, IDM_EXIT = 1005 };

static HWND g_hwnd = NULL;
static int g_x = 0, g_y = 0, g_w = 0, g_h = 0;
static float g_dpiScale = 1.0f, g_userScale = 1.0f, g_t = 0.0f;
static float g_val[BARS];
static int g_mode = 0;
static MyMeter *g_meter = NULL;

static int S(int px) { return (int)roundf((float)px * g_dpiScale * g_userScale); }

static void UpdateVizSize(void) {
    g_w = S(180); g_h = S(48);
    if (g_hwnd) SetWindowPos(g_hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void InitAudioMeter(void) {
    CoInitialize(NULL);
    IMMDeviceEnumerator *en = NULL;
    if (CoCreateInstance(&MY_CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &MY_IID_IMMDeviceEnumerator, (void**)&en) == S_OK && en) {
        IMMDevice *dev = NULL;
        if (en->lpVtbl->GetDefaultAudioEndpoint(en, eRender, eMultimedia, &dev) == S_OK && dev) {
            dev->lpVtbl->Activate(dev, &MY_IID_IAudioMeterInformation, CLSCTX_ALL, NULL, (void**)&g_meter);
            dev->lpVtbl->Release(dev);
        }
        en->lpVtbl->Release(en);
    }
}

static void InitDPI(void) {
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        typedef BOOL (WINAPI *PFN)(HANDLE);
        PFN p = (PFN)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        if (p) p((HANDLE)-4); else SetProcessDPIAware();
    }
    HDC dc = GetDC(NULL);
    g_dpiScale = (float)GetDeviceCaps(dc, LOGPIXELSX) / 96.0f;
    if (g_dpiScale < 1.0f) g_dpiScale = 1.0f;
    ReleaseDC(NULL, dc);
    g_w = S(180); g_h = S(48);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_x = (sw - g_w) / 2;
    g_y = sh - g_h - S(26);
}

static inline void BlendPx(DWORD *buf, int x, int y, BYTE r, BYTE g, BYTE b, float a) {
    if (x < 0 || x >= g_w || y < 0 || y >= g_h) return;
    BYTE aa = (BYTE)(fminf(1.0f, a) * 255.0f);
    buf[y * g_w + x] = ((DWORD)aa << 24) | ((DWORD)((r * aa)/255) << 16) | ((DWORD)((g * aa)/255) << 8) | (DWORD)((b * aa)/255);
}

static void RenderViz(void) {
    if (!g_hwnd) return;
    float peak = 0.0f;
    if (g_meter) g_meter->lpVtbl->GetPeakValue(g_meter, &peak);
    if (peak < 0.008f) peak = 0.0f;

    HDC screenDC = GetDC(NULL), memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = g_w; bmi.bmiHeader.biHeight = -g_h;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    ZeroMemory(bits, (size_t)g_w * (size_t)g_h * 4);
    for (int i = 0; i < g_w * g_h; i++) bits[i] = 0x01000000;

    int bw = S(4), gap = S(5);
    int ox = (g_w - (BARS * (bw + gap) - gap)) / 2;
    for (int i = 0; i < BARS; i++) {
        float shape = 0.55f + 0.45f * sinf(g_t * 5.0f + i * 0.65f);
        float center = 1.0f - fabsf(((float)i / (float)(BARS - 1)) * 2.0f - 1.0f) * 0.45f;
        float target = (peak > 0.0f) ? fminf(1.0f, peak * 1.45f * shape * center) : 0.0f;
        g_val[i] += (target - g_val[i]) * (target > g_val[i] ? 0.55f : 0.18f);
        int bh = (int)(g_val[i] * (float)(g_h - S(8)));
        if (bh < S(2)) bh = S(2);
        int x0 = ox + i * (bw + gap);
        int y0 = (g_mode == 1) ? ((g_h - bh) / 2) : (g_h - S(4) - bh);
        for (int y = y0; y < y0 + bh; y++) {
            float f = (float)(y - y0) / (float)bh;
            BYTE rr = (BYTE)(56 + (1.0f - f) * 160);
            BYTE gg = (BYTE)(189 + (1.0f - f) * 60);
            BYTE bb = 248;
            for (int x = x0; x < x0 + bw; x++) BlendPx(bits, x, y, rr, gg, bb, peak > 0.0f ? 0.9f : 0.35f);
        }
    }

    POINT ptSrc = {0, 0}; SIZE winSz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(memDC, oldBmp); DeleteObject(bmp); DeleteDC(memDC); ReleaseDC(NULL, screenDC);
}

static LRESULT CALLBACK VizProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCHITTEST: return HTCAPTION;
        case WM_NCRBUTTONUP:
        case WM_RBUTTONUP: {
            POINT pt; GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING | (g_mode == 0 ? MF_CHECKED : 0), IDM_MODE_BARS, L"Bottom Bars");
            AppendMenuW(m, MF_STRING | (g_mode == 1 ? MF_CHECKED : 0), IDM_MODE_MIRROR, L"Mirror Wave");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
            AppendMenuW(m, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
            SetForegroundWindow(hwnd); TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL); DestroyMenu(m);
            return 0;
        }
        case WM_TIMER: if (wp == TIMER_TICK) { g_t += 0.05f; RenderViz(); } return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == IDM_MODE_BARS) g_mode = 0;
            else if (LOWORD(wp) == IDM_MODE_MIRROR) g_mode = 1;
            else if (LOWORD(wp) == IDM_SIZE_UP) { if (g_userScale < 2.2f) g_userScale += 0.15f; UpdateVizSize(); RenderViz(); }
            else if (LOWORD(wp) == IDM_SIZE_DOWN) { if (g_userScale > 0.7f) g_userScale -= 0.15f; UpdateVizSize(); RenderViz(); }
            else if (LOWORD(wp) == IDM_EXIT) PostQuitMessage(0);
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    InitDPI(); InitAudioMeter();
    WNDCLASSW wc = {0}; wc.lpfnWndProc = VizProc; wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"TinyVizWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_hwnd = CreateWindowExW(exStyle, L"TinyVizWnd", L"TinyViz", WS_POPUP, g_x, g_y, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);
    SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    RenderViz();
    SetTimer(g_hwnd, TIMER_TICK, 33, NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_meter) g_meter->lpVtbl->Release(g_meter);
    CoUninitialize();
    return 0;
}
