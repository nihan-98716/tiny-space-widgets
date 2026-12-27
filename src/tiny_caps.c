#define UNICODE
#define _UNICODE
#include <windows.h>
#include <math.h>
#include <stdint.h>

#define WIN_W 560
#define WIN_H 160
#define TIMER_ANIM 1
#define TIMER_READ 2
#define WM_KEY_TRIGGER (WM_USER + 1)

#define ANIM_MS 720.0f

static HWND g_hwnd = NULL;
static HWND g_veilWnd = NULL;
static int  g_lastVeilA = -1;

static HHOOK g_kbHook = NULL;
static HFONT g_fontMain = NULL;
static HFONT g_fontSub = NULL;

static HDC g_memDC = NULL;
static HBITMAP g_bmp = NULL;
static HBITMAP g_oldBmp = NULL;
static DWORD *g_bits = NULL;

static DWORD g_startTick = 0;
static BOOL g_animating = FALSE;
static int g_pendingVk = 0;
static wchar_t g_label[32] = L"CAPS LOCK";
static BOOL g_stateOn = FALSE;

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float smoothstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static void SetVeilAlpha(int a) {
    if (!g_veilWnd) return;
    if (a < 0) a = 0;
    if (a > 200) a = 200;
    if (a == g_lastVeilA) return;
    g_lastVeilA = a;
    if (a == 0) {
        ShowWindow(g_veilWnd, SW_HIDE);
    } else {
        if (!IsWindowVisible(g_veilWnd)) {
            int sw = GetSystemMetrics(SM_CXSCREEN);
            int sh = GetSystemMetrics(SM_CYSCREEN);
            SetWindowPos(g_veilWnd, HWND_TOPMOST, 0, 0, sw, sh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        SetLayeredWindowAttributes(g_veilWnd, 0, (BYTE)a, LWA_ALPHA);
    }
}

static void BlendPx(int x, int y, float r, float g, float b, float a) {
    if (x < 0 || x >= WIN_W || y < 0 || y >= WIN_H || a <= 0.002f) return;
    if (a > 1.0f) a = 1.0f;
    DWORD *dst = &g_bits[y * WIN_W + x];
    int dr = (*dst >> 16) & 0xFF;
    int dg = (*dst >> 8) & 0xFF;
    int db = (*dst) & 0xFF;
    int da = (*dst >> 24) & 0xFF;

    float nr = dr + r * a;
    float ng = dg + g * a;
    float nb = db + b * a;
    float na = da + 255.0f * a;
    if (nr > 255.0f) nr = 255.0f;
    if (ng > 255.0f) ng = 255.0f;
    if (nb > 255.0f) nb = 255.0f;
    if (na > 255.0f) na = 255.0f;
    *dst = ((DWORD)na << 24) | ((DWORD)nr << 16) | ((DWORD)ng << 8) | (DWORD)nb;
}

static void DrawGlowSeg(float x0, float y0, float x1, float y1,
                        float coreW, float glowW,
                        float cr, float cg, float cb,
                        float gr, float gg, float gb, float alpha) {
    if (alpha <= 0.003f) return;
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float pad = glowW + 2.0f;
    int minX = (int)((x0 < x1 ? x0 : x1) - pad);
    int maxX = (int)((x0 > x1 ? x0 : x1) + pad);
    int minY = (int)((y0 < y1 ? y0 : y1) - pad);
    int maxY = (int)((y0 > y1 ? y0 : y1) + pad);
    if (minX < 0) minX = 0;
    if (maxX >= WIN_W) maxX = WIN_W - 1;
    if (minY < 0) minY = 0;
    if (maxY >= WIN_H) maxY = WIN_H - 1;

    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float t = (len2 > 0.0001f) ? ((px - x0) * dx + (py - y0) * dy) / len2 : 0.0f;
            t = clampf(t, 0.0f, 1.0f);
            float cx = x0 + dx * t, cy = y0 + dy * t;
            float d = sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy));
            if (d > glowW) continue;

            float gInt = 1.0f - d / glowW;
            gInt = gInt * gInt * 0.65f;
            float cInt = (d < coreW) ? (1.0f - d / coreW) : 0.0f;
            float a = (gInt + cInt * 0.85f) * alpha;
            if (a > 0.003f) {
                float r = gr * gInt + cr * cInt;
                float g = gg * gInt + cg * cInt;
                float b = gb * gInt + cb * cInt;
                float m = r > g ? (r > b ? r : b) : (g > b ? g : b);
                if (m > 255.0f) { r *= 255.0f / m; g *= 255.0f / m; b *= 255.0f / m; }
                BlendPx(x, y, r, g, b, clampf(a, 0.0f, 1.0f));
            }
        }
    }
}

