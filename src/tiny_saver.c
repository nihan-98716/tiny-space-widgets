#define UNICODE
#define _UNICODE
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#define IDLE_TIMEOUT_MS (3 * 60 * 1000)
#define TIMER_IDLE  1
#define TIMER_FRAME 2

#define MAX_COLS 480
#define MAX_ROWS 240
#define MAX_SHOOTS 4

static HWND  g_hwnd = NULL;
static HHOOK g_kbHook = NULL;
static HFONT g_font = NULL;
static int   g_sw = 1920, g_sh = 1080;
static int   g_cw = 8, g_ch = 15;
static int   g_cols = 120, g_rows = 40;
static BOOL  g_active = FALSE;
static DWORD g_frame = 0;
static DWORD g_openTick = 0;
static POINT g_openPt = {0};

// Backbuffer allocated ONLY while active
static HDC     g_memDC = NULL;
static HBITMAP g_bmp = NULL;
static HBITMAP g_oldBmp = NULL;

static wchar_t  g_grid[MAX_ROWS][MAX_COLS];
static uint32_t g_col[MAX_ROWS][MAX_COLS]; // RGB
static uint8_t  g_pri[MAX_ROWS][MAX_COLS]; // priority / brightness

static float hash2(int x, int y) {
    unsigned int n = (unsigned int)(x * 374761393 + y * 668265263);
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)((n ^ (n >> 16)) & 0xFFFF) / 65535.0f;
}

static float hash1(int x) {
    return hash2(x, 17);
}

static void PutCell(int c, int r, wchar_t ch, int rr, int gg, int bb, int pri) {
    if (c < 0 || c >= g_cols || r < 0 || r >= g_rows) return;
    if (pri <= 0) return;
    if (pri > 255) pri = 255;
    if (pri >= g_pri[r][c]) {
        if (rr < 0) rr = 0;
        if (gg < 0) gg = 0;
        if (bb < 0) bb = 0;
        if (rr > 255) rr = 255;
        if (gg > 255) gg = 255;
        if (bb > 255) bb = 255;
        g_grid[r][c] = ch;
        g_col[r][c] = RGB(rr, gg, bb);
        g_pri[r][c] = (uint8_t)pri;
    }
}

typedef struct {
    float x, y, vx, vy, len;
    int life, maxLife;
    int warm; // 0 = cool ice-blue, 1 = soft amber-white
} Shoot;

static Shoot g_shoots[MAX_SHOOTS];

static void InitShoots(void) {
    for (int i = 0; i < MAX_SHOOTS; i++) g_shoots[i].life = 0;
    // Kick off one meteor immediately on open
    g_shoots[0].x = g_cols * 0.22f;
    g_shoots[0].y = g_rows * 0.14f;
    g_shoots[0].vx = 1.65f;
    g_shoots[0].vy = 0.56f;
    g_shoots[0].len = 18.0f;
    g_shoots[0].maxLife = 42;
    g_shoots[0].life = 42;
    g_shoots[0].warm = 0;
}

