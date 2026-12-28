#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <math.h>
#include <time.h>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#endif

#define TIMER_TICK 1
#define MAX_PART   48
#define VEL_HIST   5

#define WM_CELEBRATE (WM_USER + 77)
#define WM_METEOR    (WM_USER + 78)

enum {
    IDM_GO_TASKS   = 1001,
    IDM_SLEEP      = 1002,
    IDM_SIZE_UP    = 1003,
    IDM_SIZE_DOWN  = 1004,
    IDM_BLUSH      = 1005,
    IDM_BOW        = 1006,
    IDM_THEME_BASE = 1100,
    IDM_ALWAYS_TOP = 1200,
    IDM_EXIT       = 1201
};

typedef struct {
    float x, y, vx, vy, life, size;
    BYTE r, g, b;
} Particle;

typedef struct {
    float x, y;
    DWORD t;
} VelSample;

static const BYTE g_themes[5][3] = {
    { 56, 189, 248}, // Cyan
    {251, 191,  36}, // Amber
    { 52, 211, 153}, // Emerald
    {248, 113, 113}, // Crimson
    {241, 245, 249}  // Mono White
};
static int g_theme = 0;

static HINSTANCE g_hInst = NULL;
static HWND g_hwnd = NULL;
static int g_w = 0, g_h = 0;
static float g_dpiScale = 1.0f;
static float g_userScale = 1.0f;
static BOOL g_hoverWave = FALSE;
static BOOL g_alwaysOnTop = FALSE;
static BOOL g_sleeping = FALSE;
static BOOL g_blush = FALSE;
static BOOL g_bow = FALSE;
static BOOL g_manualSleep = FALSE;
static BOOL g_sleepOnLand = FALSE;
static BOOL g_fsSleep = FALSE;
static wchar_t g_iniPath[MAX_PATH];

// Physics
static float g_px = 400.0f, g_py = 200.0f;
static float g_vx = 0.0f, g_vy = 0.0f;
static float g_squash = 1.0f;
static float g_tilt = 0.0f;
static BOOL g_onGround = FALSE;

// Drag / throw velocity ring buffer
static BOOL g_dragging = FALSE;
static POINT g_dragOffset = {0, 0};
static VelSample g_vh[VEL_HIST];
static int g_vhIdx = 0;

// Mood & AI
static float g_targetX = 400.0f;
static int g_aiTimer = 60;
static int g_frame = 0;
static int g_blink = 0;
static int g_dizzyTimer = 0;
static int g_happyTimer = 0;
static int g_wakeWaveTimer = 0;
static int g_watchTimer = 0;
static int g_watchCooldown = 0;
static int g_floatTimer = 0;
static int g_stretchTimer = 0;
static int g_sleepDelay = 0;
static int g_blearyTimer = 0;
static float g_sleepOffX = -1.0f;
static float g_watchX = 0.0f, g_watchY = 0.0f;
static BOOL g_sitting = FALSE;
static int g_sitTimer = 0;
static int g_standTimer = 0;
static BOOL g_pendingJump = FALSE;
static float g_pendingJumpVy = 0.0f;
static float g_pendingJumpVx = 0.0f;

// Particles (thrusters + dust + sparkles)
static Particle g_parts[MAX_PART];

static float S(float px) { return px * g_dpiScale * g_userScale; }

static void UpdatePetSize(void) {
    g_w = (int)ceilf(S(110.0f));
    g_h = (int)ceilf(S(110.0f));
    if (g_hwnd) SetWindowPos(g_hwnd, NULL, (int)g_px, (int)g_py, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void InitDPI(void) {
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        typedef BOOL (WINAPI *PFN_SetDpiCtx)(HANDLE);
        PFN_SetDpiCtx pSetCtx = (PFN_SetDpiCtx)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        if (pSetCtx) pSetCtx((HANDLE)-4);
        else SetProcessDPIAware();
    }
    HDC dc = GetDC(NULL);
    g_dpiScale = (float)GetDeviceCaps(dc, LOGPIXELSX) / 96.0f;
    if (g_dpiScale < 1.0f) g_dpiScale = 1.0f;
    ReleaseDC(NULL, dc);
    g_w = (int)ceilf(S(110.0f));
    g_h = (int)ceilf(S(110.0f));
}

static void InitPaths(void) {
    DWORD len = GetModuleFileNameW(NULL, g_iniPath, MAX_PATH);
    while (len > 0 && g_iniPath[len - 1] != L'\\') len--;
    g_iniPath[len] = L'\0';
    wcscat(g_iniPath, L"tiny_pet.ini");
    g_theme = GetPrivateProfileIntW(L"General", L"Theme", 0, g_iniPath);
    if (g_theme < 0 || g_theme > 4) g_theme = 0;
    g_blush = GetPrivateProfileIntW(L"General", L"Blush", 0, g_iniPath) != 0;
    g_bow = GetPrivateProfileIntW(L"General", L"Bow", 0, g_iniPath) != 0;
    int sp = GetPrivateProfileIntW(L"General", L"ScalePct", 100, g_iniPath);
    if (sp < 70) sp = 70; if (sp > 200) sp = 200;
    g_userScale = (float)sp / 100.0f;
    UpdatePetSize();
}

static void SaveTheme(void) {
    wchar_t val[16];
    swprintf(val, 16, L"%d", g_theme);
    WritePrivateProfileStringW(L"General", L"Theme", val, g_iniPath);
    swprintf(val, 16, L"%d", (int)roundf(g_userScale * 100.0f));
    WritePrivateProfileStringW(L"General", L"ScalePct", val, g_iniPath);
    swprintf(val, 16, L"%d", g_blush ? 1 : 0);
    WritePrivateProfileStringW(L"General", L"Blush", val, g_iniPath);
    swprintf(val, 16, L"%d", g_bow ? 1 : 0);
    WritePrivateProfileStringW(L"General", L"Bow", val, g_iniPath);
}

static void SpawnPart(float x, float y, float vx, float vy, float size, BYTE r, BYTE g, BYTE b) {
    for (int i = 0; i < MAX_PART; i++) {
        if (g_parts[i].life <= 0.0f) {
            g_parts[i].x = x; g_parts[i].y = y;
            g_parts[i].vx = vx; g_parts[i].vy = vy;
            g_parts[i].life = 1.0f;
            g_parts[i].size = size;
            g_parts[i].r = r; g_parts[i].g = g; g_parts[i].b = b;
            return;
        }
    }
}

static inline void BlendPx(DWORD *buf, int x, int y, BYTE r, BYTE g, BYTE b, float a) {
    if (x < 0 || x >= g_w || y < 0 || y >= g_h || a <= 0.002f) return;
    if (a > 1.0f) a = 1.0f;
    DWORD dst = buf[y * g_w + x];
    float da = (float)((dst >> 24) & 0xFF) / 255.0f;
    float dr = (float)((dst >> 16) & 0xFF);
    float dg = (float)((dst >> 8) & 0xFF);
    float db = (float)(dst & 0xFF);
    float oa = a + da * (1.0f - a);
    float or_ = (float)r * a + dr * (1.0f - a);
    float og_ = (float)g * a + dg * (1.0f - a);
    float ob_ = (float)b * a + db * (1.0f - a);
    buf[y * g_w + x] = ((DWORD)(oa * 255.0f) << 24) | ((DWORD)or_ << 16) | ((DWORD)og_ << 8) | (DWORD)ob_;
}

static void FillRoundBox(DWORD *buf, float cx, float cy, float hw, float hh, float rad, float tilt, BYTE r, BYTE g, BYTE b, float alpha) {
    float ct = cosf(-tilt), st = sinf(-tilt);
    int x0 = (int)floorf(cx - hw - hh - 4), x1 = (int)ceilf(cx + hw + hh + 4);
    int y0 = (int)floorf(cy - hw - hh - 4), y1 = (int)ceilf(cy + hw + hh + 4);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float lx = dx * ct - dy * st;
            float ly = dx * st + dy * ct;
            float qx = fabsf(lx) - (hw - rad);
            float qy = fabsf(ly) - (hh - rad);
            float d = sqrtf(fmaxf(qx, 0.0f)*fmaxf(qx, 0.0f) + fmaxf(qy, 0.0f)*fmaxf(qy, 0.0f)) + fminf(fmaxf(qx, qy), 0.0f) - rad;
            float cov = 0.5f - d;
            if (cov > 0.0f) BlendPx(buf, x, y, r, g, b, cov * alpha);
        }
    }
}

