#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

#define TIMER_TICK 1

enum {
    STYLE_OUTLINE = 0,
    STYLE_GLOW    = 1,
    STYLE_MINIMAL = 2,
    STYLE_DUAL    = 3,
    STYLE_TECH    = 4,
    STYLE_COUNT   = 5
};

enum {
    IDM_STYLE_BASE = 2000,
    IDM_COLOR_BASE = 2100,
    IDM_SIZE_UP    = 3001,
    IDM_SIZE_DOWN  = 3002,
    IDM_LOCK_POS   = 3003,
    IDM_RESET_POS  = 3004,
    IDM_EXIT       = 3005
};

static const BYTE g_colors[5][3] = {
    { 56, 189, 248}, // Cyan
    {241, 245, 249}, // Ice White
    {251, 191,  36}, // Amber
    { 52, 211, 153}, // Emerald
    {248, 113, 113}  // Crimson
};
static int g_color = 0;

static HWND g_hwnd = NULL;
static int g_x = 0, g_y = 0, g_w = 0, g_h = 0;
static float g_dpiScale = 1.0f, g_userScale = 1.0f;
static int g_style = STYLE_OUTLINE;
static BOOL g_locked = FALSE;
static wchar_t g_exeDir[MAX_PATH], g_iniPath[MAX_PATH];
static HFONT g_fBig = NULL, g_fSub = NULL, g_fTech = NULL;

static int S(int px) { return (int)roundf((float)px * g_dpiScale * g_userScale); }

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
}

static void InitPaths(void) {
    DWORD len = GetModuleFileNameW(NULL, g_exeDir, MAX_PATH);
    while (len > 0 && g_exeDir[len - 1] != L'\\') len--;
    g_exeDir[len] = L'\0';
    swprintf(g_iniPath, MAX_PATH, L"%stiny_time.ini", g_exeDir);
}