static void RenderTextPremul(const wchar_t *text, HFONT font, RECT *rc, UINT fmt,
                             float tr, float tg, float tb, float alpha) {
    if (alpha <= 0.005f) return;
    HDC tmpDC = CreateCompatibleDC(g_memDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = WIN_W;
    bmi.bmiHeader.biHeight = -WIN_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD *tBits = NULL;
    HBITMAP tBmp = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, (void**)&tBits, NULL, 0);
    HBITMAP oldB = (HBITMAP)SelectObject(tmpDC, tBmp);
    HFONT oldF = (HFONT)SelectObject(tmpDC, font);

    SetBkMode(tmpDC, TRANSPARENT);
    SetTextColor(tmpDC, RGB(255, 255, 255));
    DrawTextW(tmpDC, text, -1, rc, fmt);
    GdiFlush();

    for (int i = 0; i < WIN_W * WIN_H; i++) {
        DWORD p = tBits[i];
        int lum = (p >> 16) & 0xFF;
        if (lum > 10) {
            float a = powf(lum / 255.0f, 0.82f) * alpha;
            if (a > 1.0f) a = 1.0f;
            int x = i % WIN_W, y = i / WIN_W;
            BlendPx(x, y, tr, tg, tb, a);
        }
    }

    SelectObject(tmpDC, oldF);
    SelectObject(tmpDC, oldB);
    DeleteObject(tBmp);
    DeleteDC(tmpDC);
}

static void MeasureTextWidth(const wchar_t *text, HFONT font, int *outW) {
    HFONT oldF = (HFONT)SelectObject(g_memDC, font);
    SIZE sz = {0};
    GetTextExtentPoint32W(g_memDC, text, lstrlenW(text), &sz);
    SelectObject(g_memDC, oldF);
    *outW = sz.cx;
}