static void UpdateShoots(void) {
    for (int i = 0; i < MAX_SHOOTS; i++) {
        Shoot *s = &g_shoots[i];
        if (s->life <= 0) {
            if ((rand() % 100) < 2) {
                BOOL fromLeft = (rand() % 2) == 0;
                s->x = fromLeft ? (float)(rand() % (g_cols / 2 + 1))
                                : (float)(g_cols / 2 + rand() % (g_cols / 2 + 1));
                s->y = (float)(rand() % (g_rows / 3 + 1));
                float spd = 1.35f + (float)(rand() % 80) * 0.01f;
                s->vx = fromLeft ? spd : -spd;
                s->vy = 0.42f + (float)(rand() % 30) * 0.01f;
                s->len = 14.0f + (float)(rand() % 12);
                s->maxLife = 34 + rand() % 28;
                s->life = s->maxLife;
                s->warm = (rand() % 4 == 0) ? 1 : 0;
            }
        } else {
            s->x += s->vx;
            s->y += s->vy;
            s->life--;
            float lifeT = (float)s->life / (float)s->maxLife;
            float env = sinf(lifeT * 3.14159265f);
            if (env < 0.0f) env = 0.0f;
            float f = env * 0.85f + lifeT * 0.25f;
            if (f > 1.0f) f = 1.0f;

            for (int k = 0; k < (int)s->len; k++) {
                float kf = 1.0f - (float)k / s->len;
                int cx = (int)(s->x - s->vx * k * 0.48f);
                int cy = (int)(s->y - s->vy * k * 0.48f);
                if (cy > g_rows - 6) continue;

                float br = f * kf * kf;
                int rr, gg, bb;
                if (k == 0) {
                    rr = (int)(255 * f); gg = (int)(255 * f); bb = (int)(255 * f);
                } else if (s->warm) {
                    rr = (int)(245 * br); gg = (int)(220 * br); bb = (int)(185 * br);
                } else {
                    rr = (int)(175 * br); gg = (int)(218 * br); bb = (int)(255 * br);
                }
                wchar_t ch = (k == 0) ? L'*' :
                             (k == 1) ? L'+' :
                             (k < 5)  ? (s->vx > 0 ? L'\\' : L'/') :
                             (k < 10) ? L'-' :
                             (k < 14) ? L':' : L'.';
                int pri = 140 + (int)(br * 115.0f);
                PutCell(cx, cy, ch, rr, gg, bb, pri);
            }
        }
    }
}

static void DrawTree(int cx, int base, int h, int layer) {
    // layer: 0 = far/misty, 1 = mid, 2 = near/detailed
    float seed = hash1(cx * 13 + layer * 37);
    int rBase = (layer == 0) ? 26 : (layer == 1 ? 22 : 16);
    int gBase = (layer == 0) ? 34 : (layer == 1 ? 30 : 24);
    int bBase = (layer == 0) ? 48 : (layer == 1 ? 42 : 34);
    int pri   = (layer == 0) ? 115 : (layer == 1 ? 155 : 215);

    // Sharp spire tip with moonlight glint
    PutCell(cx, base - h, L'|', rBase + 38, gBase + 46, bBase + 62, pri);
    PutCell(cx, base - h + 1, L'^', rBase + 32, gBase + 40, bBase + 54, pri);

    float maxSpread = (layer == 2) ? 0.44f : (layer == 1 ? 0.38f : 0.32f);
    for (int k = 2; k < h; k++) {
        int y = base - h + k;
        float t = (float)k / (float)h;
        // Organic drooping conifer tier wave
        float tierWave = 0.72f + 0.28f * sinf(k * 1.15f + seed * 6.0f);
        float asymL = 0.90f + 0.22f * hash2(cx - 1, y);
        float asymR = 0.90f + 0.22f * hash2(cx + 1, y);
        int leftW  = (int)(h * t * maxSpread * tierWave * asymL) + 1;
        int rightW = (int)(h * t * maxSpread * tierWave * asymR) + 1;

        for (int dx = -leftW; dx <= rightW; dx++) {
            int x = cx + dx;
            float n = hash2(x, y);
            // Directional moonlight from top-left (-1, -1)
            float rel = (dx < 0) ? (float)(-dx) / (float)(leftW + 1)
                                 : (float)(dx) / (float)(rightW + 1);
            BOOL leftSide = (dx <= 0);
            BOOL outerEdge = (dx == -leftW || dx == rightW);

            wchar_t ch;
            int rr = rBase, gg = gBase, bb = bBase;

            if (outerEdge) {
                if (leftSide) {
                    // Cool silver-blue moonlight rim on left bough tips
                    ch = (n > 0.5f) ? L'/' : L'_';
                    rr += (int)(44.0f * (1.0f - t * 0.3f));
                    gg += (int)(54.0f * (1.0f - t * 0.3f));
                    bb += (int)(74.0f * (1.0f - t * 0.3f));
                } else {
                    // Deep shadowed right tips
                    ch = (n > 0.5f) ? L'\\' : L',';
                    rr += 6; gg += 8; bb += 14;
                }
            } else if (dx == 0 && t > 0.76f) {
                // Dark trunk emerging near base
                ch = L'|';
                rr = 14; gg = 16; bb = 22;
            } else if (leftSide) {
                // Softly lit inner needles facing the sky
                float lit = 0.35f + rel * 0.65f;
                ch = (n > 0.72f) ? L'*' : (n > 0.45f ? L'^' : (n > 0.22f ? L':' : L'.'));
                rr += (int)(22.0f * lit);
                gg += (int)(28.0f * lit);
                bb += (int)(42.0f * lit);
            } else {
                // Rich dark shadowed right interior
                ch = (n > 0.68f) ? L'#' : (n > 0.38f ? L'A' : (n > 0.16f ? L';' : L':'));
                rr -= (int)(6.0f * rel);
                gg -= (int)(7.0f * rel);
                bb -= (int)(8.0f * rel);
            }
            PutCell(x, y, ch, rr, gg, bb, pri);
        }
    }
    // Trunk + ground contact shadow
    for (int s = -2; s <= 3; s++) {
        PutCell(cx + s, base, (s == 0) ? L'|' : L'_', 8, 10, 14, pri);
    }
}