static void FillCircle(DWORD *buf, float cx, float cy, float rad, BYTE r, BYTE g, BYTE b, float alpha) {
    int x0 = (int)floorf(cx - rad - 2), x1 = (int)ceilf(cx + rad + 2);
    int y0 = (int)floorf(cy - rad - 2), y1 = (int)ceilf(cy + rad + 2);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float d = sqrtf(dx*dx + dy*dy) - rad;
            float cov = 0.5f - d;
            if (cov > 0.0f) BlendPx(buf, x, y, r, g, b, cov * alpha);
        }
    }
}

static void RingCircle(DWORD *buf, float cx, float cy, float rad, float thick, BYTE r, BYTE g, BYTE b, float alpha) {
    int x0 = (int)floorf(cx - rad - 3), x1 = (int)ceilf(cx + rad + 3);
    int y0 = (int)floorf(cy - rad - 3), y1 = (int)ceilf(cy + rad + 3);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float d = fabsf(sqrtf(dx*dx + dy*dy) - rad) - thick * 0.5f;
            float cov = 0.5f - d;
            if (cov > 0.0f) BlendPx(buf, x, y, r, g, b, cov * alpha);
        }
    }
}

static BOOL IsFullscreenAppActive(void) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == g_hwnd) return FALSE;
    wchar_t cls[64] = {0};
    GetClassNameW(fg, cls, 64);
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0) return FALSE;
    if (IsZoomed(fg)) return TRUE;
    RECT wr;
    if (!GetWindowRect(fg, &wr)) return FALSE;
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof(MONITORINFO) };
    if (!GetMonitorInfoW(mon, &mi)) return FALSE;
    return (wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
            wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom);
}