static void RebuildFonts(void) {
    if (g_fBig) DeleteObject(g_fBig);
    if (g_fSub) DeleteObject(g_fSub);
    if (g_fTech) DeleteObject(g_fTech);
    g_fBig  = CreateFontW(S(78), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fSub  = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fTech = CreateFontW(S(46), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH, L"JetBrains Mono");
    g_w = S(290); g_h = S(105);
    if (g_hwnd) SetWindowPos(g_hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void SetDefaultPos(void) {
    int sw = GetSystemMetrics(SM_CXSCREEN);
    g_x = (sw - g_w) / 2;
    g_y = S(62);
}

static void SaveConfig(void) {
    wchar_t v[32];
    swprintf(v, 32, L"%d", g_style); WritePrivateProfileStringW(L"General", L"Style", v, g_iniPath);
    swprintf(v, 32, L"%d", g_color); WritePrivateProfileStringW(L"General", L"Color", v, g_iniPath);
    swprintf(v, 32, L"%d", (int)roundf(g_userScale * 100.0f)); WritePrivateProfileStringW(L"General", L"ScalePct", v, g_iniPath);
    swprintf(v, 32, L"%d", g_locked ? 1 : 0); WritePrivateProfileStringW(L"General", L"Locked", v, g_iniPath);
    swprintf(v, 32, L"%d", g_x); WritePrivateProfileStringW(L"Pos", L"X", v, g_iniPath);
    swprintf(v, 32, L"%d", g_y); WritePrivateProfileStringW(L"Pos", L"Y", v, g_iniPath);
}

static void LoadConfig(void) {
    g_style = GetPrivateProfileIntW(L"General", L"Style", STYLE_OUTLINE, g_iniPath);
    if (g_style < 0 || g_style >= STYLE_COUNT) g_style = STYLE_OUTLINE;
    g_color = GetPrivateProfileIntW(L"General", L"Color", 0, g_iniPath);
    if (g_color < 0 || g_color > 4) g_color = 0;
    int pct = GetPrivateProfileIntW(L"General", L"ScalePct", 100, g_iniPath);
    if (pct < 70) pct = 70; if (pct > 200) pct = 200;
    g_userScale = (float)pct / 100.0f;
    g_locked = GetPrivateProfileIntW(L"General", L"Locked", 0, g_iniPath) != 0;
    RebuildFonts();
    SetDefaultPos();
    g_x = GetPrivateProfileIntW(L"Pos", L"X", g_x, g_iniPath);
    g_y = GetPrivateProfileIntW(L"Pos", L"Y", g_y, g_iniPath);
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

static void RenderTime(void) {
    if (!g_hwnd) return;
    SYSTEMTIME st; GetLocalTime(&st);
    int h12 = st.wHour % 12; if (h12 == 0) h12 = 12;
    wchar_t tStr[32], hh[8], mm[8];
    swprintf(hh, 8, L"%02d", h12);
    swprintf(mm, 8, L"%02d", st.wMinute);
    swprintf(tStr, 32, L"%02d:%02d", h12, st.wMinute);
    const wchar_t *ampm = st.wHour >= 12 ? L"PM" : L"AM";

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

    COLORREF cAccent = RGB(g_colors[g_color][0], g_colors[g_color][1], g_colors[g_color][2]);
    COLORREF cWhite  = RGB(248, 250, 252);

    if (g_style == STYLE_OUTLINE) {
        SelectObject(memDC, g_fBig);
        BeginPath(memDC);
        SIZE sz; GetTextExtentPoint32W(memDC, tStr, 5, &sz);
        int tx = (g_w - sz.cx) / 2, ty = S(8);
        TextOutW(memDC, tx, ty, tStr, 5);
        EndPath(memDC);
        HPEN pen = CreatePen(PS_SOLID, S(2) < 1 ? 1 : S(2), cAccent);
        SelectObject(memDC, pen);
        StrokePath(memDC);
        DeleteObject(pen);
        SelectObject(memDC, g_fSub);
        SetTextColor(memDC, cWhite);
        TextOutW(memDC, tx + sz.cx - S(16), ty + sz.cy - S(10), ampm, 2);
    } else if (g_style == STYLE_GLOW) {
        SelectObject(memDC, g_fBig);
        SIZE sz; GetTextExtentPoint32W(memDC, tStr, 5, &sz);
        int tx = (g_w - sz.cx) / 2, ty = S(8);
        SetTextColor(memDC, RGB(g_colors[g_color][0]/3, g_colors[g_color][1]/3, g_colors[g_color][2]/3));
        TextOutW(memDC, tx + 1, ty + 1, tStr, 5);
        SetTextColor(memDC, cAccent);
        TextOutW(memDC, tx, ty, tStr, 5);
        SelectObject(memDC, g_fSub);
        SetTextColor(memDC, cWhite);
        TextOutW(memDC, tx + sz.cx - S(16), ty + sz.cy - S(10), ampm, 2);
    } else if (g_style == STYLE_MINIMAL) {
        SelectObject(memDC, g_fBig);
        SIZE sz; GetTextExtentPoint32W(memDC, tStr, 5, &sz);
        int tx = (g_w - sz.cx) / 2, ty = S(8);
        SetTextColor(memDC, cWhite);
        TextOutW(memDC, tx, ty, tStr, 5);
        SelectObject(memDC, g_fSub);
        SetTextColor(memDC, cAccent);
        TextOutW(memDC, tx + sz.cx - S(16), ty + sz.cy - S(10), ampm, 2);
    } else if (g_style == STYLE_DUAL) {
        SelectObject(memDC, g_fBig);
        SIZE sH, sC, sM;
        GetTextExtentPoint32W(memDC, hh, 2, &sH);
        GetTextExtentPoint32W(memDC, L":", 1, &sC);
        GetTextExtentPoint32W(memDC, mm, 2, &sM);
        int tx = (g_w - (sH.cx + sC.cx + sM.cx)) / 2, ty = S(8);
        SetTextColor(memDC, cWhite);             TextOutW(memDC, tx, ty, hh, 2);
        SetTextColor(memDC, RGB(100, 116, 139)); TextOutW(memDC, tx + sH.cx, ty, L":", 1);
        SetTextColor(memDC, cAccent);            TextOutW(memDC, tx + sH.cx + sC.cx, ty, mm, 2);
    } else {
        swprintf(tStr, 32, L"%02d:%02d:%02d", h12, st.wMinute, st.wSecond);
        SelectObject(memDC, g_fTech);
        SIZE sz; GetTextExtentPoint32W(memDC, tStr, 8, &sz);
        int tx = (g_w - sz.cx) / 2, ty = S(24);
        SetTextColor(memDC, cAccent);
        TextOutW(memDC, tx, ty, tStr, 8);
    }

    FinalizeAlpha(bits, g_w * g_h);
    POINT ptSrc = {0, 0}; SIZE winSz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(memDC, oldBmp); DeleteObject(bmp); DeleteDC(memDC); ReleaseDC(NULL, screenDC);
}

static void ShowContextMenu(HWND hwnd) {
    static const wchar_t *names[STYLE_COUNT] = { L"Outline Only", L"Crisp Accent", L"Minimal Solid", L"Dual-Tone", L"Tech Monospace" };
    static const wchar_t *cNames[5] = { L"Cyan", L"Ice White", L"Amber", L"Emerald", L"Crimson" };
    POINT pt; GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    HMENU csub = CreatePopupMenu();
    for (int i = 0; i < 5; i++) AppendMenuW(csub, MF_STRING | (g_color == i ? MF_CHECKED : 0), IDM_COLOR_BASE + i, cNames[i]);
    for (int i = 0; i < STYLE_COUNT; i++) AppendMenuW(menu, MF_STRING | (g_style == i ? MF_CHECKED : 0), IDM_STYLE_BASE + i, names[i]);
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)csub, L"Color Theme");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
    AppendMenuW(menu, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
    AppendMenuW(menu, MF_STRING | (g_locked ? MF_CHECKED : 0), IDM_LOCK_POS, L"Lock Position");
    AppendMenuW(menu, MF_STRING, IDM_RESET_POS, L"Reset Position");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(menu);
}

static LRESULT CALLBACK TimeProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCHITTEST: return g_locked ? HTCLIENT : HTCAPTION;
        case WM_NCRBUTTONUP:
        case WM_RBUTTONUP: ShowContextMenu(hwnd); return 0;
        case WM_MOVE: { RECT rc; GetWindowRect(hwnd, &rc); g_x = rc.left; g_y = rc.top; return 0; }
        case WM_EXITSIZEMOVE: SaveConfig(); return 0;
        case WM_TIMER: if (wp == TIMER_TICK) RenderTime(); return 0;
        case WM_COMMAND: {
            int cmd = LOWORD(wp);
            if (cmd >= IDM_STYLE_BASE && cmd < IDM_STYLE_BASE + STYLE_COUNT) { g_style = cmd - IDM_STYLE_BASE; RenderTime(); SaveConfig(); }
            else if (cmd >= IDM_COLOR_BASE && cmd < IDM_COLOR_BASE + 5) { g_color = cmd - IDM_COLOR_BASE; RenderTime(); SaveConfig(); }
            else if (cmd == IDM_SIZE_UP) { if (g_userScale < 2.0f) g_userScale += 0.15f; RebuildFonts(); RenderTime(); SaveConfig(); }
            else if (cmd == IDM_SIZE_DOWN) { if (g_userScale > 0.7f) g_userScale -= 0.15f; RebuildFonts(); RenderTime(); SaveConfig(); }
            else if (cmd == IDM_LOCK_POS) { g_locked = !g_locked; SaveConfig(); }
            else if (cmd == IDM_RESET_POS) { SetDefaultPos(); SetWindowPos(hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE); SaveConfig(); }
            else if (cmd == IDM_EXIT) { SaveConfig(); PostQuitMessage(0); }
            return 0;
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    InitDPI(); InitPaths(); LoadConfig();
    wchar_t p1[MAX_PATH], p2[MAX_PATH];
    swprintf(p1, MAX_PATH, L"%sfonts\\SpaceGrotesk.ttf", g_exeDir);
    swprintf(p2, MAX_PATH, L"%sfonts\\JetBrainsMono-Medium.ttf", g_exeDir);
    AddFontResourceExW(p1, FR_PRIVATE, NULL);
    AddFontResourceExW(p2, FR_PRIVATE, NULL);
    RebuildFonts();

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = TimeProc; wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"TinyTimeWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_hwnd = CreateWindowExW(exStyle, L"TinyTimeWnd", L"TinyTime", WS_POPUP, g_x, g_y, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);
    SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    RenderTime();
    SetTimer(g_hwnd, TIMER_TICK, 1000, NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