static void DrawScene(float t) {
    // Clear grid
    for (int r = 0; r < g_rows; r++) {
        for (int c = 0; c < g_cols; c++) {
            g_grid[r][c] = L' ';
            g_col[r][c] = 0;
            g_pri[r][c] = 0;
        }
    }

    int horizon = (int)(g_rows * 0.86f);

    // 1. Sky: high-res curved Milky Way band with pale pastel nebula hues
    for (int r = 0; r < horizon + 4; r++) {
        float ry = (float)r / (float)g_rows;
        float horizGlow = (ry > 0.60f) ? ((ry - 0.60f) / 0.30f) : 0.0f;
        if (horizGlow > 1.0f) horizGlow = 1.0f;

        for (int c = 0; c < g_cols; c++) {
            float cxn = (float)c / (float)g_cols;
            float h = hash2(c, r);
            float h2 = hash2(c * 3 + 7, r * 5 + 11);

            // Smooth curved diagonal Milky Way axis
            float axis = 0.62f - 0.56f * cxn + sinf(cxn * 4.5f) * 0.042f;
            float dist = fabsf(ry - axis);
            float band = expf(-(dist * dist) / (2.0f * 0.095f * 0.095f));
            // Organic dark dust rift through core
            float rift = expf(-((dist - 0.012f) * (dist - 0.012f)) / (2.0f * 0.020f * 0.020f));
            float dust = band * (1.0f - rift * (0.42f + 0.38f * sinf(cxn * 21.0f + ry * 14.0f)));

            // Soft pastel nebula blend along band: lavender -> periwinkle -> pale rose -> misty cream
            float nebPhase = sinf(cxn * 5.2f + ry * 3.1f) * 0.5f + 0.5f;
            float nebRose  = sinf(cxn * 8.4f - ry * 4.0f) * 0.5f + 0.5f;
            float baseR = 135.0f + nebRose * 58.0f + nebPhase * 22.0f;   // pale lavender / blush
            float baseG = 138.0f + nebPhase * 38.0f + nebRose * 22.0f;   // soft mist
            float baseB = 186.0f + (1.0f - nebRose) * 42.0f;             // pastel periwinkle

            if (dust > 0.12f && h > (0.91f - dust * 0.36f)) {
                float tw = 0.78f + 0.22f * sinf(t * 1.4f + h * 60.0f);
                float I = dust * tw;
                wchar_t ch = (h2 > 0.90f && I > 0.55f) ? L'*' :
                             (h2 > 0.74f && I > 0.38f) ? L'+' :
                             (h2 > 0.52f) ? L':' :
                             (h2 > 0.30f) ? L',' :
                             (h2 > 0.14f) ? L'.' : L'`';
                int rr = (int)(baseR * I + 20.0f);
                int gg = (int)(baseG * I + 22.0f);
                int bb = (int)(baseB * I + 34.0f);
                PutCell(c, r, ch, rr, gg, bb, 25 + (int)(I * 90.0f));
            } else if (h > 0.989f) {
                // Crisp field stars
                float tw = 0.45f + 0.55f * sinf(t * (1.5f + h2 * 1.8f) + h * 130.0f);
                BOOL bright = (h > 0.9972f);
                wchar_t ch = bright ? L'*' : (h > 0.993f ? L'+' : L'.');
                int br = (int)((bright ? 245.0f : 175.0f) * tw);
                int rr = (h2 > 0.70f) ? br : (int)(br * 0.88f);
                int gg = (h2 > 0.70f) ? (int)(br * 0.92f) : (int)(br * 0.93f);
                int bb = (h2 > 0.70f) ? (int)(br * 0.84f) : br;
                PutCell(c, r, ch, rr, gg, bb, bright ? 130 : 68);
            } else if (horizGlow > 0.20f && h > 0.93f) {
                // Delicate pale-indigo horizon mist
                int v = (int)(horizGlow * 34.0f);
                PutCell(c, r, L'.', (int)(v * 1.05f), (int)(v * 1.15f), (int)(v * 1.65f), 14);
            }
        }
    }

    // 2. Shooting stars
    UpdateShoots();

    // 3. Asymmetric distant mountain range with varied peaks & jagged crests behind pines
    for (int c = 0; c < g_cols; c++) {
        float x = (float)c / (float)g_cols;
        float p1 = (1.0f - fabsf(x - 0.11f) * 6.8f) * 0.72f; if (p1 < 0) p1 = 0;
        float p2 = (1.0f - fabsf(x - 0.29f) * 4.9f) * 1.18f; if (p2 < 0) p2 = 0;
        float p3 = (1.0f - fabsf(x - 0.54f) * 5.8f) * 0.65f; if (p3 < 0) p3 = 0;
        float p4 = (1.0f - fabsf(x - 0.73f) * 4.2f) * 1.32f; if (p4 < 0) p4 = 0;
        float p5 = (1.0f - fabsf(x - 0.91f) * 6.2f) * 0.85f; if (p5 < 0) p5 = 0;
        float peak = p1;
        if (p2 > peak) peak = p2;
        if (p3 > peak) peak = p3;
        if (p4 > peak) peak = p4;
        if (p5 > peak) peak = p5;

        float crag = sinf(c * 0.23f) * 0.95f + cosf(c * 0.57f) * 0.65f + sinf(c * 1.13f) * 0.25f;
        int ridgeH = (int)(peak * (g_rows * 0.056f) + crag * 0.55f);
        if (ridgeH < 1) ridgeH = 1;
        int top = horizon - ridgeH;

        float slope = 0.0f;
        if (c > 0) {
            float xp = (float)(c - 1) / (float)g_cols;
            float q1 = (1.0f - fabsf(xp - 0.11f) * 6.8f) * 0.72f; if (q1 < 0) q1 = 0;
            float q2 = (1.0f - fabsf(xp - 0.29f) * 4.9f) * 1.18f; if (q2 < 0) q2 = 0;
            float q3 = (1.0f - fabsf(xp - 0.54f) * 5.8f) * 0.65f; if (q3 < 0) q3 = 0;
            float q4 = (1.0f - fabsf(xp - 0.73f) * 4.2f) * 1.32f; if (q4 < 0) q4 = 0;
            float q5 = (1.0f - fabsf(xp - 0.91f) * 6.2f) * 0.85f; if (q5 < 0) q5 = 0;
            float q = q1;
            if (q2 > q) q = q2;
            if (q3 > q) q = q3;
            if (q4 > q) q = q4;
            if (q5 > q) q = q5;
            slope = peak - q;
        }
        BOOL litSlope = (slope >= 0.0f);

        // Crisp snowy/moonlit crest
        PutCell(c, top, litSlope ? L'/' : L'\\',
                litSlope ? 120 : 48,
                litSlope ? 136 : 58,
                litSlope ? 168 : 78, 108);

        for (int r = top + 1; r < g_rows; r++) {
            float depth = (float)(r - top) / (float)(ridgeH + 6);
            if (depth > 1.0f) depth = 1.0f;
            float d = hash2(c, r);
            if (litSlope && depth < 0.30f && d > 0.35f) {
                // Faint moonlight snow cap shading
                int v = (int)((1.0f - depth / 0.30f) * 55.0f) + 38;
                PutCell(c, r, d > 0.70f ? L':' : L'.', v, (int)(v * 1.12f), (int)(v * 1.35f), 96);
            } else if (litSlope) {
                PutCell(c, r, d > 0.65f ? L'/' : (d > 0.30f ? L':' : L'.'), 30, 38, 54, 90);
            } else {
                PutCell(c, r, d > 0.68f ? L'\\' : (d > 0.35f ? L';' : L' '), 16, 22, 32, 86);
            }
        }
    }

    // 4. Staggered 3-layer pine forest (less crowded, natural slight height variations)
    for (int c = 0; c < g_cols; c++) {
        float h1 = hash1(c);
        float hill = sinf(c * 0.042f + 0.6f) * 2.2f + cosf(c * 0.10f) * 1.1f;
        int base = (int)(g_rows * 0.86f) - (int)(hill > 0 ? hill : 0);
        if (h1 > 0.87f) {
            int th = 6 + (int)(hash2(c, 3) * 5.0f);
            DrawTree(c, base, th, 0);
        }
    }
    for (int c = 2; c < g_cols - 2; c++) {
        float h2 = hash2(c, 41);
        float hill = sinf(c * 0.038f + 1.9f) * 1.9f + cosf(c * 0.09f) * 1.0f;
        int base = (int)(g_rows * 0.92f) - (int)(hill > 0 ? hill : 0);
        if (h2 > 0.91f) {
            int th = 10 + (int)(hash2(c, 7) * 7.0f);
            DrawTree(c, base, th, 1);
        }
    }
    for (int c = 4; c < g_cols - 4; c++) {
        float h3 = hash2(c, 83);
        if (h3 > 0.945f) {
            int th = 15 + (int)(hash2(c, 19) * 9.0f);
            DrawTree(c, g_rows - 1, th, 2);
            for (int r = g_rows - 4; r < g_rows; r++) {
                PutCell(c, r, L'|', 20, 24, 34, 230);
            }
        }
    }
    // Subtle low undergrowth (1-2 rows max, dark & quiet)
    for (int c = 0; c < g_cols; c++) {
        float bn = hash2(c, 77);
        if (bn > 0.35f) {
            int bh = (bn > 0.78f) ? 2 : 1;
            for (int k = 0; k < bh; k++) {
                int r = g_rows - 1 - k;
                PutCell(c, r, (k == bh - 1) ? L',' : L':', 10, 14, 20, 185);
            }
        }
    }
}