static void RenderFrame(float p) {
    ZeroMemory(g_bits, (size_t)WIN_W * (size_t)WIN_H * 4);

    // Accent color
    float ar = g_stateOn ? 56.0f  : 150.0f;
    float ag = g_stateOn ? 217.0f : 168.0f;
    float ab = g_stateOn ? 255.0f : 190.0f;

    // Background full-screen dimming veil (stronger dim, crisp in, smooth out)
    float veilIn = smoothstep(0.0f, 0.10f, p);
    float veilOut = 1.0f - smoothstep(0.44f, 1.0f, p);
    int veilA = (int)(veilIn * veilOut * veilOut * 155.0f);
    SetVeilAlpha(veilA);

    float fadeOut = 1.0f - smoothstep(0.58f, 1.0f, p);
    float fadeOutFast = fadeOut * fadeOut;

    float cy = WIN_H * 0.5f;
    float cx = WIN_W * 0.5f;

    // Measure actual text widths for tight, balanced centering
    const wchar_t *stateTxt = g_stateOn ? L"ON" : L"OFF";
    int wLabel = 0, wState = 0;
    MeasureTextWidth(g_label, g_fontSub, &wLabel);
    MeasureTextWidth(stateTxt, g_fontMain, &wState);
    int gap = 28; // space for thin diagonal divider
    int totalW = wLabel + gap + wState;
    int startX = (WIN_W - totalW) / 2;

    // --- Phase 1: Sharp diagonal razor slash + counter-flash ---
    float slashT = smoothstep(0.0f, 0.21f, p);
    float slashFade = 1.0f - smoothstep(0.24f, 0.56f, p);
    if (slashFade > 0.01f) {
        float sx0 = cx - 235.0f, sy0 = WIN_H - 18.0f;
        float sx1 = cx + 235.0f, sy1 = 18.0f;
        float head = clampf(slashT, 0.0f, 1.0f);
        float tail = clampf((p - 0.10f) / 0.24f, 0.0f, 1.0f);
        float x0 = sx0 + (sx1 - sx0) * tail;
        float y0 = sy0 + (sy1 - sy0) * tail;
        float x1 = sx0 + (sx1 - sx0) * head;
        float y1 = sy0 + (sy1 - sy0) * head;
        DrawGlowSeg(x0, y0, x1, y1, 1.3f, 5.0f,
                    255, 255, 255, ar, ag, ab, slashFade * 1.0f);
        // Ultra-sharp inner white razor edge
        DrawGlowSeg(x0, y0, x1, y1, 0.55f, 1.4f,
                    255, 255, 255, 255, 255, 255, slashFade * 1.0f);

        if (p > 0.04f) {
            float eOff = 10.0f * (1.0f - slashFade * 0.4f);
            DrawGlowSeg(x0 - eOff, y0 + eOff * 0.28f, x1 - eOff, y1 + eOff * 0.28f,
                        0.5f, 2.2f, ar, ag, ab, ar, ag, ab, slashFade * 0.60f);
        }

        // Crisp counter-slash cross-flash on peak impact
        if (p > 0.08f && p < 0.34f) {
            float cf = 1.0f - fabsf((p - 0.18f) / 0.16f);
            if (cf > 0.0f) {
                DrawGlowSeg(cx - 58.0f, cy - 35.0f, cx + 58.0f, cy + 35.0f,
                            0.65f, 2.4f, 255, 255, 255, ar, ag, ab, cf * 0.88f);
            }
        }
    }

    // --- Center horizontal energy scanline pulse ---
    if (p > 0.09f && p < 0.46f) {
        float sp = (p - 0.09f) / 0.37f;
        float span = (1.0f - powf(1.0f - sp, 3.0f)) * (WIN_W * 0.48f);
        float sa = (1.0f - sp) * (1.0f - sp) * 0.85f;
        DrawGlowSeg(cx - span, cy, cx + span, cy, 0.8f, 3.5f,
                    255, 255, 255, ar, ag, ab, sa);
    }

    // --- Razor-sharp angled brackets + kinetic top/bottom hairline rails ---
    float barIn = smoothstep(0.10f, 0.26f, p);
    float halfSpan = (totalW * 0.5f) + 28.0f;
    float spread = (1.0f - powf(1.0f - barIn, 3.0f)) * halfSpan;
    float shear = (1.0f - fadeOut) * 20.0f;
    float lineAlpha = barIn * fadeOutFast;
    if (lineAlpha > 0.01f) {
        float lx = cx - spread - shear;
        float rx = cx + spread + shear;

        DrawGlowSeg(lx - 12.0f, cy + 20.0f, lx + 8.0f, cy - 20.0f, 1.3f, 5.0f,
                    255, 255, 255, ar, ag, ab, lineAlpha * 1.0f);
        DrawGlowSeg(rx - 8.0f, cy + 20.0f, rx + 12.0f, cy - 20.0f, 1.3f, 5.0f,
                    255, 255, 255, ar, ag, ab, lineAlpha * 1.0f);

        // Short horizontal razor ticks extending inward
        DrawGlowSeg(lx + 8.0f, cy - 20.0f, lx + 48.0f, cy - 20.0f, 0.9f, 3.0f,
                    255, 255, 255, ar, ag, ab, lineAlpha * 0.82f);
        DrawGlowSeg(rx - 48.0f, cy + 20.0f, rx - 8.0f, cy + 20.0f, 0.9f, 3.0f,
                    255, 255, 255, ar, ag, ab, lineAlpha * 0.82f);

        // Thin framing rails sweeping across top & bottom
        float railW = (1.0f - powf(1.0f - barIn, 3.0f)) * (totalW * 0.42f);
        DrawGlowSeg(cx - railW, cy - 26.0f, cx + railW, cy - 26.0f, 0.6f, 2.2f,
                    ar, ag, ab, ar, ag, ab, lineAlpha * 0.38f);
        DrawGlowSeg(cx - railW, cy + 26.0f, cx + railW, cy + 26.0f, 0.6f, 2.2f,
                    ar, ag, ab, ar, ag, ab, lineAlpha * 0.38f);
    }

    // --- Text reveal (CAPS LOCK / ON) ---
    float textIn = smoothstep(0.13f, 0.30f, p);
    float textAlpha = textIn * fadeOut;
    if (textAlpha > 0.01f) {
        int slide = (int)((1.0f - textIn) * 10.0f - (1.0f - fadeOut) * 8.0f);
        RECT rMain  = { startX + slide, (int)cy - 22, startX + wLabel + 4 + slide, (int)cy + 24 };
        RECT rState = { startX + wLabel + gap - slide, (int)cy - 22, startX + totalW + 4 - slide, (int)cy + 24 };

        // Thin glowing diagonal divider between label and state
        float divX = (float)(startX + wLabel + gap / 2);
        DrawGlowSeg(divX - 4.0f, cy + 12.0f, divX + 4.0f, cy - 12.0f, 1.0f, 4.0f,
                    ar, ag, ab, ar, ag, ab, textAlpha * 0.85f);

        // Subtle colored halo behind ON/OFF
        RenderTextPremul(stateTxt, g_fontMain, &rState,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                         ar, ag, ab, textAlpha * (g_stateOn ? 0.45f : 0.25f));

        // Crisp label
        RenderTextPremul(g_label, g_fontSub, &rMain,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                         235, 242, 250, textAlpha * 0.96f);

        // Crisp state
        RenderTextPremul(stateTxt, g_fontMain, &rState,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                         g_stateOn ? 115.0f : 185.0f,
                         g_stateOn ? 236.0f : 196.0f,
                         g_stateOn ? 255.0f : 212.0f,
                         textAlpha);
    }

    // --- Dynamic tapered sparks bursting from center impact ---
    if (p > 0.10f && p < 0.78f) {
        float sp = (p - 0.10f) / 0.68f;
        float sa = (1.0f - sp) * (1.0f - sp) * 0.90f;
        for (int i = 0; i < 10; i++) {
            float ang = (i * 0.6283185f) + 0.28f;
            float dist = 34.0f + sp * (96.0f + (i % 3) * 28.0f);
            float len = (12.0f + (i % 2) * 6.0f) * (1.0f - sp * 0.55f);
            float sx = cx + cosf(ang) * dist;
            float sy = cy + sinf(ang) * dist * 0.44f;
            float ex = cx + cosf(ang) * (dist + len);
            float ey = cy + sinf(ang) * (dist + len) * 0.44f;
            DrawGlowSeg(sx, sy, ex, ey, 1.1f, 3.8f, 255, 255, 255, ar, ag, ab, sa);
        }
    }

    // Push layered update
    HDC screenDC = GetDC(NULL);
    POINT ptSrc = {0, 0};
    SIZE winSz = {WIN_W, WIN_H};
    int wx = (GetSystemMetrics(SM_CXSCREEN) - WIN_W) / 2;
    int wy = (GetSystemMetrics(SM_CYSCREEN) - WIN_H) / 2;
    POINT ptDst = {wx, wy};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, &ptDst, &winSz, g_memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, screenDC);
}

