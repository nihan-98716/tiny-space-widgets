#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

#define TIMER_TICK 1

enum { IDM_SIZE_UP = 1001, IDM_SIZE_DOWN = 1002, IDM_LOCK_POS = 1003, IDM_EXIT = 1004 };

static HWND g_hwnd = NULL;
static int g_x = 0, g_y = 0, g_w = 0, g_h = 0;
static float g_dpiScale = 1.0f, g_userScale = 1.0f;
static BOOL g_locked = FALSE;
static wchar_t g_exeDir[MAX_PATH], g_iniPath[MAX_PATH];
static HFONT g_fLbl = NULL, g_fVal = NULL;

static ULONGLONG g_pIdle = 0, g_pKern = 0, g_pUser = 0;
static int g_cpuPct = 0, g_ramPct = 0, g_gpuPct = -1, g_gpuTemp = -1;
static double g_ramUsedGB = 0.0, g_ramTotalGB = 0.0;

typedef struct { unsigned int gpu; unsigned int mem; } NvmlUtil;
typedef int (*PFN_nvmlInit_v2)(void);
typedef int (*PFN_nvmlGetDev)(unsigned int, void**);
typedef int (*PFN_nvmlGetTemp)(void*, int, unsigned int*);
typedef int (*PFN_nvmlGetUtil)(void*, NvmlUtil*);
static void *g_nvmlDev = NULL;
static PFN_nvmlGetTemp pNvmlTemp = NULL;
static PFN_nvmlGetUtil pNvmlUtil = NULL;

static int S(int px) { return (int)roundf((float)px * g_dpiScale * g_userScale); }