static void RenderSaver(void) {
    if (!g_active || !g_memDC) return;
    float t = (float)g_frame * 0.055f;
    DrawScene(t);

    RECT rc = {0, 0, g_sw, g_sh};
    FillRect(g_memDC, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    SetBkMode(g_memDC, TRANSPARENT);
    HFONT oldF = (HFONT)SelectObject(g_memDC, g_font);

    for (int r = 0; r < g_rows; r++) {
        for (int c = 0; c < g_cols; c++) {
            if (g_pri[r][c] == 0 || g_grid[r][c] == L' ') continue;
            SetTextColor(g_memDC, g_col[r][c]);
            TextOutW(g_memDC, c * g_cw, r * g_ch, &g_grid[r][c], 1);
        }
    }
    SelectObject(g_memDC, oldF);

    HDC hdc = GetDC(g_hwnd);
    BitBlt(hdc, 0, 0, g_sw, g_sh, g_memDC, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, hdc);
}

static void TrimRAM(void) {
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

static BOOL IsFullscreenAppActive(void) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == g_hwnd) return FALSE;
    wchar_t cls[64] = {0};
    GetClassNameW(fg, cls, 63);
    if (lstrcmpiW(cls, L"Progman") == 0 || lstrcmpiW(cls, L"WorkerW") == 0 ||
        lstrcmpiW(cls, L"Shell_TrayWnd") == 0) return FALSE;
    RECT rc;
    if (!GetWindowRect(fg, &rc)) return FALSE;
    return (rc.left <= 0 && rc.top <= 0 && rc.right >= g_sw && rc.bottom >= g_sh);
}

