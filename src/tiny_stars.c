#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "stars.h"

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#endif

#define TIMER_TICK   1
#define MAX_TWINKLES 10
#define MAX_METEORS  2
#define CONST_R      165.0f
#define CONST_SZ     360

static HWND g_constWnd = NULL;
static POINT g_lastConstPt = { -9999, -9999 };
static BOOL g_constVisible = FALSE;

typedef struct {
    HWND hwnd;
    int starIdx;
    float phase;
    float speed;
    float maxAlpha;
    int wait;
} Twinkle;

typedef struct {
    HWND hwnd;
    float progress;
    float speed;
    float maxAlpha;
    int wait;
    int x0, y0, w, h;
    float lx0, ly0, lx1, ly1;
} Meteor;

static HWND g_hProg = NULL;
static int g_sw = 0, g_sh = 0;
static Twinkle g_tw[MAX_TWINKLES];
static Meteor g_mt[MAX_METEORS];

static inline void BlendPxBuf(DWORD *buf, int w, int h, int x, int y, BYTE r, BYTE g, BYTE b, float a) {
    if (x < 0 || x >= w || y < 0 || y >= h || a <= 0.004f) return;
    if (a > 1.0f) a = 1.0f;
    DWORD dst = buf[y * w + x];
    float da = (float)((dst >> 24) & 0xFF) / 255.0f;
    float dr = (float)((dst >> 16) & 0xFF);
    float dg = (float)((dst >> 8) & 0xFF);
    float db = (float)(dst & 0xFF);
    float oa = a + da * (1.0f - a);
    float or_ = (float)r * a + dr * (1.0f - a);
    float og_ = (float)g * a + dg * (1.0f - a);
    float ob_ = (float)b * a + db * (1.0f - a);
    buf[y * w + x] = ((DWORD)(oa * 255.0f) << 24) | ((DWORD)or_ << 16) | ((DWORD)og_ << 8) | (DWORD)ob_;
}

static void DrawGlowDotBuf(DWORD *buf, int w, int h, float cx, float cy, float rad, BYTE r, BYTE g, BYTE b, float a) {
    int x0 = (int)floorf(cx - rad - 1), x1 = (int)ceilf(cx + rad + 1);
    int y0 = (int)floorf(cy - rad - 1), y1 = (int)ceilf(cy + rad + 1);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x - cx, dy = (float)y - cy;
            float d = sqrtf(dx*dx + dy*dy);
            if (d <= rad) {
                float cov = 1.0f - d / rad;
                BlendPxBuf(buf, w, h, x, y, r, g, b, cov * cov * a);
            }
        }
    }
}

static void DrawAALineBuf(DWORD *buf, int w, int h, float x0, float y0, float x1, float y1, BYTE r, BYTE g, BYTE b, float a) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx*dx + dy*dy);
    if (len < 1.0f) return;
    int steps = (int)ceilf(len);
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / (float)steps;
        float px = x0 + dx * t, py = y0 + dy * t;
        int ix = (int)px, iy = (int)py;
        float fx = px - (float)ix, fy = py - (float)iy;
        BlendPxBuf(buf, w, h, ix,     iy,     r, g, b, a * (1.0f - fx) * (1.0f - fy));
        BlendPxBuf(buf, w, h, ix + 1, iy,     r, g, b, a * fx * (1.0f - fy));
        BlendPxBuf(buf, w, h, ix,     iy + 1, r, g, b, a * (1.0f - fx) * fy);
        BlendPxBuf(buf, w, h, ix + 1, iy + 1, r, g, b, a * fx * fy);
    }
}

