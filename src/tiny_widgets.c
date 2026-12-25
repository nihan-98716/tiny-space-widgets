#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#endif

#define WM_TRAYICON    (WM_USER + 1)
#define TRAY_ICON_ID   100
#define TIMER_ANIM     1

enum {
    IDM_SIZE_UP      = 1001,
    IDM_SIZE_DOWN    = 1002,
    IDM_LOCK_POS     = 1003,
    IDM_ALWAYS_TOP   = 1004,
    IDM_RESET_POS    = 1005,
    IDM_TOGGLE_PET   = 1006,
    IDM_TOGGLE_STARS = 1007,
    IDM_EXIT         = 1008
};

static HINSTANCE g_hInst = NULL;
static HWND g_hwnd = NULL;
static int g_x = 0, g_y = 0, g_w = 0, g_h = 0;
static BOOL g_alwaysOnTop = FALSE;
static BOOL g_locked = FALSE;
static float g_dpiScale = 1.0f;
static float g_userScale = 1.0f;

static wchar_t g_exeDir[MAX_PATH];
static wchar_t g_iniPath[MAX_PATH];
static wchar_t g_notesPath[MAX_PATH];
static wchar_t g_notesText[4096];

static HFONT g_fHeader = NULL, g_fText = NULL;
static NOTIFYICONDATAW g_nid;

// Transparent inline input state
static BOOL g_adding = FALSE;
static wchar_t g_inputBuf[256] = {0};

// Strike-out & smooth slide-up animation state
static int g_removingIdx = -1;
static int g_animPhase = 0;   // 0=none, 1=strike pause, 2=sliding up
static int g_animTick = 0;
static float g_slideOffset = 0.0f;

// Drag-to-reorder state
static int g_dragRow = -1;

static int S(int px) { return (int)roundf((float)px * g_dpiScale * g_userScale); }

static void InitDPI(void) {
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        typedef BOOL (WINAPI *PFN_SetDpiCtx)(HANDLE);
        PFN_SetDpiCtx pSetCtx = (PFN_SetDpiCtx)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        if (pSetCtx) pSetCtx((HANDLE)-4);
        else SetProcessDPIAware();
    }
    HDC dc = GetDC(NULL);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    g_dpiScale = (float)dpi / 96.0f;
    if (g_dpiScale < 1.0f) g_dpiScale = 1.0f;
}

static void InitPaths(void) {
    DWORD len = GetModuleFileNameW(NULL, g_exeDir, MAX_PATH);
    while (len > 0 && g_exeDir[len - 1] != L'\\') len--;
    g_exeDir[len] = L'\0';
    swprintf(g_iniPath, MAX_PATH, L"%stiny_widgets.ini", g_exeDir);
    swprintf(g_notesPath, MAX_PATH, L"%snotes.txt", g_exeDir);
}