static void CloseSaver(void);

static LRESULT CALLBACK SaverKbProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && g_active && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        (void)lp;
        CloseSaver();
        return 1;
    }
    return CallNextHookEx(g_kbHook, nCode, wp, lp);
}

static void OpenSaver(void) {
    if (g_active) return;
    g_active = TRUE;
    g_sw = GetSystemMetrics(SM_CXSCREEN);
    g_sh = GetSystemMetrics(SM_CYSCREEN);
    g_cols = g_sw / g_cw;
    g_rows = g_sh / g_ch;
    if (g_cols > MAX_COLS) g_cols = MAX_COLS;
    if (g_rows > MAX_ROWS) g_rows = MAX_ROWS;

    InitShoots();
    g_frame = 0;
    g_openTick = GetTickCount();
    GetCursorPos(&g_openPt);

    HDC hdc = GetDC(NULL);
    g_memDC = CreateCompatibleDC(hdc);
    g_bmp = CreateCompatibleBitmap(hdc, g_sw, g_sh);
    g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_bmp);
    ReleaseDC(NULL, hdc);

    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, g_sw, g_sh, SWP_SHOWWINDOW);
    SetForegroundWindow(g_hwnd);
    ShowCursor(FALSE);
    if (!g_kbHook) {
        g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, SaverKbProc, GetModuleHandleW(NULL), 0);
    }
    RenderSaver();
    SetTimer(g_hwnd, TIMER_FRAME, 50, NULL); // 20 FPS
}