static void ResetTwinkle(Twinkle *t) {
    t->starIdx = rand() % STAR_COUNT;
    t->phase = 0.0f;
    t->speed = 0.03f + (float)(rand() % 35) * 0.001f;
    t->maxAlpha = 0.45f + (float)(rand() % 45) * 0.01f;
    t->wait = 0;
    int sx = (int)(g_stars[t->starIdx][0] * (float)g_sw) - 6;
    int sy = (int)(g_stars[t->starIdx][1] * (float)g_sh) - 6;
    SetWindowPos(t->hwnd, NULL, sx, sy, 12, 12, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void RenderTwinkle(Twinkle *t) {
    int sz = 12;
    HDC screenDC = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz;
    bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    ZeroMemory(bits, (size_t)sz * (size_t)sz * 4);

    float pulse = sinf(t->phase);
    float a = pulse * t->maxAlpha;
    DrawGlowDotBuf(bits, sz, sz, 6.0f, 6.0f, 2.5f + pulse * 1.8f, 235, 248, 255, a);

    POINT ptSrc = {0, 0};
    SIZE winSz = {sz, sz};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(t->hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screenDC);
}

static void ResetMeteor(Meteor *m) {
    // Natural diagonal shooting star across upper/mid sky
    int ax = (int)((0.15f + (float)(rand() % 75) * 0.01f) * (float)g_sw);
    int ay = (int)((0.04f + (float)(rand() % 40) * 0.01f) * (float)g_sh);
    int len = 140 + rand() % 140;
    float dir = (rand() % 2 == 0) ? -1.0f : 1.0f;
    int bx = ax + (int)(dir * len * 0.85f);
    int by = ay + (int)(len * 0.45f);
    int pad = 10;

    m->x0 = (ax < bx ? ax : bx) - pad;
    m->y0 = (ay < by ? ay : by) - pad;
    m->w = abs(bx - ax) + pad * 2;
    m->h = abs(by - ay) + pad * 2;
    m->lx0 = (float)(ax - m->x0); m->ly0 = (float)(ay - m->y0);
    m->lx1 = (float)(bx - m->x0); m->ly1 = (float)(by - m->y0);
    m->progress = 0.0f;
    m->speed = 0.025f + (float)(rand() % 20) * 0.001f;
    m->maxAlpha = 0.65f + (float)(rand() % 30) * 0.01f;
    m->wait = 0;

    SetWindowPos(m->hwnd, NULL, m->x0, m->y0, m->w, m->h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    HWND pet = FindWindowW(L"TinyPetWnd", NULL);
    if (pet) PostMessageW(pet, WM_USER + 78, (WPARAM)ax, (LPARAM)ay);
}

static void RenderMeteor(Meteor *m) {
    HDC screenDC = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = m->w;
    bmi.bmiHeader.biHeight = -m->h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    ZeroMemory(bits, (size_t)m->w * (size_t)m->h * 4);

    float dx = m->lx1 - m->lx0, dy = m->ly1 - m->ly0;
    float len = sqrtf(dx*dx + dy*dy);
    float xe = m->lx0 + dx * m->progress;
    float ye = m->ly0 + dy * m->progress;
    float tailLen = fminf(68.0f, len * 0.5f);
    if (m->progress > 0.72f) tailLen *= (1.0f - (m->progress - 0.72f) / 0.28f);

    if (tailLen > 1.0f && len > 1.0f) {
        float ux = dx / len, uy = dy / len;
        int steps = 20;
        for (int k = 0; k < steps; k++) {
            float t0 = (float)k / (float)steps, t1 = (float)(k + 1) / (float)steps;
            DrawAALineBuf(bits, m->w, m->h,
                          xe - ux * tailLen * (1.0f - t0), ye - uy * tailLen * (1.0f - t0),
                          xe - ux * tailLen * (1.0f - t1), ye - uy * tailLen * (1.0f - t1),
                          200, 236, 255, m->maxAlpha * t1 * t1);
        }
        DrawGlowDotBuf(bits, m->w, m->h, xe, ye, 2.8f, 255, 255, 255, m->maxAlpha);
    }

    POINT ptSrc = {0, 0};
    SIZE winSz = {m->w, m->h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(m->hwnd, screenDC, NULL, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screenDC);
}

static void UpdateConstellation(void) {
    if (!g_constWnd) return;
    POINT pt;
    if (!GetCursorPos(&pt)) return;
    if (pt.x == g_lastConstPt.x && pt.y == g_lastConstPt.y) return;
    g_lastConstPt = pt;

    // Collect mapped stars within CONST_R of the cursor
    int idx[STAR_COUNT];
    float sx[STAR_COUNT], sy[STAR_COUNT], sd[STAR_COUNT];
    int cnt = 0;
    for (int i = 0; i < STAR_COUNT; i++) {
        float px = g_stars[i][0] * (float)g_sw;
        float py = g_stars[i][1] * (float)g_sh;
        float dx = px - (float)pt.x;
        float dy = py - (float)pt.y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d <= CONST_R) {
            idx[cnt] = i;
            sx[cnt] = px;
            sy[cnt] = py;
            sd[cnt] = d;
            cnt++;
            if (cnt >= 16) break;
        }
    }

    if (cnt == 0) {
        if (g_constVisible) {
            ShowWindow(g_constWnd, SW_HIDE);
            g_constVisible = FALSE;
        }
        return;
    }

    int ox = pt.x - CONST_SZ / 2;
    int oy = pt.y - CONST_SZ / 2;

    HDC screenDC = GetDC(NULL);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = CONST_SZ;
    bmi.bmiHeader.biHeight = -CONST_SZ;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD *bits = NULL;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    ZeroMemory(bits, (size_t)CONST_SZ * (size_t)CONST_SZ * 4);

    float cx = (float)(CONST_SZ / 2);
    float cy = (float)(CONST_SZ / 2);

    // 1. Hairline links from cursor to nearby stars
    for (int i = 0; i < cnt; i++) {
        float lx = sx[i] - (float)ox;
        float ly = sy[i] - (float)oy;
        float fade = 1.0f - (sd[i] / CONST_R);
        fade = fade * sqrtf(fade);
        DrawAALineBuf(bits, CONST_SZ, CONST_SZ, cx, cy, lx, ly, 185, 226, 255, fade * 0.62f);
        DrawGlowDotBuf(bits, CONST_SZ, CONST_SZ, lx, ly, 3.6f, 235, 248, 255, fade * 0.85f);
    }

    // 2. Constellation web links between nearby stars
    for (int i = 0; i < cnt; i++) {
        for (int j = i + 1; j < cnt; j++) {
            float dx = sx[i] - sx[j];
            float dy = sy[i] - sy[j];
            float d = sqrtf(dx * dx + dy * dy);
            if (d < 165.0f) {
                float fi = 1.0f - (sd[i] / CONST_R);
                float fj = 1.0f - (sd[j] / CONST_R);
                float fd = 1.0f - (d / 165.0f);
                float a = sqrtf(fi * fj) * fd * 0.72f;
                if (a > 0.01f) {
                    DrawAALineBuf(bits, CONST_SZ, CONST_SZ,
                                sx[i] - (float)ox, sy[i] - (float)oy,
                                sx[j] - (float)ox, sy[j] - (float)oy,
                                205, 234, 255, a);
                }
            }
        }
    }

    POINT ptDst = { ox, oy };
    POINT ptSrc = { 0, 0 };
    SIZE winSz = { CONST_SZ, CONST_SZ };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_constWnd, screenDC, &ptDst, &winSz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    if (!g_constVisible) {
        SetWindowPos(g_constWnd, NULL, ox, oy, CONST_SZ, CONST_SZ, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_constVisible = TRUE;
    }

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screenDC);
}

static LRESULT CALLBACK StarsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_MINIMIZE) return 0;
    if (msg == WM_WINDOWPOSCHANGING) {
        WINDOWPOS *pwp = (WINDOWPOS *)lp;
        if (!(pwp->flags & SWP_NOZORDER)) pwp->hwndInsertAfter = HWND_BOTTOM;
    }
    if (msg == WM_TIMER && wp == TIMER_TICK) {
        for (int i = 0; i < MAX_TWINKLES; i++) {
            Twinkle *t = &g_tw[i];
            if (t->wait > 0) {
                t->wait--;
                if (t->wait == 0) ResetTwinkle(t);
            } else {
                t->phase += t->speed;
                if (t->phase >= 3.14159265f) {
                    ShowWindow(t->hwnd, SW_HIDE);
                    t->wait = 15 + rand() % 70;
                } else {
                    RenderTwinkle(t);
                }
            }
        }
        for (int i = 0; i < MAX_METEORS; i++) {
            Meteor *m = &g_mt[i];
            if (m->wait > 0) {
                m->wait--;
                if (m->wait == 0) ResetMeteor(m);
            } else {
                m->progress += m->speed;
                if (m->progress >= 1.0f) {
                    ShowWindow(m->hwnd, SW_HIDE);
                    m->wait = 65 + rand() % 130;
                } else {
                    RenderMeteor(m);
                }
            }
        }
        UpdateConstellation();
        static int trimTick = 0;
        if (++trimTick >= 300) {
            trimTick = 0;
            if (!g_constVisible) {
                SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            }
        }
        return 0;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    srand((unsigned int)time(NULL));

    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        typedef BOOL (WINAPI *PFN_SetDpiCtx)(HANDLE);
        PFN_SetDpiCtx pSetCtx = (PFN_SetDpiCtx)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        if (pSetCtx) pSetCtx((HANDLE)-4);
        else SetProcessDPIAware();
    }

    g_sw = GetSystemMetrics(SM_CXSCREEN);
    g_sh = GetSystemMetrics(SM_CYSCREEN);
    g_hProg = FindWindowW(L"Progman", NULL);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = StarsProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"TinyStarsWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    for (int i = 0; i < MAX_TWINKLES; i++) {
        g_tw[i].hwnd = CreateWindowExW(exStyle, L"TinyStarsWnd", L"TinyTwinkle", WS_POPUP, 0, 0, 12, 12, NULL, NULL, hInst, NULL);
        if (g_hProg) SetWindowLongPtrW(g_tw[i].hwnd, GWLP_HWNDPARENT, (LONG_PTR)g_hProg);
        g_tw[i].wait = 1 + rand() % 80;
    }
    for (int i = 0; i < MAX_METEORS; i++) {
        g_mt[i].hwnd = CreateWindowExW(exStyle, L"TinyStarsWnd", L"TinyMeteor", WS_POPUP, 0, 0, 10, 10, NULL, NULL, hInst, NULL);
        if (g_hProg) SetWindowLongPtrW(g_mt[i].hwnd, GWLP_HWNDPARENT, (LONG_PTR)g_hProg);
        g_mt[i].wait = 20 + rand() % 90;
    }
    g_constWnd = CreateWindowExW(exStyle, L"TinyStarsWnd", L"TinyConstellation", WS_POPUP, 0, 0, CONST_SZ, CONST_SZ, NULL, NULL, hInst, NULL);
    if (g_hProg) SetWindowLongPtrW(g_constWnd, GWLP_HWNDPARENT, (LONG_PTR)g_hProg);
    SetWindowPos(g_constWnd, HWND_BOTTOM, 0, 0, CONST_SZ, CONST_SZ, SWP_NOACTIVATE);

    SetTimer(g_tw[0].hwnd, TIMER_TICK, 33, NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