static void RenderBot(void) {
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

    BYTE ar = g_themes[g_theme][0], ag = g_themes[g_theme][1], ab = g_themes[g_theme][2];
    float cx = g_w * 0.5f;
    float breathe = sinf((float)g_frame * 0.08f) * S(1.6f);
    float sqX = g_squash, sqY = 1.0f / g_squash;
    float footY = g_h - S(16.0f);

    // Dynamic height-aware ground shadow
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    float floorDist = fmaxf(0.0f, (float)(wa.bottom - g_h) - g_py);
    float shScale = fmaxf(0.35f, 1.0f - floorDist / S(320.0f));
    FillRoundBox(bits, cx, footY + S(2.0f), S(20.0f) * sqX * shScale, S(3.5f) * shScale, S(3.5f), 0.0f, 0, 0, 0, 0.35f * shScale);

    // Particles (thrusters, dust, sparkles)
    for (int i = 0; i < MAX_PART; i++) {
        if (g_parts[i].life > 0.0f) {
            FillCircle(bits, g_parts[i].x, g_parts[i].y, g_parts[i].size * g_parts[i].life, g_parts[i].r, g_parts[i].g, g_parts[i].b, g_parts[i].life * 0.9f);
        }
    }

    float walkBob = (g_onGround && fabsf(g_vx) > 0.3f) ? fabsf(sinf((float)g_frame * 0.35f)) * S(2.4f) : 0.0f;
    float sitDrop = g_sitting ? S(4.5f) : (g_standTimer > 0 ? S(4.5f) * ((float)g_standTimer / 18.0f) : 0.0f);
    float floatLift = 0.0f;
    float stretchLift = (g_stretchTimer > 0) ? sinf(((float)g_stretchTimer / 90.0f) * 3.14159265f) : 0.0f;
    if (stretchLift < 0.0f) stretchLift = 0.0f;
    float bodyCY = footY - S(18.0f) * sqY + breathe + sitDrop - walkBob - stretchLift * S(2.8f);
    float headCY = bodyCY - S(22.0f) * sqY - stretchLift * S(1.5f);

    // Legs (dangling swing when sitting, animated walk cycle when moving; always attached to body)
    if (g_sitting) {
        float swing = sinf((float)g_frame * 0.14f) * S(3.5f);
        FillRoundBox(bits, cx - S(8.0f) + swing * 0.4f, footY - S(2.0f) + fabsf(swing) * 0.2f - floatLift, S(4.0f), S(7.5f), S(3.0f), 0.15f + swing * 0.05f, 45, 55, 72, 1.0f);
        FillRoundBox(bits, cx + S(8.0f) - swing * 0.4f, footY - S(2.0f) + fabsf(swing) * 0.2f - floatLift, S(4.0f), S(7.5f), S(3.0f), -0.15f - swing * 0.05f, 45, 55, 72, 1.0f);
    } else {
        float walkPhase = (g_onGround && fabsf(g_vx) > 0.3f) ? sinf((float)g_frame * 0.35f) * S(4.0f) : 0.0f;
        FillRoundBox(bits, cx - S(8.0f), footY - S(5.0f) - fmaxf(0, walkPhase) - floatLift - stretchLift * S(1.4f), S(4.5f), S(6.0f), S(3.0f), g_tilt * 0.4f, 45, 55, 72, 1.0f);
        FillRoundBox(bits, cx + S(8.0f), footY - S(5.0f) - fmaxf(0, -walkPhase) - floatLift - stretchLift * S(1.4f), S(4.5f), S(6.0f), S(3.0f), g_tilt * 0.4f, 45, 55, 72, 1.0f);
    }

    // Torso
    FillRoundBox(bits, cx, bodyCY, S(16.0f) * sqX, S(13.0f) * sqY, S(6.0f), g_tilt * 0.6f, 30, 41, 59, 1.0f);
    FillRoundBox(bits, cx, bodyCY - S(1.0f), S(14.0f) * sqX, S(10.5f) * sqY, S(5.0f), g_tilt * 0.6f, 71, 85, 105, 0.55f);
    FillCircle(bits, cx, bodyCY, S(3.5f), ar, ag, ab, g_sleeping ? 0.35f : 0.95f);

    // Arms (wave on hover/wake-up, raise both high when stretching/yawning)
    BOOL waving = g_hoverWave || (g_wakeWaveTimer > 0);
    BOOL stretching = (g_stretchTimer > 0);
    float waveAng = stretching ? (-2.25f * stretchLift) : (waving ? (-1.0f + sinf((float)g_frame * 0.4f) * 0.45f) : (g_tilt + 0.15f));
    float leftAng = stretching ? (2.25f * stretchLift) : (g_tilt - 0.15f);
    float armLiftY = stretching ? (-S(10.0f) * stretchLift) : (g_floatTimer > 0 ? -S(2.5f) : 0.0f);
    float waveY = (waving && !stretching) ? -S(6.0f) : (-breathe * 0.4f + armLiftY);
    FillRoundBox(bits, cx - S(21.0f) * sqX, bodyCY + breathe * 0.4f + armLiftY, S(3.5f), S(8.0f), S(3.0f), leftAng, 51, 65, 85, 1.0f);
    FillRoundBox(bits, cx + S(21.0f) * sqX, bodyCY + waveY, S(3.5f), S(8.0f), S(3.0f), waveAng, 51, 65, 85, 1.0f);

    // Antenna
    FillRoundBox(bits, cx, headCY - S(21.0f) * sqY, S(1.5f), S(6.0f), S(1.0f), g_tilt, 148, 163, 184, 1.0f);
    float antPulse = 0.6f + 0.4f * sinf((float)g_frame * 0.18f);
    FillCircle(bits, cx, headCY - S(27.0f) * sqY, S(3.2f), ar, ag, ab, antPulse);

    // Head + Visor
    FillRoundBox(bits, cx, headCY, S(21.0f) * sqX, S(16.0f) * sqY, S(9.0f), g_tilt, 226, 232, 240, 1.0f);
    FillRoundBox(bits, cx, headCY + S(1.0f), S(16.5f) * sqX, S(11.0f) * sqY, S(6.0f), g_tilt, 15, 23, 42, 1.0f);

    // Cursor or meteor tracking eyes
    POINT cur; GetCursorPos(&cur);
    float targetX = (g_watchTimer > 0) ? g_watchX : (float)cur.x;
    float targetY = (g_watchTimer > 0) ? g_watchY : (float)cur.y;
    float lookX = targetX - (g_px + g_w * 0.5f);
    float lookY = targetY - (g_py + headCY);
    float lLen = sqrtf(lookX*lookX + lookY*lookY) + 1e-4f;
    float exOff = (lookX / lLen) * S(3.2f);
    float eyOff = (lookY / lLen) * S(2.0f);

    if (g_dizzyTimer > 0) {
        float ang = (float)g_frame * 0.45f;
        RingCircle(bits, cx - S(6.5f) + cosf(ang)*S(1.0f), headCY + S(1.0f) + sinf(ang)*S(1.0f), S(3.4f), S(1.4f), ar, ag, ab, 1.0f);
        RingCircle(bits, cx + S(6.5f) - cosf(ang)*S(1.0f), headCY + S(1.0f) - sinf(ang)*S(1.0f), S(3.4f), S(1.4f), ar, ag, ab, 1.0f);
    } else if (g_happyTimer > 0) {
        FillRoundBox(bits, cx - S(6.5f), headCY - S(0.2f), S(3.8f), S(1.2f), S(1.0f), -0.4f, ar, ag, ab, 1.0f);
        FillRoundBox(bits, cx + S(6.5f), headCY - S(0.2f), S(3.8f), S(1.2f), S(1.0f),  0.4f, ar, ag, ab, 1.0f);
    } else if (g_sleeping && g_blearyTimer > 0) {
        // Blearily half-open eyes then slowly close back to sleep
        float bt = sinf(((float)g_blearyTimer / 80.0f) * 3.14159265f);
        float eh = S(1.1f + bt * 1.9f);
        FillRoundBox(bits, cx - S(6.5f), headCY + S(1.0f), S(4.0f), eh, eh, g_tilt, ar, ag, ab, 0.72f + bt * 0.2f);
        FillRoundBox(bits, cx + S(6.5f), headCY + S(1.0f), S(4.0f), eh, eh, g_tilt, ar, ag, ab, 0.72f + bt * 0.2f);
    } else if (g_sleeping || g_blink > 0) {
        FillRoundBox(bits, cx - S(6.5f), headCY + S(1.0f), S(4.2f), S(1.1f), S(1.0f), g_tilt, ar, ag, ab, 0.8f);
        FillRoundBox(bits, cx + S(6.5f), headCY + S(1.0f), S(4.2f), S(1.1f), S(1.0f), g_tilt, ar, ag, ab, 0.8f);
    } else {
        FillCircle(bits, cx - S(6.5f) + exOff, headCY + S(1.0f) + eyOff, S(3.8f), ar, ag, ab, 1.0f);
        FillCircle(bits, cx + S(6.5f) + exOff, headCY + S(1.0f) + eyOff, S(3.8f), ar, ag, ab, 1.0f);
        FillCircle(bits, cx - S(7.5f) + exOff, headCY - S(0.2f) + eyOff, S(1.2f), 255, 255, 255, 0.9f);
        FillCircle(bits, cx + S(5.5f) + exOff, headCY - S(0.2f) + eyOff, S(1.2f), 255, 255, 255, 0.9f);
    }

    // Soft hazy radial pink blush spots on cheeks
    if (g_blush) {
        for (int side = -1; side <= 1; side += 2) {
            float bx = cx + (float)side * S(10.5f);
            float by = headCY + S(5.5f);
            float rx = S(4.8f), ry = S(2.8f);
            for (int y = (int)floorf(by - ry - 1); y <= (int)ceilf(by + ry + 1); y++) {
                for (int x = (int)floorf(bx - rx - 1); x <= (int)ceilf(bx + rx + 1); x++) {
                    float dx = ((float)x + 0.5f - bx) / rx;
                    float dy = ((float)y + 0.5f - by) / ry;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < 1.0f) {
                        float fall = (1.0f - d2);
                        BlendPx(bits, x, y, 255, 130, 190, fall * fall * 0.42f);
                    }
                }
            }
        }
    }

    // Optional small pink tilted bow on head
    if (g_bow) {
        float bx = cx + S(12.5f), by = headCY - S(14.5f);
        float bt = g_tilt + 0.35f;
        FillRoundBox(bits, bx - S(4.2f), by - S(1.0f), S(4.2f), S(2.8f), S(2.0f), bt - 0.3f, 244, 114, 182, 0.96f);
        FillRoundBox(bits, bx + S(4.2f), by + S(1.2f), S(4.2f), S(2.8f), S(2.0f), bt + 0.3f, 244, 114, 182, 0.96f);
        FillCircle(bits, bx, by + S(0.1f), S(2.2f), 251, 207, 232, 1.0f);
    }

    // 3 tiny floating "z"s rising gently AFTER eyes close while sleeping (pause while bleary)
    if (g_sleeping && g_sleepDelay > 45 && g_blearyTimer == 0) {
        float fadeIn = (float)(g_sleepDelay - 45) / 45.0f;
        if (fadeIn > 1.0f) fadeIn = 1.0f;
        for (int i = 0; i < 3; i++) {
            float phase = fmodf(((float)(g_sleepDelay - 45) * 0.012f) + (float)i * 0.333f, 1.0f);
            float a = sinf(phase * 3.14159265f) * 0.88f * fadeIn;
            if (a < 0.05f) continue;
            float zx = cx + S(13.0f) + phase * S(10.0f) + sinf(phase * 6.28f + (float)i) * S(1.6f);
            float zy = headCY - S(14.0f) - phase * S(24.0f);
            float sz = S(2.2f + phase * 1.4f);
            float th = S(0.75f);
            // Tiny Z: top bar, diagonal, bottom bar
            FillRoundBox(bits, zx, zy - sz, sz, th, th, 0.0f, ar, ag, ab, a);
            FillRoundBox(bits, zx, zy, sz * 1.25f, th, th, -0.78f, ar, ag, ab, a);
            FillRoundBox(bits, zx, zy + sz, sz, th, th, 0.0f, ar, ag, ab, a);
        }
    }

    POINT ptSrc = {0, 0};
    SIZE sz = {g_w, g_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screenDC, NULL, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(NULL, screenDC);
}