static void RebuildFonts(void) {
    if (g_fLbl) DeleteObject(g_fLbl);
    if (g_fVal) DeleteObject(g_fVal);
    g_fLbl = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fVal = CreateFontW(S(13), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH, L"JetBrains Mono");
    g_w = S(240); g_h = S(130);
    if (g_hwnd) SetWindowPos(g_hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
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
    g_w = S(210); g_h = S(112);
}

static void InitPaths(void) {
    DWORD len = GetModuleFileNameW(NULL, g_exeDir, MAX_PATH);
    while (len > 0 && g_exeDir[len - 1] != L'\\') len--;
    g_exeDir[len] = L'\0';
    swprintf(g_iniPath, MAX_PATH, L"%stiny_metrics.ini", g_exeDir);
}

static void InitNVML(void) {
    HMODULE m = LoadLibraryW(L"nvml.dll");
    if (!m) return;
    PFN_nvmlInit_v2 pInit = (PFN_nvmlInit_v2)GetProcAddress(m, "nvmlInit_v2");
    PFN_nvmlGetDev pDev = (PFN_nvmlGetDev)GetProcAddress(m, "nvmlDeviceGetHandleByIndex_v2");
    pNvmlTemp = (PFN_nvmlGetTemp)GetProcAddress(m, "nvmlDeviceGetTemperature");
    pNvmlUtil = (PFN_nvmlGetUtil)GetProcAddress(m, "nvmlDeviceGetUtilizationRates");
    if (pInit && pDev && pInit() == 0) pDev(0, &g_nvmlDev);
}

static ULONGLONG FT(FILETIME ft) { return (((ULONGLONG)ft.dwHighDateTime) << 32) | ft.dwLowDateTime; }

static void UpdateMetrics(void) {
    FILETIME fi, fk, fu;
    if (GetSystemTimes(&fi, &fk, &fu)) {
        ULONGLONG i = FT(fi), k = FT(fk), u = FT(fu);
        if (g_pKern || g_pUser) {
            ULONGLONG dt = (k - g_pKern) + (u - g_pUser);
            if (dt > 0) g_cpuPct = (int)(100 - ((i - g_pIdle) * 100) / dt);
        }
        g_pIdle = i; g_pKern = k; g_pUser = u;
    }
    MEMORYSTATUSEX ms = { sizeof(ms) };
    if (GlobalMemoryStatusEx(&ms)) {
        g_ramPct = (int)ms.dwMemoryLoad;
        g_ramTotalGB = (double)ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
        g_ramUsedGB = (double)(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
    }
    if (g_nvmlDev) {
        unsigned int t = 0; NvmlUtil u = {0};
        if (pNvmlTemp && pNvmlTemp(g_nvmlDev, 0, &t) == 0) g_gpuTemp = (int)t;
        if (pNvmlUtil && pNvmlUtil(g_nvmlDev, &u) == 0) g_gpuPct = (int)u.gpu;
    }
}

static void FinalizeAlpha(DWORD *px, int count) {
    for (int i = 0; i < count; i++) {
        DWORD c = px[i];
        if (c == 0) { px[i] = 0x01000000; continue; }
        BYTE r = (BYTE)((c >> 16) & 0xFF), g = (BYTE)((c >> 8) & 0xFF), b = (BYTE)(c & 0xFF);
        BYTE a = r > g ? (r > b ? r : b) : (g > b ? g : b);
        if (a < 1) a = 1;
        px[i] = ((DWORD)a << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
    }
}

static void RenderMetrics(void) {
    if (!g_hwnd) return;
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
    SetBkMode(memDC, TRANSPARENT);

    SelectObject(memDC, g_fLbl);
    SetTextColor(memDC, RGB(56, 189, 248));
    TextOutW(memDC, S(8), S(4), L"SYSTEM", 6);
    HPEN lp = CreatePen(PS_SOLID, S(1), RGB(71, 85, 105));
    SelectObject(memDC, lp); MoveToEx(memDC, S(8), S(24), NULL); LineTo(memDC, g_w - S(8), S(24)); DeleteObject(lp);

    const wchar_t *labels[3] = { L"CPU", L"GPU", L"RAM" };
    int pcts[3] = { g_cpuPct, g_gpuPct >= 0 ? g_gpuPct : 0, g_ramPct };
    wchar_t vals[3][32];
    swprintf(vals[0], 32, L"%2d%%   --\x00B0" L"C", g_cpuPct);
    if (g_gpuPct >= 0 && g_gpuTemp >= 0) swprintf(vals[1], 32, L"%2d%%   %d\x00B0" L"C", g_gpuPct, g_gpuTemp);
    else wcscpy(vals[1], L"--%   --\x00B0" L"C");
    swprintf(vals[2], 32, L"%.1f/%.1fG  %2d%%", g_ramUsedGB, g_ramTotalGB, g_ramPct);

    HBRUSH brTrack = CreateSolidBrush(RGB(51, 65, 85));
    HBRUSH brFill  = CreateSolidBrush(RGB(56, 189, 248));
    for (int i = 0; i < 3; i++) {
        int y = S(34) + i * S(30);
        SelectObject(memDC, g_fLbl); SetTextColor(memDC, RGB(148, 163, 184));
        TextOutW(memDC, S(8), y, labels[i], 3);
        SelectObject(memDC, g_fVal); SetTextColor(memDC, RGB(248, 250, 252));
        SIZE vsz = {0}; GetTextExtentPoint32W(memDC, vals[i], (int)wcslen(vals[i]), &vsz);
        TextOutW(memDC, g_w - S(10) - vsz.cx, y, vals[i], (int)wcslen(vals[i]));
        // Hairline progress bar
        int bx = S(8), by = y + S(19), bw = g_w - S(18), bh = S(2) < 1 ? 1 : S(2);
        RECT tr = { bx, by, bx + bw, by + bh };
        FillRect(memDC, &tr, brTrack);
        int fw = (bw * (pcts[i] > 100 ? 100 : (pcts[i] < 0 ? 0 : pcts[i]))) / 100;
        if (fw > 0) { RECT fr = { bx, by, bx + fw, by + bh }; FillRect(memDC, &fr, brFill); }
    }
    DeleteObject(brTrack); DeleteObject(brFill);

    FinalizeAlpha(bits, g_w * g_h);
    POINT ptSrc = {0, 0}; SIZE winSz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(memDC, oldBmp); DeleteObject(bmp); DeleteDC(memDC); ReleaseDC(NULL, screenDC);
}

static LRESULT CALLBACK MetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCHITTEST: return g_locked ? HTCLIENT : HTCAPTION;
        case WM_NCRBUTTONUP:
        case WM_RBUTTONUP: {
            POINT pt; GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
            AppendMenuW(m, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING | (g_locked ? MF_CHECKED : 0), IDM_LOCK_POS, L"Lock Position");
            AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
            SetForegroundWindow(hwnd); TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL); DestroyMenu(m);
            return 0;
        }
        case WM_MOVE: { RECT rc; GetWindowRect(hwnd, &rc); g_x = rc.left; g_y = rc.top; return 0; }
        case WM_TIMER: if (wp == TIMER_TICK) { UpdateMetrics(); RenderMetrics(); } return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == IDM_SIZE_UP) { if (g_userScale < 2.0f) g_userScale += 0.15f; RebuildFonts(); RenderMetrics(); }
            else if (LOWORD(wp) == IDM_SIZE_DOWN) { if (g_userScale > 0.7f) g_userScale -= 0.15f; RebuildFonts(); RenderMetrics(); }
            else if (LOWORD(wp) == IDM_LOCK_POS) g_locked = !g_locked;
            else if (LOWORD(wp) == IDM_EXIT) PostQuitMessage(0);
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    InitDPI(); InitPaths(); InitNVML();
    int sw = GetSystemMetrics(SM_CXSCREEN);
    g_x = sw - g_w - S(30); g_y = S(62);

    wchar_t p1[MAX_PATH], p2[MAX_PATH];
    swprintf(p1, MAX_PATH, L"%sfonts\\SpaceGrotesk.ttf", g_exeDir);
    swprintf(p2, MAX_PATH, L"%sfonts\\JetBrainsMono-Medium.ttf", g_exeDir);
    AddFontResourceExW(p1, FR_PRIVATE, NULL);
    AddFontResourceExW(p2, FR_PRIVATE, NULL);
    g_fLbl = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fVal = CreateFontW(S(14), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH, L"JetBrains Mono");

    WNDCLASSW wc = {0}; wc.lpfnWndProc = MetProc; wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"TinyMetricsWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_hwnd = CreateWindowExW(exStyle, L"TinyMetricsWnd", L"TinyMetrics", WS_POPUP, g_x, g_y, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);
    SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    UpdateMetrics(); RenderMetrics();
    SetTimer(g_hwnd, TIMER_TICK, 1500, NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