static void RebuildFonts(void) {
    if (g_fHeader) DeleteObject(g_fHeader);
    if (g_fText) DeleteObject(g_fText);
    g_fHeader = CreateFontW(S(16), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                            ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
    g_fText   = CreateFontW(S(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                            ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Space Grotesk");
}

static void InitFonts(void) {
    wchar_t p1[MAX_PATH];
    swprintf(p1, MAX_PATH, L"%sfonts\\SpaceGrotesk.ttf", g_exeDir);
    AddFontResourceExW(p1, FR_PRIVATE, NULL);
    RebuildFonts();
}

static void LoadNotes(void) {
    g_notesText[0] = L'\0';
    FILE *f = _wfopen(g_notesPath, L"rb");
    if (!f) {
        wcscpy(g_notesText, L"[ ] Click circle to complete\r\n[ ] Click + to add a task");
        return;
    }
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    MultiByteToWideChar(CP_UTF8, 0, buf, -1, g_notesText, 4096);
}

static void SaveNotes(void) {
    FILE *f = _wfopen(g_notesPath, L"wb");
    if (!f) return;
    char buf[4096 * 3];
    int len = WideCharToMultiByte(CP_UTF8, 0, g_notesText, -1, buf, sizeof(buf), NULL, NULL);
    if (len > 1) fwrite(buf, 1, (size_t)(len - 1), f);
    fclose(f);
}

static void UpdateWindowSize(void) {
    g_w = S(250);
    g_h = S(200);
    if (g_hwnd) SetWindowPos(g_hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void SetDefaultPos(void) {
    int sw = GetSystemMetrics(SM_CXSCREEN);
    g_w = S(250);
    g_h = S(200);
    g_x = sw - g_w - S(30);
    g_y = S(40);
}

static void SaveConfig(void) {
    wchar_t val[32];
    swprintf(val, 32, L"%d", g_alwaysOnTop ? 1 : 0);
    WritePrivateProfileStringW(L"General", L"AlwaysOnTop", val, g_iniPath);
    swprintf(val, 32, L"%d", g_locked ? 1 : 0);
    WritePrivateProfileStringW(L"General", L"Locked", val, g_iniPath);
    swprintf(val, 32, L"%d", (int)roundf(g_userScale * 100.0f));
    WritePrivateProfileStringW(L"General", L"ScalePct", val, g_iniPath);
    swprintf(val, 32, L"%d", g_x);
    WritePrivateProfileStringW(L"Notepad", L"X", val, g_iniPath);
    swprintf(val, 32, L"%d", g_y);
    WritePrivateProfileStringW(L"Notepad", L"Y", val, g_iniPath);
}

static void LoadConfig(void) {
    int pct = GetPrivateProfileIntW(L"General", L"ScalePct", 100, g_iniPath);
    if (pct < 80) pct = 80;
    if (pct > 200) pct = 200;
    g_userScale = (float)pct / 100.0f;
    SetDefaultPos();
    g_alwaysOnTop = GetPrivateProfileIntW(L"General", L"AlwaysOnTop", 0, g_iniPath) != 0;
    g_locked = GetPrivateProfileIntW(L"General", L"Locked", 0, g_iniPath) != 0;
    g_x = GetPrivateProfileIntW(L"Notepad", L"X", g_x, g_iniPath);
    g_y = GetPrivateProfileIntW(L"Notepad", L"Y", g_y, g_iniPath);
}

static void DrawAACircle(DWORD *px, int w, int h, float cx, float cy, float r, float stroke, BYTE cr, BYTE cg, BYTE cb, BYTE ca, BOOL filled) {
    int x0 = (int)floorf(cx - r - 2.0f), x1 = (int)ceilf(cx + r + 2.0f);
    int y0 = (int)floorf(cy - r - 2.0f), y1 = (int)ceilf(cy + r + 2.0f);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= w) x1 = w - 1; if (y1 >= h) y1 = h - 1;

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float d = sqrtf(dx*dx + dy*dy);
            float cov = filled ? (1.0f - (d - r + 0.5f)) : ((stroke * 0.5f + 0.5f) - fabsf(d - r));
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            BYTE a = (BYTE)(cov * (float)ca);
            BYTE pr = (BYTE)((cr * a) / 255);
            BYTE pg = (BYTE)((cg * a) / 255);
            BYTE pb = (BYTE)((cb * a) / 255);
            px[y * w + x] = ((DWORD)a << 24) | ((DWORD)pr << 16) | ((DWORD)pg << 8) | (DWORD)pb;
        }
    }
}

static void FinalizeTextAlpha(DWORD *px, int count) {
    for (int i = 0; i < count; i++) {
        DWORD c = px[i];
        if (c == 0) {
            px[i] = 0x01000000;
            continue;
        }
        BYTE r = (BYTE)((c >> 16) & 0xFF);
        BYTE g = (BYTE)((c >> 8) & 0xFF);
        BYTE b = (BYTE)(c & 0xFF);
        BYTE a = r > g ? (r > b ? r : b) : (g > b ? g : b);
        if (a < 1) a = 1;
        px[i] = ((DWORD)a << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
    }
}

static void RenderTasks(void) {
    if (!g_hwnd) return;
    HDC screenDC = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = g_w;
    bmi.bmiHeader.biHeight = -g_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    ZeroMemory(bits, (size_t)g_w * (size_t)g_h * 4);

    SetBkMode(memDC, TRANSPARENT);
    HPEN penLine   = CreatePen(PS_SOLID, S(1), RGB(100, 116, 139));
    HPEN penStrike = CreatePen(PS_SOLID, S(1), RGB(148, 163, 184));

    int px = S(8);
    SelectObject(memDC, g_fHeader);
    SetTextColor(memDC, RGB(56, 189, 248));
    TextOutW(memDC, px, S(6), L"TASKS", 5);

    int plusCx = g_w - S(16), plusCy = S(14), ps = S(5), t = S(1);
    if (t < 1) t = 1;
    HBRUSH brAccent = CreateSolidBrush(RGB(56, 189, 248));
    RECT rV = { plusCx - t, plusCy - ps, plusCx + t, plusCy + ps };
    RECT rH = { plusCx - ps, plusCy - t, plusCx + ps, plusCy + t };
    FillRect(memDC, &rV, brAccent);
    FillRect(memDC, &rH, brAccent);
    DeleteObject(brAccent);

    SelectObject(memDC, penLine);
    MoveToEx(memDC, px, S(28), NULL); LineTo(memDC, g_w - S(8), S(28));

    int baseY = S(36);
    int rowH = S(22);
    const wchar_t *p = g_notesText;
    SelectObject(memDC, g_fText);
    int idx = 0;
    while (*p) {
        wchar_t row[160];
        int k = 0;
        while (*p && *p != L'\r' && *p != L'\n' && k < 158) row[k++] = *p++;
        row[k] = L'\0';
        if (*p == L'\r') p++;
        if (*p == L'\n') p++;

        int y = baseY + idx * rowH;
        if (g_animPhase == 2 && idx > g_removingIdx) {
            y -= (int)roundf(g_slideOffset);
        }
        if (y >= g_h - S(18)) { idx++; continue; }
        if (g_animPhase == 2 && idx == g_removingIdx) { idx++; continue; }

        BOOL isDone = (idx == g_removingIdx && g_animPhase == 1) || (wcsncmp(row, L"[x]", 3) == 0);
        BOOL isTodo = (wcsncmp(row, L"[x]", 3) == 0 || wcsncmp(row, L"[X]", 3) == 0 || wcsncmp(row, L"[ ]", 3) == 0);
        const wchar_t *disp = isTodo ? (row[3] == L' ' ? row + 4 : row + 3) : row;

        SetTextColor(memDC, isDone ? RGB(148, 163, 184) : RGB(248, 250, 252));
        TextOutW(memDC, px + S(18), y, disp, (int)wcslen(disp));

        if (isDone) {
            SIZE tsz = {0};
            GetTextExtentPoint32W(memDC, disp, (int)wcslen(disp), &tsz);
            SelectObject(memDC, penStrike);
            MoveToEx(memDC, px + S(18), y + S(8), NULL);
            LineTo(memDC, px + S(18) + tsz.cx, y + S(8));
        }
        idx++;
    }

    // Transparent inline typing row (just text + '|' cursor)
    if (g_adding) {
        int y = baseY + idx * rowH;
        if (y < g_h - S(18)) {
            wchar_t line[260];
            swprintf(line, 260, L"%s|", g_inputBuf);
            SetTextColor(memDC, RGB(56, 189, 248));
            TextOutW(memDC, px + S(18), y, line, (int)wcslen(line));
        }
    }

    FinalizeTextAlpha(bits, g_w * g_h);

    // Draw antialiased SDF circles
    p = g_notesText;
    idx = 0;
    while (*p) {
        while (*p && *p != L'\r' && *p != L'\n') p++;
        if (*p == L'\r') p++;
        if (*p == L'\n') p++;

        int y = baseY + idx * rowH;
        if (g_animPhase == 2 && idx > g_removingIdx) y -= (int)roundf(g_slideOffset);
        if (y < g_h - S(18) && !(g_animPhase == 2 && idx == g_removingIdx)) {
            BOOL isDone = (idx == g_removingIdx && g_animPhase == 1);
            float cx = (float)(px + S(5));
            float cy = (float)(y + S(8));
            float r  = (float)S(5);
            if (isDone) {
                DrawAACircle(bits, g_w, g_h, cx, cy, r, 1.4f * g_dpiScale * g_userScale, 56, 189, 248, 255, FALSE);
                DrawAACircle(bits, g_w, g_h, cx, cy, r * 0.55f, 1.0f, 56, 189, 248, 255, TRUE);
            } else {
                DrawAACircle(bits, g_w, g_h, cx, cy, r, 1.4f * g_dpiScale * g_userScale, 148, 163, 184, 220, FALSE);
            }
        }
        idx++;
    }

    POINT ptSrc = {0, 0};
    SIZE sz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    DeleteObject(penLine); DeleteObject(penStrike);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screenDC);
}

static void SwapNoteLines(int a, int b) {
    if (a == b || a < 0 || b < 0) return;
    wchar_t rows[64][256];
    int n = 0;
    const wchar_t *p = g_notesText;
    while (*p && n < 64) {
        int k = 0;
        while (*p && *p != L'\r' && *p != L'\n' && k < 250) rows[n][k++] = *p++;
        rows[n][k] = L'\0';
        if (*p == L'\r') p++;
        if (*p == L'\n') p++;
        n++;
    }
    if (a >= n || b >= n) return;
    wchar_t tmp[256];
    wcscpy(tmp, rows[a]);
    wcscpy(rows[a], rows[b]);
    wcscpy(rows[b], tmp);
    g_notesText[0] = L'\0';
    for (int i = 0; i < n; i++) {
        if (i > 0) wcscat(g_notesText, L"\r\n");
        wcscat(g_notesText, rows[i]);
    }
    SaveNotes();
}

static void RemoveNoteLine(int lineIdx) {
    wchar_t out[4096] = {0};
    const wchar_t *p = g_notesText;
    int idx = 0, outCount = 0;
    while (*p) {
        wchar_t row[256];
        int k = 0;
        while (*p && *p != L'\r' && *p != L'\n' && k < 250) row[k++] = *p++;
        row[k] = L'\0';
        if (*p == L'\r') p++;
        if (*p == L'\n') p++;

        if (idx != lineIdx) {
            if (outCount > 0) wcscat(out, L"\r\n");
            wcscat(out, row);
            outCount++;
        }
        idx++;
    }
    wcscpy(g_notesText, out);
    SaveNotes();
}

static void ApplyZOrder(void) {
    if (g_hwnd) SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void ShowContextMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
    AppendMenuW(menu, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (g_locked ? MF_CHECKED : 0), IDM_LOCK_POS, L"Lock Position");
    AppendMenuW(menu, MF_STRING | (g_alwaysOnTop ? MF_CHECKED : 0), IDM_ALWAYS_TOP, L"Always on Top");
    AppendMenuW(menu, MF_STRING, IDM_RESET_POS, L"Reset Position");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_TOGGLE_PET, L"Toggle Robot Pet");
    AppendMenuW(menu, MF_STRING, IDM_TOGGLE_STARS, L"Toggle Stars");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");

    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(menu);
}

static LRESULT CALLBACK WidgetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCHITTEST: {
            POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
            ScreenToClient(hwnd, &pt);
            int plusCx = g_w - S(16), plusCy = S(14), r = S(12);
            int dx = pt.x - plusCx, dy = pt.y - plusCy;
            if (dx*dx + dy*dy <= r*r) return HTCLIENT;
            if (pt.y >= S(34)) return HTCLIENT;
            return g_locked ? HTCLIENT : HTCAPTION;
        }
        case WM_LBUTTONDOWN: {
            int cx = (short)LOWORD(lp), cy = (short)HIWORD(lp);
            if (cy >= S(34) && cx >= S(26)) {
                g_dragRow = (cy - S(36)) / S(22);
                SetCapture(hwnd);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (g_dragRow >= 0 && (wp & MK_LBUTTON)) {
                int cy = (short)HIWORD(lp);
                int overRow = (cy - S(36)) / S(22);
                if (overRow >= 0 && overRow != g_dragRow) {
                    SwapNoteLines(g_dragRow, overRow);
                    g_dragRow = overRow;
                    RenderTasks();
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (g_dragRow >= 0) {
                g_dragRow = -1;
                ReleaseCapture();
                return 0;
            }
            int cx = (short)LOWORD(lp), cy = (short)HIWORD(lp);
            int plusCx = g_w - S(16), plusCy = S(14), r = S(12);
            int dx = cx - plusCx, dy = cy - plusCy;
            if (dx*dx + dy*dy <= r*r) {
                g_adding = TRUE;
                g_inputBuf[0] = L'\0';
                SetForegroundWindow(hwnd);
                SetFocus(hwnd);
                RenderTasks();
            } else if (cy >= S(34) && cx < S(26) && g_animPhase == 0) {
                int lineIdx = (cy - S(36)) / S(22);
                if (lineIdx >= 0) {
                    g_removingIdx = lineIdx;
                    g_animPhase = 1;
                    g_animTick = 0;
                    g_slideOffset = 0.0f;
                    SetTimer(hwnd, TIMER_ANIM, 30, NULL);
                    RenderTasks();
                }
            }
            return 0;
        }
        case WM_CHAR:
            if (g_adding) {
                wchar_t ch = (wchar_t)wp;
                size_t len = wcslen(g_inputBuf);
                if (ch == L'\r') {
                    if (len > 0) {
                        if (wcslen(g_notesText) > 0) wcscat(g_notesText, L"\r\n");
                        wcscat(g_notesText, L"[ ] ");
                        wcscat(g_notesText, g_inputBuf);
                        SaveNotes();
                    }
                    g_adding = FALSE;
                    RenderTasks();
                } else if (ch == 27) {
                    g_adding = FALSE;
                    RenderTasks();
                } else if (ch == L'\b') {
                    if (len > 0) g_inputBuf[len - 1] = L'\0';
                    RenderTasks();
                } else if (ch >= 32 && len < 240) {
                    g_inputBuf[len] = ch;
                    g_inputBuf[len + 1] = L'\0';
                    RenderTasks();
                }
                return 0;
            }
            break;
        case WM_TIMER:
            if (wp == TIMER_ANIM) {
                g_animTick++;
                if (g_animPhase == 1 && g_animTick >= 11) {
                    g_animPhase = 2;
                    g_animTick = 0;
                    g_slideOffset = 0.0f;
                } else if (g_animPhase == 2) {
                    g_slideOffset += (float)S(22) / 5.0f;
                    if (g_slideOffset >= (float)S(22)) {
                        KillTimer(hwnd, TIMER_ANIM);
                        RemoveNoteLine(g_removingIdx);
                        g_removingIdx = -1;
                        g_animPhase = 0;
                        g_slideOffset = 0.0f;
                        HWND pet = FindWindowW(L"TinyPetWnd", NULL);
                        if (pet) PostMessageW(pet, WM_USER + 77, 0, 0);
                    }
                }
                RenderTasks();
            }
            return 0;
        case WM_NCRBUTTONUP: ShowContextMenu(hwnd); return 0;
        case WM_MOVE: {
            RECT rc; GetWindowRect(hwnd, &rc);
            g_x = rc.left; g_y = rc.top;
            return 0;
        }
        case WM_EXITSIZEMOVE: SaveConfig(); return 0;
        case WM_TRAYICON:
            if (lp == WM_RBUTTONUP) ShowContextMenu(hwnd);
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_SIZE_UP:
                    if (g_userScale < 2.0f) g_userScale += 0.15f;
                    RebuildFonts(); UpdateWindowSize(); RenderTasks(); SaveConfig();
                    break;
                case IDM_SIZE_DOWN:
                    if (g_userScale > 0.8f) g_userScale -= 0.15f;
                    RebuildFonts(); UpdateWindowSize(); RenderTasks(); SaveConfig();
                    break;
                case IDM_LOCK_POS: g_locked = !g_locked; SaveConfig(); break;
                case IDM_ALWAYS_TOP: g_alwaysOnTop = !g_alwaysOnTop; ApplyZOrder(); SaveConfig(); break;
                case IDM_RESET_POS:
                    SetDefaultPos();
                    SetWindowPos(g_hwnd, NULL, g_x, g_y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
                    SaveConfig();
                    break;
                case IDM_TOGGLE_PET: {
                    HWND p = FindWindowW(L"TinyPetWnd", NULL);
                    if (p) ShowWindow(p, IsWindowVisible(p) ? SW_HIDE : SW_SHOWNOACTIVATE);
                    break;
                }
                case IDM_TOGGLE_STARS: {
                    HWND s = FindWindowW(L"TinyStarsWnd", NULL);
                    if (s) ShowWindow(s, IsWindowVisible(s) ? SW_HIDE : SW_SHOWNOACTIVATE);
                    break;
                }
                case IDM_EXIT: SaveConfig(); PostQuitMessage(0); break;
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    g_hInst = hInst;

    InitDPI();
    InitPaths();
    LoadConfig();
    InitFonts();
    LoadNotes();

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WidgetProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"TinyTasksWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    g_hwnd = CreateWindowExW(
        exStyle, L"TinyTasksWnd", L"TinyTasks", WS_POPUP,
        g_x, g_y, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);

    ApplyZOrder();
    RenderTasks();

    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = TRAY_ICON_ID;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wcscpy(g_nid.szTip, L"Tiny Tasks");
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    DeleteObject(g_fHeader); DeleteObject(g_fText);
    return 0;
}