static void CloseSaver(void) {
    if (!g_active) return;
    g_active = FALSE;
    if (g_kbHook) {
        UnhookWindowsHookEx(g_kbHook);
        g_kbHook = NULL;
    }
    KillTimer(g_hwnd, TIMER_FRAME);
    ShowCursor(TRUE);
    ShowWindow(g_hwnd, SW_HIDE);

    if (g_memDC) {
        SelectObject(g_memDC, g_oldBmp);
        DeleteObject(g_bmp);
        DeleteDC(g_memDC);
        g_memDC = NULL;
        g_bmp = NULL;
    }
    TrimRAM();
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    (void)lp;
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_IDLE) {
            if (!g_active && !IsFullscreenAppActive()) {
                LASTINPUTINFO lii = { sizeof(lii) };
                if (GetLastInputInfo(&lii)) {
                    DWORD idle = GetTickCount() - lii.dwTime;
                    if (idle >= IDLE_TIMEOUT_MS) OpenSaver();
                }
            }
        } else if (wp == TIMER_FRAME) {
            g_frame++;
            RenderSaver();
        }
        return 0;
    case WM_MOUSEMOVE:
        if (g_active && (GetTickCount() - g_openTick) > 600) {
            POINT pt;
            GetCursorPos(&pt);
            if (abs(pt.x - g_openPt.x) > 16 || abs(pt.y - g_openPt.y) > 16) {
                CloseSaver();
            }
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        if (g_active) CloseSaver();
        return 0;
    case WM_DESTROY:
        CloseSaver();
        if (g_font) DeleteObject(g_font);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void SaveBmpFile(const wchar_t *path, HDC memDC, HBITMAP bmp, int w, int h) {
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = h; // bottom-up BMP
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD imgSize = (DWORD)(w * h * 4);
    BYTE *pixels = (BYTE *)HeapAlloc(GetProcessHeap(), 0, imgSize);
    if (!pixels) return;
    GetDIBits(memDC, bmp, 0, (UINT)h, pixels, &bmi, DIB_RGB_COLORS);

    BITMAPFILEHEADER bfh = {0};
    bfh.bfType = 0x4D42; // 'BM'
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + imgSize;

    HANDLE hf = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(hf, &bfh, sizeof(bfh), &wr, NULL);
        WriteFile(hf, &bmi.bmiHeader, sizeof(BITMAPINFOHEADER), &wr, NULL);
        WriteFile(hf, pixels, imgSize, &wr, NULL);
        CloseHandle(hf);
    }
    HeapFree(GetProcessHeap(), 0, pixels);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)nShow;
    BOOL preview = (lpCmd && (strstr(lpCmd, "/p") || strstr(lpCmd, "/preview")));
    BOOL snap    = (lpCmd && strstr(lpCmd, "/snap"));

    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Global\\TinySaverMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    AddFontResourceExW(L"C:\\Users\\ASUS\\widgets\\fonts\\JetBrainsMono-Medium.ttf", FR_PRIVATE, 0);
    g_font = CreateFontW(-8, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         NONANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"JetBrains Mono");

    HDC hdc = GetDC(NULL);
    HFONT oldF = (HFONT)SelectObject(hdc, g_font);
    TEXTMETRICW tm;
    GetTextMetricsW(hdc, &tm);
    g_cw = tm.tmAveCharWidth;
    g_ch = tm.tmHeight;
    SelectObject(hdc, oldF);
    ReleaseDC(NULL, hdc);

    if (snap) {
        g_sw = 1920; g_sh = 1080;
        g_cols = g_sw / g_cw;
        g_rows = g_sh / g_ch;
        if (g_cols > MAX_COLS) g_cols = MAX_COLS;
        if (g_rows > MAX_ROWS) g_rows = MAX_ROWS;
        InitShoots();
        for (int f = 0; f < 14; f++) { g_frame++; UpdateShoots(); }
        DrawScene(1.2f);
        HDC sdc = GetDC(NULL);
        HDC mdc = CreateCompatibleDC(sdc);
        HBITMAP mbmp = CreateCompatibleBitmap(sdc, g_sw, g_sh);
        HBITMAP oldB = (HBITMAP)SelectObject(mdc, mbmp);
        RECT rc = {0, 0, g_sw, g_sh};
        FillRect(mdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        SetBkMode(mdc, TRANSPARENT);
        HFONT oldF2 = (HFONT)SelectObject(mdc, g_font);
        for (int r = 0; r < g_rows; r++) {
            for (int c = 0; c < g_cols; c++) {
                if (g_pri[r][c] == 0 || g_grid[r][c] == L' ') continue;
                SetTextColor(mdc, g_col[r][c]);
                TextOutW(mdc, c * g_cw, r * g_ch, &g_grid[r][c], 1);
            }
        }
        SelectObject(mdc, oldF2);
        SaveBmpFile(L"C:\\Users\\ASUS\\widgets\\saver_preview.bmp", mdc, mbmp, g_sw, g_sh);
        SelectObject(mdc, oldB);
        DeleteObject(mbmp);
        DeleteDC(mdc);
        ReleaseDC(NULL, sdc);
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"TinySaverWnd";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        L"TinySaverWnd", L"", WS_POPUP,
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
        NULL, NULL, hInst, NULL
    );
    if (!g_hwnd) return 1;

    SetTimer(g_hwnd, TIMER_IDLE, 2000, NULL);
    TrimRAM();

    if (preview) {
        OpenSaver();
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (hMutex) CloseHandle(hMutex);
    return 0;
}