static void ApplyZOrder(void) {
    if (g_hwnd) SetWindowPos(g_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void ShowContextMenu(HWND hwnd) {
    static const wchar_t *tNames[5] = { L"Cyan", L"Amber", L"Emerald", L"Crimson", L"Mono White" };
    POINT pt; GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    HMENU sub = CreatePopupMenu();
    for (int i = 0; i < 5; i++) {
        AppendMenuW(sub, MF_STRING | (g_theme == i ? MF_CHECKED : 0), IDM_THEME_BASE + i, tNames[i]);
    }
    AppendMenuW(menu, MF_STRING, IDM_GO_TASKS, L"Jump to TASKS");
    AppendMenuW(menu, MF_STRING | (g_sleeping ? MF_CHECKED : 0), IDM_SLEEP, L"Sleep / Wake");
    AppendMenuW(menu, MF_STRING, IDM_SIZE_UP, L"Increase Size (+)");
    AppendMenuW(menu, MF_STRING, IDM_SIZE_DOWN, L"Decrease Size (-)");
    AppendMenuW(menu, MF_STRING | (g_blush ? MF_CHECKED : 0), IDM_BLUSH, L"Blush Cheeks");
    AppendMenuW(menu, MF_STRING | (g_bow ? MF_CHECKED : 0), IDM_BOW, L"Pink Bow");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, L"Color Theme");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (g_alwaysOnTop ? MF_CHECKED : 0), IDM_ALWAYS_TOP, L"Always on Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(menu);
}

static void StepPhysics(void) {
    BYTE ar = g_themes[g_theme][0], ag = g_themes[g_theme][1], ab = g_themes[g_theme][2];

    // Update particles (with light gravity for fireworks)
    for (int i = 0; i < MAX_PART; i++) {
        if (g_parts[i].life > 0.0f) {
            g_parts[i].x += g_parts[i].vx;
            g_parts[i].y += g_parts[i].vy;
            g_parts[i].vy += 0.06f * g_dpiScale;
            g_parts[i].life -= 0.04f;
        }
    }

    if (g_dragging) return;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    float floorY = (float)(wa.bottom - g_h + (int)S(12.0f));
    float minX = (float)wa.left;
    float maxX = (float)(wa.right - g_w);

    HWND tasks = FindWindowW(L"TinyTasksWnd", NULL);
    if (tasks && IsWindowVisible(tasks)) {
        RECT tr; GetWindowRect(tasks, &tr);
        float botCenter = g_px + g_w * 0.5f;
        float topEdge = (float)(tr.top - g_h + (int)S(14.0f));
        if (botCenter >= tr.left && botCenter <= tr.right && g_py <= topEdge + S(14.0f) && g_vy >= 0.0f) {
            if (topEdge < floorY) floorY = topEdge;
        }
    }

        g_vy += 0.72f * g_dpiScale;
        g_px += g_vx;
        g_py += g_vy;

        // Thruster particles when flying upward
        if (g_vy < -3.0f * g_dpiScale && (g_frame % 2 == 0)) {
            float jx = g_w * 0.5f + ((rand() % 11) - 5) * S(1.4f);
            SpawnPart(jx, g_h - S(14.0f), ((rand() % 5) - 2) * 0.4f, S(2.8f), S(3.5f), ar, ag, ab);
        }

        // Wall bounce + dizzy
        if (g_px < minX) {
            g_px = minX;
            if (fabsf(g_vx) > 9.0f * g_dpiScale) g_dizzyTimer = 50;
            g_vx = fabsf(g_vx) * 0.65f;
        }
        if (g_px > maxX) {
            g_px = maxX;
            if (fabsf(g_vx) > 9.0f * g_dpiScale) g_dizzyTimer = 50;
            g_vx = -fabsf(g_vx) * 0.65f;
        }
        if (g_py < (float)wa.top) { g_py = (float)wa.top; g_vy = fabsf(g_vy) * 0.5f; }

        if (g_py >= floorY) {
            g_py = floorY;
            if (g_vy > 3.5f * g_dpiScale) {
                g_squash = 1.32f;
                if (g_vy > 11.0f * g_dpiScale) g_dizzyTimer = 45;
                // Dust puff on hard landing
                for (int k = 0; k < 5; k++) {
                    float dir = (k % 2 == 0 ? 1.0f : -1.0f) * (1.2f + (rand() % 10) * 0.15f);
                    SpawnPart(g_w * 0.5f, g_h - S(14.0f), dir, -0.8f, S(3.0f), 203, 213, 225);
                }
                g_vy = -g_vy * 0.42f;
                g_onGround = FALSE;
            } else {
                g_vy = 0.0f;
                g_onGround = TRUE;
                if (g_sleepOnLand && !g_floatTimer) {
                    g_sleepOnLand = FALSE;
                    g_sleeping = TRUE;
                    g_sitting = TRUE;
                    g_sitTimer = 999999;
                }
            }
            g_vx *= 0.88f;
        } else {
            g_onGround = FALSE;
        }

    g_squash += (1.0f - g_squash) * 0.2f;
    float targetTilt = fmaxf(-0.32f, fminf(0.32f, g_vx * 0.035f));
    g_tilt += (targetTilt - g_tilt) * 0.18f;

    if (g_standTimer > 0) {
        g_standTimer--;
        if (g_standTimer == 0 && g_pendingJump) {
            g_pendingJump = FALSE;
            g_vy = g_pendingJumpVy;
            g_vx = g_pendingJumpVx;
            g_squash = 0.82f;
            g_onGround = FALSE;
        }
    }

    if (g_onGround && !g_sleeping && g_dizzyTimer == 0 && g_standTimer == 0) {
        if (g_sitting) {
            g_vx *= 0.8f;
            g_sitTimer--;
            if (g_sitTimer <= 0) {
                g_sitting = FALSE;
                g_standTimer = 18;
                g_aiTimer = 40 + rand() % 60;
            }
        } else {
            g_aiTimer--;
            if (g_aiTimer <= 0) {
                int r = rand() % 100;
                if (r < 28 && tasks && IsWindowVisible(tasks)) {
                    RECT tr; GetWindowRect(tasks, &tr);
                    float tTop = (float)(tr.top - g_h + (int)S(14.0f));
                    g_targetX = (float)(tr.left + (tr.right - tr.left) / 2 - g_w / 2);
                    float grav = 0.72f * g_dpiScale;
                    float hNeed = fmaxf(80.0f * g_dpiScale, (g_py - tTop) + 55.0f * g_dpiScale);
                    float vy = -sqrtf(2.0f * grav * hNeed);
                    float tFlight = (-vy + sqrtf(fmaxf(0.0f, vy*vy + 2.0f * grav * (tTop - g_py)))) / grav;
                    if (tFlight < 10.0f) tFlight = 20.0f;
                    g_vy = vy;
                    g_vx = (g_targetX - g_px) / tFlight;
                    g_aiTimer = 140;
                } else if (r < 48 && tasks && IsWindowVisible(tasks)) {
                    RECT tr; GetWindowRect(tasks, &tr);
                    float tTop = (float)(tr.top - g_h + (int)S(14.0f));
                    if (fabsf(g_py - tTop) < S(18.0f) &&
                        g_px + g_w * 0.5f >= tr.left && g_px + g_w * 0.5f <= tr.right) {
                        g_sitting = TRUE;
                        g_sitTimer = 180 + rand() % 180; // 3-6 seconds max (TASKS widget only)
                    } else {
                        g_aiTimer = 60 + rand() % 60;
                    }
                } else if (r < 80) {
                    g_targetX = minX + (float)(rand() % (int)fmaxf(1.0f, maxX - minX));
                    g_aiTimer = 90 + rand() % 120;
                } else {
                    g_vy = -8.5f * g_dpiScale;
                    g_squash = 0.82f;
                    g_aiTimer = 70 + rand() % 60;
                }
            } else {
                float dx = g_targetX - g_px;
                if (fabsf(dx) > 12.0f) {
                    g_vx += (dx > 0 ? 0.35f : -0.35f) * g_dpiScale;
                    if (g_vx > 3.2f * g_dpiScale) g_vx = 3.2f * g_dpiScale;
                    if (g_vx < -3.2f * g_dpiScale) g_vx = -3.2f * g_dpiScale;
                }
            }
        }
    }

    SetWindowPos(g_hwnd, NULL, (int)g_px, (int)g_py, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK PetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONDBLCLK: {
            if (g_sleeping) {
                g_blearyTimer = 80; // blearily half-open eyes then drift back to sleep (no jump)
                return 0;
            }
            g_happyTimer = 55;
            g_vy = -9.0f * g_dpiScale;
            g_squash = 0.8f;
            BYTE ar = g_themes[g_theme][0], ag = g_themes[g_theme][1], ab = g_themes[g_theme][2];
            for (int i = 0; i < 6; i++) {
                SpawnPart(g_w * 0.5f + (rand()%20 - 10), S(20.0f), (rand()%7 - 3) * 0.5f, -1.5f, S(2.8f), ar, ag, ab);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (g_sleeping || g_sleepOnLand) {
                g_sleeping = FALSE;
                g_manualSleep = FALSE;
                g_sleepOnLand = FALSE;
                g_sitting = FALSE;
                g_sleepDelay = 0;
                g_blearyTimer = 0;
                g_floatTimer = 0;
                g_wakeWaveTimer = 35;
            }
            g_dragging = TRUE;
            SetCapture(hwnd);
            POINT cur; GetCursorPos(&cur);
            g_dragOffset.x = cur.x - (int)g_px;
            g_dragOffset.y = cur.y - (int)g_py;
            DWORD now = GetTickCount();
            for (int i = 0; i < VEL_HIST; i++) { g_vh[i].x = (float)cur.x; g_vh[i].y = (float)cur.y; g_vh[i].t = now; }
            g_vhIdx = 0;
            g_vx = 0.0f; g_vy = 0.0f;
            return 0;
        }
        case WM_MOUSEMOVE:
            if (g_dragging) {
                POINT cur; GetCursorPos(&cur);
                g_vhIdx = (g_vhIdx + 1) % VEL_HIST;
                g_vh[g_vhIdx].x = (float)cur.x;
                g_vh[g_vhIdx].y = (float)cur.y;
                g_vh[g_vhIdx].t = GetTickCount();
                g_px = (float)(cur.x - g_dragOffset.x);
                g_py = (float)(cur.y - g_dragOffset.y);
                SetWindowPos(hwnd, NULL, (int)g_px, (int)g_py, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_dragging) {
                g_dragging = FALSE;
                ReleaseCapture();
                int oldest = (g_vhIdx + 1) % VEL_HIST;
                float dt = (float)(g_vh[g_vhIdx].t - g_vh[oldest].t);
                if (dt > 1.0f) {
                    g_vx = (g_vh[g_vhIdx].x - g_vh[oldest].x) / dt * 16.0f;
                    g_vy = (g_vh[g_vhIdx].y - g_vh[oldest].y) / dt * 16.0f;
                    float maxSpd = 28.0f * g_dpiScale;
                    if (g_vx > maxSpd) g_vx = maxSpd; if (g_vx < -maxSpd) g_vx = -maxSpd;
                    if (g_vy > maxSpd) g_vy = maxSpd; if (g_vy < -maxSpd) g_vy = -maxSpd;
                }
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_MINIMIZE) return 0;
            break;
        case WM_WINDOWPOSCHANGING: {
            WINDOWPOS *pwp = (WINDOWPOS *)lp;
            if (!(pwp->flags & SWP_NOZORDER)) pwp->hwndInsertAfter = HWND_BOTTOM;
            break;
        }
        case WM_RBUTTONUP: ShowContextMenu(hwnd); return 0;
        case WM_TIMER:
            if (wp == TIMER_TICK) {
                g_frame++;
                // React to fullscreen apps + system idle/active time (5 min = 300000 ms)
                if (g_frame % 30 == 0 && !g_manualSleep) {
                    BOOL fs = IsFullscreenAppActive();
                    if (fs && !g_fsSleep) {
                        g_fsSleep = TRUE;
                        g_sleeping = TRUE;
                        g_sitting = TRUE;
                        g_sitTimer = 999999;
                        HWND tasks = FindWindowW(L"TinyTasksWnd", NULL);
                        if (tasks && IsWindowVisible(tasks)) {
                            RECT tr; GetWindowRect(tasks, &tr);
                            float tTop = (float)(tr.top - g_h + (int)S(14.0f));
                            g_px = (float)(tr.left + (tr.right - tr.left) / 2 - g_w / 2);
                            g_py = tTop;
                            g_vx = 0.0f; g_vy = 0.0f;
                            SetWindowPos(hwnd, NULL, (int)g_px, (int)g_py, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        }
                    } else if (!fs && g_fsSleep) {
                        g_fsSleep = FALSE;
                        g_sleeping = FALSE;
                        g_sitting = FALSE;
                        g_standTimer = 18;
                        g_wakeWaveTimer = 50;
                        g_aiTimer = 30;
                    } else if (!fs) {
                        LASTINPUTINFO lii = { sizeof(LASTINPUTINFO), 0 };
                        if (GetLastInputInfo(&lii)) {
                            DWORD idleMs = GetTickCount() - lii.dwTime;
                            if (idleMs >= 300000) g_sleeping = TRUE;
                            else if (g_sleeping && idleMs < 2000) { g_sleeping = FALSE; g_wakeWaveTimer = 50; }
                        }
                    }
                }
                if (g_blink > 0) g_blink--;
                else if (rand() % 110 == 0) g_blink = 5;
                if (g_dizzyTimer > 0) g_dizzyTimer--;
                if (g_happyTimer > 0) g_happyTimer--;
                if (g_wakeWaveTimer > 0) g_wakeWaveTimer--;
                if (g_watchTimer > 0) g_watchTimer--;
                if (g_watchCooldown > 0) g_watchCooldown--;
                if (g_sleeping) { if (g_sleepDelay < 100000) g_sleepDelay++; }
                else g_sleepDelay = 0;
                if (g_sleeping && !g_dragging && !g_fsSleep) {
                    HWND tw = FindWindowW(L"TinyTasksWnd", NULL);
                    if (tw && IsWindowVisible(tw)) {
                        RECT tr; GetWindowRect(tw, &tr);
                        float tTop = (float)(tr.top - g_h + (int)S(14.0f));
                        float midX = g_px + g_w * 0.5f;
                        if (fabsf(g_py - tTop) > S(28.0f) || midX < tr.left - S(16.0f) || midX > tr.right + S(16.0f)) {
                            g_sleeping = FALSE;
                            g_manualSleep = FALSE;
                            g_sitting = FALSE;
                            g_sleepDelay = 0;
                            g_blearyTimer = 0;
                            g_onGround = FALSE;
                            g_wakeWaveTimer = 40;
                        }
                    }
                }
                if (g_blearyTimer > 0) g_blearyTimer--;
                // Keep robot above other desktop widgets (TASKS) while still behind normal app windows
                if ((g_frame % 30) == 0 && !g_dragging) {
                    HWND tw = FindWindowW(L"TinyTasksWnd", NULL);
                    if (tw && IsWindowVisible(tw)) {
                        HWND walk = GetWindow(g_hwnd, GW_HWNDPREV);
                        while (walk) {
                            if (walk == tw) {
                                HWND above = GetWindow(tw, GW_HWNDPREV);
                                if (above) SetWindowPos(g_hwnd, above, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                                break;
                            }
                            walk = GetWindow(walk, GW_HWNDPREV);
                        }
                    }
                }
                if (g_floatTimer > 0) {
                    g_floatTimer--;
                    RECT fwa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &fwa, 0);
                    float floorY = (float)(fwa.bottom - g_h);
                    float targetY = floorY - (float)(fwa.bottom - fwa.top) * (0.14f + 0.10f * sinf((float)g_frame * 0.045f));
                    float minFloatY = floorY - (float)(fwa.bottom - fwa.top) * 0.30f;
                    if (targetY < minFloatY) targetY = minFloatY;

                    if (g_sleepOnLand) {
                        HWND tasks = FindWindowW(L"TinyTasksWnd", NULL);
                        if (tasks && IsWindowVisible(tasks)) {
                            RECT tr; GetWindowRect(tasks, &tr);
                            float span = (float)(tr.right - tr.left - g_w);
                            if (g_sleepOffX < 0.0f) {
                                g_sleepOffX = (span > 16.0f) ? (8.0f + (float)(rand() % (int)(span - 16.0f))) : (span * 0.5f);
                            }
                            g_targetX = (float)tr.left + g_sleepOffX;
                            targetY = (float)(tr.top - g_h + (int)S(14.0f));
                            float ddx = g_targetX - g_px;
                            float ddy = targetY - g_py;
                            if (fabsf(ddx) < 12.0f && fabsf(ddy) < 12.0f) {
                                g_px = g_targetX;
                                g_py = targetY;
                                g_vx = 0.0f; g_vy = 0.0f;
                                g_floatTimer = 0;
                                g_sleepOnLand = FALSE;
                                g_sleepOffX = -1.0f;
                                g_onGround = TRUE;
                                g_sitting = TRUE;
                                g_sleeping = TRUE;
                                g_sitTimer = 999999;
                            } else {
                                if (g_floatTimer < 2) g_floatTimer = 2; // keep flying until arrived!
                            }
                        }
                    }

                    if (g_floatTimer > 0) {
                        g_py += (targetY - g_py) * (g_sleepOnLand ? 0.08f : 0.055f);
                        g_vy = 0.0f;
                        g_onGround = FALSE;
                        float dx = g_targetX - g_px;
                        if (fabsf(dx) > 10.0f) {
                            float spd = g_sleepOnLand ? 3.8f : 2.2f;
                            g_vx += ((dx > 0 ? spd : -spd) * g_dpiScale - g_vx) * 0.08f;
                        } else if (!g_sleepOnLand) {
                            g_targetX = (float)(fwa.left + 80 + rand() % (fwa.right - fwa.left - 160));
                        } else {
                            g_vx *= 0.7f;
                        }
                        g_px += g_vx;
                        if (g_px < fwa.left) { g_px = (float)fwa.left; g_vx = -g_vx * 0.5f; }
                        if (g_px > fwa.right - g_w) { g_px = (float)(fwa.right - g_w); g_vx = -g_vx * 0.5f; }
                        SetWindowPos(hwnd, NULL, (int)g_px, (int)g_py, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        if ((g_frame % 2) == 0) {
                            BYTE ar = g_themes[g_theme][0], ag = g_themes[g_theme][1], ab = g_themes[g_theme][2];
                            SpawnPart(g_w * 0.5f - S(6.0f), g_h - S(14.0f), ((rand() % 10) - 5) * 0.18f, 1.8f * g_dpiScale, S(2.8f), ar, ag, ab);
                            SpawnPart(g_w * 0.5f + S(6.0f), g_h - S(14.0f), ((rand() % 10) - 5) * 0.18f, 1.8f * g_dpiScale, S(2.8f), ar, ag, ab);
                        }
                    }
                }
                if (g_stretchTimer > 0) g_stretchTimer--;
                if (g_onGround && !g_dragging && !g_sleeping && !g_sitting &&
                    g_floatTimer == 0 && g_stretchTimer == 0 && g_happyTimer == 0 &&
                    g_wakeWaveTimer == 0 && g_watchTimer == 0 && fabsf(g_vx) < 2.2f) {
                    int roll = rand() % 420;
                    if (roll == 0) {
                        RECT fwa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &fwa, 0);
                        g_targetX = (float)(fwa.left + 80 + rand() % (fwa.right - fwa.left - 160));
                        g_floatTimer = 220 + rand() % 140; // ~3.7–6s random Zero-G jetpack cruise
                    } else if (roll == 1) {
                        g_stretchTimer = 90;      // ~1.5s stretch & yawn
                    }
                }
                POINT cur; GetCursorPos(&cur);
                float hdx = (float)cur.x - (g_px + g_w * 0.5f);
                float hdy = (float)cur.y - (g_py + g_h * 0.5f);
                g_hoverWave = (hdx*hdx + hdy*hdy < S(48.0f)*S(48.0f)) && !g_dragging && !g_sleeping;
                StepPhysics();
                RenderBot();
            }
            return 0;
        case WM_COMMAND: {
            int cmd = LOWORD(wp);
            if (cmd >= IDM_THEME_BASE && cmd < IDM_THEME_BASE + 5) {
                g_theme = cmd - IDM_THEME_BASE; SaveTheme();
            } else if (cmd == IDM_GO_TASKS) {
                HWND tasks = FindWindowW(L"TinyTasksWnd", NULL);
                if (tasks && IsWindowVisible(tasks)) {
                    RECT tr; GetWindowRect(tasks, &tr);
                    g_targetX = (float)(tr.left + (tr.right - tr.left) / 2 - g_w / 2);
                    if (g_sitting) {
                        g_sitting = FALSE;
                        g_standTimer = 18;
                        g_pendingJump = TRUE;
                        g_pendingJumpVy = -13.0f * g_dpiScale;
                        g_pendingJumpVx = (g_targetX - g_px) * 0.055f;
                    } else {
                        g_vy = -13.0f * g_dpiScale;
                        g_vx = (g_targetX - g_px) * 0.055f;
                    }
                }
            } else if (cmd == IDM_SLEEP) {
                if (!g_manualSleep && !g_sleeping) {
                    g_manualSleep = TRUE;
                    HWND tasks = FindWindowW(L"TinyTasksWnd", NULL);
                    if (tasks && IsWindowVisible(tasks)) {
                        RECT tr; GetWindowRect(tasks, &tr);
                        float tTop = (float)(tr.top - g_h + (int)S(14.0f));
                        g_targetX = (float)(tr.left + (tr.right - tr.left) / 2 - g_w / 2);
                        if (tasks && IsWindowVisible(tasks)) {
                            RECT tr; GetWindowRect(tasks, &tr);
                            float span = (float)(tr.right - tr.left - g_w);
                            g_sleepOffX = (span > 16.0f) ? (8.0f + (float)(rand() % (int)(span - 16.0f))) : (span * 0.5f);
                            g_targetX = (float)tr.left + g_sleepOffX;
                            g_floatTimer = 95;
                            g_sleepOnLand = TRUE;
                            g_sitting = FALSE;
                            g_onGround = FALSE;
                        }
                    } else {
                        g_sleeping = TRUE;
                        g_sitting = TRUE;
                        g_sitTimer = 999999;
                    }
                } else {
                    g_manualSleep = FALSE;
                    g_sleepOnLand = FALSE;
                    g_sleeping = FALSE;
                    g_sitting = FALSE;
                    g_standTimer = 18;
                    g_wakeWaveTimer = 50;
                }
            }
            else if (cmd == IDM_SIZE_UP) { if (g_userScale < 2.0f) g_userScale += 0.15f; UpdatePetSize(); SaveTheme(); }
            else if (cmd == IDM_SIZE_DOWN) { if (g_userScale > 0.7f) g_userScale -= 0.15f; UpdatePetSize(); SaveTheme(); }
            else if (cmd == IDM_BLUSH) { g_blush = !g_blush; SaveTheme(); }
            else if (cmd == IDM_BOW) { g_bow = !g_bow; SaveTheme(); }
            else if (cmd == IDM_ALWAYS_TOP) { g_alwaysOnTop = !g_alwaysOnTop; ApplyZOrder(); }
            else if (cmd == IDM_EXIT) PostQuitMessage(0);
            return 0;
        case WM_CELEBRATE: {
            g_happyTimer = 95;
            g_vy = -11.5f * g_dpiScale;
            g_squash = 1.28f;
            // Multi-color radial mini fireworks burst
            static const BYTE fw[4][3] = {
                { 56, 189, 248}, // cyan
                {251, 191,  36}, // gold
                { 52, 211, 153}, // emerald
                {248, 113, 113}  // coral
            };
            float bx = g_w * 0.5f, by = S(18.0f);
            for (int i = 0; i < 16; i++) {
                float a = (float)i * (6.283185f / 16.0f);
                float spd = (1.6f + (float)(rand() % 10) * 0.16f) * g_dpiScale;
                int c = i % 4;
                SpawnPart(bx, by, cosf(a) * spd, sinf(a) * spd - 0.6f, S(2.8f), fw[c][0], fw[c][1], fw[c][2]);
            }
            return 0;
        }
        case WM_METEOR: {
            if (g_onGround && !g_sleeping && !g_dragging && g_watchCooldown == 0 && (rand() % 4 == 0)) {
                g_watchX = (float)wp;
                g_watchY = (float)lp;
                g_watchTimer = 55;
                g_watchCooldown = 1200; // ~20 seconds cooldown
                g_vx *= 0.2f;
            }
            return 0;
        }
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine; (void)nShow;
    g_hInst = hInst;
    srand((unsigned int)time(NULL));
    InitDPI();
    InitPaths();

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = PetProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_HAND);
    wc.style = CS_DBLCLKS;
    wc.lpszClassName = L"TinyPetWnd";
    RegisterClassW(&wc);

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_hwnd = CreateWindowExW(
        exStyle, L"TinyPetWnd", L"TinyPet", WS_POPUP,
        (int)g_px, (int)g_py, g_w, g_h, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    HWND hProg = FindWindowW(L"Progman", NULL);
    if (hProg) SetWindowLongPtrW(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)hProg);

    ApplyZOrder();
    RenderBot();
    SetTimer(g_hwnd, TIMER_TICK, 16, NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