static void StartFlash(int vk) {
    if (vk == VK_CAPITAL) {
        lstrcpyW(g_label, L"CAPS LOCK");
        g_stateOn = (GetKeyState(VK_CAPITAL) & 1) != 0;
    } else if (vk == VK_NUMLOCK) {
        lstrcpyW(g_label, L"NUM LOCK");
        g_stateOn = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    } else {
        return;
    }

    g_startTick = GetTickCount();
    g_animating = TRUE;
    // Keep veil behind the OSD window, both topmost
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(g_veilWnd, HWND_TOPMOST, 0, 0, sw, sh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    RenderFrame(0.0f);
    SetTimer(g_hwnd, TIMER_ANIM, 16, NULL);
}

static LRESULT CALLBACK LowLevelKbProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && g_hwnd) {
        KBDLLHOOKSTRUCT *kb = (KBDLLHOOKSTRUCT *)lp;
        if (kb->vkCode == VK_CAPITAL || kb->vkCode == VK_NUMLOCK) {
            PostMessageW(g_hwnd, WM_KEY_TRIGGER, (WPARAM)kb->vkCode, 0);
        }
    }
    return CallNextHookEx(g_kbHook, nCode, wp, lp);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_KEY_TRIGGER:
        g_pendingVk = (int)wp;
        SetTimer(hwnd, TIMER_READ, 18, NULL);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_READ) {
            KillTimer(hwnd, TIMER_READ);
            StartFlash(g_pendingVk);
        } else if (wp == TIMER_ANIM) {
            DWORD elapsed = GetTickCount() - g_startTick;
            float p = (float)elapsed / ANIM_MS;
            if (p >= 1.0f) {
                KillTimer(hwnd, TIMER_ANIM);
                g_animating = FALSE;
                ShowWindow(hwnd, SW_HIDE);
                SetVeilAlpha(0);
                SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            } else {
                RenderFrame(p);
            }
        }
        return 0;
    case WM_DESTROY:
        if (g_kbHook) UnhookWindowsHookEx(g_kbHook);
        if (g_memDC) {
            SelectObject(g_memDC, g_oldBmp);
            DeleteObject(g_bmp);
            DeleteDC(g_memDC);
        }
        if (g_fontMain) DeleteObject(g_fontMain);
        if (g_fontSub) DeleteObject(g_fontSub);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void SaveBmpBuffer(const wchar_t *path, DWORD *bits, int w, int h) {
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down BMP
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD imgSize = (DWORD)(w * h * 4);

    // Composite premul ARGB over dark moody background (#0A0C10)
    DWORD *out = (DWORD *)HeapAlloc(GetProcessHeap(), 0, imgSize);
    if (!out) return;
    for (int i = 0; i < w * h; i++) {
        DWORD p = bits[i];
        int a = (p >> 24) & 0xFF;
        int r = (p >> 16) & 0xFF;
        int g = (p >> 8) & 0xFF;
        int b = p & 0xFF;
        int br = 10, bg = 12, bb = 16;
        int or_ = r + (br * (255 - a)) / 255;
        int og_ = g + (bg * (255 - a)) / 255;
        int ob_ = b + (bb * (255 - a)) / 255;
        if (or_ > 255) or_ = 255;
        if (og_ > 255) og_ = 255;
        if (ob_ > 255) ob_ = 255;
        out[i] = 0xFF000000u | ((DWORD)or_ << 16) | ((DWORD)og_ << 8) | (DWORD)ob_;
    }

    BITMAPFILEHEADER bfh = {0};
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + imgSize;

    HANDLE hf = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(hf, &bfh, sizeof(bfh), &wr, NULL);
        WriteFile(hf, &bmi.bmiHeader, sizeof(BITMAPINFOHEADER), &wr, NULL);
        WriteFile(hf, out, imgSize, &wr, NULL);
        CloseHandle(hf);
    }
    HeapFree(GetProcessHeap(), 0, out);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)nShow;
    BOOL snap = (lpCmd && strstr(lpCmd, "/snap"));

    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Global\\TinyCapsMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    AddFontResourceExW(L"C:\\Users\\ASUS\\widgets\\fonts\\Orbitron.ttf", FR_PRIVATE, 0);

    g_fontMain = CreateFontW(-28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Orbitron");
    g_fontSub  = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Orbitron");

    // Full-screen background dimming veil window
    WNDCLASSEXW vc = { sizeof(vc) };
    vc.lpfnWndProc = DefWindowProcW;
    vc.hInstance = hInst;
    vc.lpszClassName = L"TinyCapsVeilWnd";
    vc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&vc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    g_veilWnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"TinyCapsVeilWnd", L"", WS_POPUP,
        0, 0, sw, sh, NULL, NULL, hInst, NULL
    );
    SetLayeredWindowAttributes(g_veilWnd, 0, 0, LWA_ALPHA);

    // Main OSD slash window
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"TinyCapsWnd";
    RegisterClassExW(&wc);

    int wx = (sw - WIN_W) / 2;
    int wy = (sh - WIN_H) / 2;
    g_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"TinyCapsWnd", L"", WS_POPUP,
        wx, wy, WIN_W, WIN_H, NULL, NULL, hInst, NULL
    );
    if (!g_hwnd) return 1;

    HDC screenDC = GetDC(NULL);
    g_memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = WIN_W;
    bmi.bmiHeader.biHeight = -WIN_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&g_bits, NULL, 0);
    g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_bmp);
    ReleaseDC(NULL, screenDC);

    if (snap) {
        const wchar_t *labels[4] = { L"CAPS LOCK", L"CAPS LOCK", L"NUM LOCK", L"NUM LOCK" };
        BOOL states[4] = { TRUE, FALSE, TRUE, FALSE };
        const wchar_t *files[4] = {
            L"C:\\Users\\ASUS\\widgets\\snap_caps_on.bmp",
            L"C:\\Users\\ASUS\\widgets\\snap_caps_off.bmp",
            L"C:\\Users\\ASUS\\widgets\\snap_num_on.bmp",
            L"C:\\Users\\ASUS\\widgets\\snap_num_off.bmp"
        };
        for (int i = 0; i < 4; i++) {
            lstrcpyW(g_label, labels[i]);
            g_stateOn = states[i];
            RenderFrame(0.24f);
            SaveBmpBuffer(files[i], g_bits, WIN_W, WIN_H);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKbProc, hInst, 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (hMutex) CloseHandle(hMutex);
    return 0;
}
