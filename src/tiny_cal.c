#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

enum { IDM_SIZE_UP = 1001, IDM_SIZE_DOWN = 1002, IDM_LOCK_POS = 1003, IDM_RESET_POS = 1004, IDM_EXIT = 1005 };

static HWND g_hwnd = NULL;
static int g_x = 0, g_y = 0, g_w = 0, g_h = 0;
static float g_dpiScale = 1.0f, g_userScale = 1.0f;
static BOOL g_locked = FALSE;
static int g_monthOffset = 0;
static wchar_t g_exeDir[MAX_PATH], g_iniPath[MAX_PATH];
static HFONT g_fHead = NULL, g_fDay = NULL;

static int S(int px) { return (int)roundf((float)px * g_dpiScale * g_userScale); }

static void RebuildFonts(void) {
    if (g_fHead) DeleteObject(g_fHead);
    if (g_fDay) DeleteObject(g_fDay);
    g_fHead = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fDay  = CreateFontW(S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_w = S(224); g_h = S(178);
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
    g_w = S(224); g_h = S(178);
}

static void InitPaths(void) {
    DWORD len = GetModuleFileNameW(NULL, g_exeDir, MAX_PATH);
    while (len > 0 && g_exeDir[len - 1] != L'\\') len--;
    g_exeDir[len] = L'\0';
    swprintf(g_iniPath, MAX_PATH, L"%stiny_cal.ini", g_exeDir);
}

static void SetDefaultPos(void) {
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_x = sw - g_w - S(30);
    g_y = sh - g_h - S(40);
}

static void SaveConfig(void) {
    wchar_t v[32];
    swprintf(v, 32, L"%d", g_locked ? 1 : 0); WritePrivateProfileStringW(L"General", L"Locked", v, g_iniPath);
    swprintf(v, 32, L"%d", g_x); WritePrivateProfileStringW(L"Pos", L"X", v, g_iniPath);
    swprintf(v, 32, L"%d", g_y); WritePrivateProfileStringW(L"Pos", L"Y", v, g_iniPath);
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

static void DrawAACircle(DWORD *px, int w, int h, float cx, float cy, float r, BYTE cr, BYTE cg, BYTE cb) {
    for (int y = (int)floorf(cy - r - 2); y <= (int)ceilf(cy + r + 2); y++) {
        for (int x = (int)floorf(cx - r - 2); x <= (int)ceilf(cx + r + 2); x++) {
            if (x < 0 || x >= w || y < 0 || y >= h) continue;
            float d = fabsf(sqrtf((x + 0.5f - cx)*(x + 0.5f - cx) + (y + 0.5f - cy)*(y + 0.5f - cy)) - r);
            float cov = 1.1f - d;
            if (cov <= 0.0f) continue; if (cov > 1.0f) cov = 1.0f;
            BYTE a = (BYTE)(cov * 255.0f);
            px[y * w + x] = ((DWORD)a << 24) | ((DWORD)((cr * a)/255) << 16) | ((DWORD)((cg * a)/255) << 8) | (DWORD)((cb * a)/255);
        }
    }
}

static int DaysInMonth(int y, int m) {
    static const int d[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return d[m - 1];
}

static int DayOfWeek0(int y, int m, int d) {
    SYSTEMTIME st = {0}; st.wYear = y; st.wMonth = m; st.wDay = d;
    FILETIME ft; SystemTimeToFileTime(&st, &ft); FileTimeToSystemTime(&ft, &st);
    return st.wDayOfWeek;
}

static void RenderCal(void) {
    if (!g_hwnd) return;
    SYSTEMTIME now; GetLocalTime(&now);
    int yr = now.wYear, mo = now.wMonth + g_monthOffset;
    while (mo > 12) { mo -= 12; yr++; }
    while (mo < 1) { mo += 12; yr--; }

    static const wchar_t *mNames[12] = {L"JANUARY",L"FEBRUARY",L"MARCH",L"APRIL",L"MAY",L"JUNE",L"JULY",L"AUGUST",L"SEPTEMBER",L"OCTOBER",L"NOVEMBER",L"DECEMBER"};
    static const wchar_t *dNames[7] = {L"S",L"M",L"T",L"W",L"T",L"F",L"S"};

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

    wchar_t head[64]; swprintf(head, 64, L"%s  %d", mNames[mo - 1], yr);
    SelectObject(memDC, g_fHead);
    SetTextColor(memDC, RGB(56, 189, 248));
    TextOutW(memDC, S(10), S(6), head, (int)wcslen(head));
    TextOutW(memDC, g_w - S(36), S(6), L"<", 1);
    TextOutW(memDC, g_w - S(18), S(6), L">", 1);

    HPEN linePen = CreatePen(PS_SOLID, S(1), RGB(71, 85, 105));
    SelectObject(memDC, linePen);
    MoveToEx(memDC, S(10), S(26), NULL); LineTo(memDC, g_w - S(10), S(26));
    DeleteObject(linePen);

    SelectObject(memDC, g_fDay);
    int cw = S(29), rh = S(22), ox = S(12), oy = S(34);
    for (int i = 0; i < 7; i++) {
        SIZE hsz = {0}; GetTextExtentPoint32W(memDC, dNames[i], 1, &hsz);
        int hx = ox + i * cw + (cw - hsz.cx) / 2;
        SetTextColor(memDC, (i == 0 || i == 6) ? RGB(100, 116, 139) : RGB(148, 163, 184));
        TextOutW(memDC, hx, oy, dNames[i], 1);
    }

    int firstDow = DayOfWeek0(yr, mo, 1);
    int dim = DaysInMonth(yr, mo);
    float todayX = -1.0f, todayY = -1.0f;
    for (int d = 1; d <= dim; d++) {
        int slot = firstDow + (d - 1);
        int col = slot % 7, row = slot / 7;
        wchar_t ds[8]; int dl = swprintf(ds, 8, L"%d", d);
        SIZE dsz = {0}; GetTextExtentPoint32W(memDC, ds, dl, &dsz);
        int tx = ox + col * cw + (cw - dsz.cx) / 2;
        int ty = oy + S(21) + row * rh;
        BOOL isToday = (yr == now.wYear && mo == now.wMonth && d == now.wDay);
        SetTextColor(memDC, isToday ? RGB(56, 189, 248) : ((col == 0 || col == 6) ? RGB(148, 163, 184) : RGB(241, 245, 249)));
        TextOutW(memDC, tx, ty, ds, dl);
        if (isToday) {
            todayX = (float)tx + (float)dsz.cx * 0.5f;
            todayY = (float)ty + (float)dsz.cy * 0.5f;
        }
    }

    FinalizeAlpha(bits, g_w * g_h);
    if (todayX >= 0.0f) DrawAACircle(bits, g_w, g_h, todayX, todayY, (float)S(10), 56, 189, 248);

    POINT ptSrc = {0, 0}; SIZE winSz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(memDC, oldBmp); DeleteObject(bmp); DeleteDC(memDC); ReleaseDC(NULL, screenDC);
}

static LRESULT CALLBACK CalProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCHITTEST: {
            POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
            ScreenToClient(hwnd, &pt);
            if (pt.y < S(26) && pt.x > g_w - S(42)) return HTCLIENT;
            return g_locked ? HTCLIENT : HTCAPTION;
        }
        case WM_LBUTTONUP: {
            int cx = (short)LOWORD(lp), cy = (short)HIWORD(lp);
            if (cy < S(26) && cx > g_w - S(42)) {
                g_monthOffset += (cx > g_w - S(22)) ? 1 : -1;
                RenderCal();
            }
            return 0;
        }
        case WM_NCRBUTTONUP:
        case WM_RBUTTONUP: {
            POINT pt; GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
            AppendMenuW(m, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING | (g_locked ? MF_CHECKED : 0), IDM_LOCK_POS, L"Lock Position");
            AppendMenuW(m, MF_STRING, IDM_RESET_POS, L"Reset Position");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
            SetForegroundWindow(hwnd); TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL); DestroyMenu(m);
            return 0;
        }
        case WM_MOVE: { RECT rc; GetWindowRect(hwnd, &rc); g_x = rc.left; g_y = rc.top; return 0; }
        case WM_EXITSIZEMOVE: SaveConfig(); return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == IDM_SIZE_UP) { if (g_userScale < 2.0f) g_userScale += 0.15f; RebuildFonts(); RenderCal(); SaveConfig(); }
            else if (LOWORD(wp) == IDM_SIZE_DOWN) { if (g_userScale > 0.7f) g_userScale -= 0.15f; RebuildFonts(); RenderCal(); SaveConfig(); }
            else if (LOWORD(wp) == IDM_LOCK_POS) { g_locked = !g_locked; SaveConfig(); }
            else if (LOWORD(wp) == IDM_RESET_POS) { SetDefaultPos(); SetWindowPos(hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE); SaveConfig(); }
            else if (LOWORD(wp) == IDM_EXIT) { SaveConfig(); PostQuitMessage(0); }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    InitDPI(); InitPaths(); SetDefaultPos();
    g_locked = GetPrivateProfileIntW(L"General", L"Locked", 0, g_iniPath) != 0;
    g_x = GetPrivateProfileIntW(L"Pos", L"X", g_x, g_iniPath);
    g_y = GetPrivateProfileIntW(L"Pos", L"Y", g_y, g_iniPath);

    wchar_t p1[MAX_PATH]; swprintf(p1, MAX_PATH, L"%sfonts\\SpaceGrotesk.ttf", g_exeDir);
    AddFontResourceExW(p1, FR_PRIVATE, NULL);
    g_fHead = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fDay  = CreateFontW(S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");

    WNDCLASSW wc = {0}; wc.lpfnWndProc = CalProc; wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"TinyCalWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_hwnd = CreateWindowExW(exStyle, L"TinyCalWnd", L"TinyCal", WS_POPUP, g_x, g_y, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);
    SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    RenderCal();
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
