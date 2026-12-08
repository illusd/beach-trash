// 海灘撿瓶子 v2 — 遊戲核心（與平台無關）
#pragma once
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cwchar>
#include <ctime>
#include <climits>
#include <string>
#include <vector>
#include <algorithm>
#include <initializer_list>
#include <functional>

typedef uint32_t u32;

// ================================================================ 平台介面（由 main.cpp / preview.cpp 實作）
u32  Now();
float MeasureW(int font, const std::wstring& s);   // 邏輯像素寬
void P_Popup(const std::wstring& s);
bool P_Fullscreen();
bool P_IsMobile();
bool P_IsWeb();
bool P_IsDemo();                 // 網頁試玩版：部分功能、限時
void P_OpenUrl(const char* url);
bool P_CanExit();
void P_Minimize();
// 非同步 HTTP（路徑相對於官網，例如 /api/sync?code=...）；結果由平台在主執行緒呼叫 Game_HttpDone
void P_Http(int reqId, const char* method, const std::string& path, const std::string& body, bool blocking);
void P_ToggleFullscreen();
void P_Beep(int kind);
void P_BeginGhost();
void P_MoveGhost();
int  P_EndGhost();                                  // 0 找不到回收筒 1 沒放對 2 成功
void P_ShowMenu();
void P_Exit();
void P_SaveFile(const std::string& data);
std::string P_LoadFile();

// ================================================================ 設定
static const int LW = 256, LH = 144;
static const int BEACH_MAX = 50;
static const u32 CASUAL_SPAWN_MS = 3000;
static const int BASE_CAP = 50, UPGRADE_COST = 50, UPGRADE_ADD = 6;
static const int BAG_CX = 236, BAG_BOTTOM = 140;
static const int BIN_X0 = 202, BIN_X1 = 218, BIN_BOTTOM = 140;
static const int CASUAL_MAX_X = 198;
static const int SEA_Y = 63;          // 垃圾漂到這裡就流進海
static const u32 DRIFT_BASE_MS = 120000;   // 垃圾 2 分鐘沒撿才會流進海
static const u32 LOAD_MS = 2600;
static const u32 TA_MS = 60000;

static const float FONT_PX[4] = { 6.2f, 8.0f, 11.0f, 17.0f };
enum { F_SMALL = 0, F_HUD, F_BIG, F_HUGE };

// 自己的格式化（只支援 %d %u %lld %.Nf %%），不依賴各平台 swprintf 對中文的處理
static std::wstring WF(const wchar_t* fmt, ...) {
    std::wstring out; va_list ap; va_start(ap, fmt);
    for (const wchar_t* p = fmt; *p; p++) {
        if (*p != L'%') { out += *p; continue; }
        p++;
        if (*p == L'%') { out += L'%'; continue; }
        int prec = -1, longs = 0;
        if (*p == L'.') { p++; prec = 0; while (*p >= L'0' && *p <= L'9') prec = prec * 10 + (*p++ - L'0'); }
        while (*p == L'l') { longs++; p++; }
        char nb[64];
        if (*p == L'd') { if (longs >= 2) snprintf(nb, sizeof(nb), "%lld", va_arg(ap, long long)); else snprintf(nb, sizeof(nb), "%d", va_arg(ap, int)); }
        else if (*p == L'u') snprintf(nb, sizeof(nb), "%u", va_arg(ap, unsigned));
        else if (*p == L'f') snprintf(nb, sizeof(nb), "%.*f", prec < 0 ? 6 : prec, va_arg(ap, double));
        else { nb[0] = 0; if (!*p) break; }
        for (char* q = nb; *q; q++) out += (wchar_t)*q;
    }
    va_end(ap);
    return out;
}

// ================================================================ 畫布
struct Canvas { u32* p; int w, h; };
static inline void PSet(Canvas& c, int x, int y, u32 col) {
    if ((unsigned)x < (unsigned)c.w && (unsigned)y < (unsigned)c.h) c.p[y * c.w + x] = col & 0xFFFFFF;
}
static inline u32 Mix(u32 a, u32 b, float t) {
    if (t < 0) t = 0; if (t > 1) t = 1;
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    return ((int)(ar + (br - ar) * t) << 16) | ((int)(ag + (bg - ag) * t) << 8) | (int)(ab + (bb - ab) * t);
}
static inline void Blend(Canvas& c, int x, int y, u32 col, float t) {
    if ((unsigned)x < (unsigned)c.w && (unsigned)y < (unsigned)c.h) c.p[y * c.w + x] = Mix(c.p[y * c.w + x], col, t);
}
static void FillR(Canvas& c, int x0, int y0, int x1, int y1, u32 col) {
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) PSet(c, x, y, col);
}
static void BlendR(Canvas& c, int x0, int y0, int x1, int y1, u32 col, float a) {
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) Blend(c, x, y, col, a);
}
static void Frame(Canvas& c, int x0, int y0, int x1, int y1, u32 col) {
    for (int x = x0; x < x1; x++) { PSet(c, x, y0, col); PSet(c, x, y1 - 1, col); }
    for (int y = y0; y < y1; y++) { PSet(c, x0, y, col); PSet(c, x1 - 1, y, col); }
}
static void Disc(Canvas& c, float cx, float cy, float r, u32 col) {
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= r * r) PSet(c, x, y, col);
        }
}
static void Panel(Canvas& c, int x0, int y0, int x1, int y1, float dark = 0.62f) {
    BlendR(c, x0 + 1, y0 + 1, x1 - 1, y1 - 1, 0x0a1220, dark);
    Frame(c, x0, y0, x1, y1, 0x0e1620);
    for (int x = x0 + 1; x < x1 - 1; x++) Blend(c, x, y0 + 1, 0xffffff, 0.12f);
}
static void WoodPanel(Canvas& c, int x0, int y0, int x1, int y1) {
    FillR(c, x0, y0, x1, y1, 0x1c2541);
    Frame(c, x0, y0, x1, y1, 0x0b0f1c);
    Frame(c, x0 + 1, y0 + 1, x1 - 1, y1 - 1, 0xffd23a);
    Frame(c, x0 + 2, y0 + 2, x1 - 2, y1 - 2, 0x0b0f1c);
    for (int x = x0 + 3; x < x1 - 3; x++) PSet(c, x, y0 + 3, 0x2c3a62);
}

// ================================================================ 文字指令 / 按鈕
struct TextCmd { float x0, y0, x1, y1; std::wstring s; u32 col; int font; int align; };
static std::vector<TextCmd> g_texts;
static void Txt(float x0, float y0, float x1, float y1, const std::wstring& s, u32 col, int font, int align = 0) {
    g_texts.push_back({ x0, y0, x1, y1, s, col, font, align });
}
struct Btn { int x0, y0, x1, y1, id; };
static std::vector<Btn> g_btns;
static int g_pressBtn = -1;
static float g_mx = -100, g_my = -100; static bool g_mouseIn = false;
static bool Hover(int x0, int y0, int x1, int y1) { return g_mouseIn && g_mx >= x0 && g_mx < x1 && g_my >= y0 && g_my < y1; }
static void UIButton(Canvas& c, int x0, int y0, int x1, int y1, const std::wstring& label, int id, u32 base,
                     bool enabled = true, int font = F_SMALL) {
    bool hov = enabled && Hover(x0, y0, x1, y1);
    bool prs = hov && g_pressBtn == id;
    u32 col = enabled ? base : 0x6f7b88;
    if (hov) col = Mix(col, 0xffffff, 0.2f);
    if (prs) col = Mix(col, 0, 0.25f);
    FillR(c, x0, y0, x1, y1, col);
    for (int x = x0 + 1; x < x1 - 1; x++) { PSet(c, x, y0 + 1, Mix(col, 0xffffff, 0.35f)); PSet(c, x, y1 - 2, Mix(col, 0, 0.35f)); }
    Frame(c, x0, y0, x1, y1, 0x0e1620);
    int d = prs ? 1 : 0;
    Txt((float)x0, (float)y0 + d, (float)x1, (float)y1 + d, label, enabled ? 0xffffff : 0xd2d7de, font);
    if (enabled) g_btns.push_back({ x0, y0, x1, y1, id });
}
// 圖示按鈕：0 選單 1 全螢幕 2 離開全螢幕 3 關閉
static void UIIconButton(Canvas& c, int x0, int y0, int x1, int y1, int icon, int id, u32 base) {
    UIButton(c, x0, y0, x1, y1, L"", id, base);
    bool prs = Hover(x0, y0, x1, y1) && g_pressBtn == id;
    int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2 + (prs ? 1 : 0);
    u32 w = 0xffffff;
    if (icon == 0) { for (int k = -1; k <= 1; k++) for (int x = cx - 3; x <= cx + 3; x++) PSet(c, x, cy + k * 3, w); }
    else if (icon == 1 || icon == 2) {
        const int pts[][2] = { {-4,-4},{-3,-4},{-2,-4},{-4,-3},{-4,-2}, {4,-4},{3,-4},{2,-4},{4,-3},{4,-2},
                               {-4,4},{-3,4},{-2,4},{-4,3},{-4,2}, {4,4},{3,4},{2,4},{4,3},{4,2} };
        for (auto& p : pts) {
            int px = p[0], py = p[1];
            if (icon == 2) { px = px > 0 ? 6 - px : -6 - px; py = py > 0 ? 6 - py : -6 - py; px = px > 0 ? px - 1 : px + 1; py = py > 0 ? py - 1 : py + 1; }
            PSet(c, cx + px, cy + py, w);
        }
    } else if (icon == 3) { for (int k = -3; k <= 3; k++) { PSet(c, cx + k, cy + k, w); PSet(c, cx + k, cy - k, w); PSet(c, cx + k + 1, cy + k, w); PSet(c, cx + k + 1, cy - k, w); } }
    else if (icon == 4) { for (int x = cx - 3; x <= cx + 3; x++) { PSet(c, x, cy + 2, w); PSet(c, x, cy + 3, w); } }
    else if (icon == 5) { for (int y = cy - 3; y <= cy + 3; y++) { PSet(c, cx - 2, y, w); PSet(c, cx - 3, y, w); PSet(c, cx + 2, y, w); PSet(c, cx + 3, y, w); } }
}
static int HitBtn(float x, float y) {
    for (int i = (int)g_btns.size() - 1; i >= 0; i--) {
        Btn& b = g_btns[i];
        if (x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1) return b.id;
    }
    return -1;
}
static int TW(int font, const std::wstring& s) { return (int)ceilf(MeasureW(font, s)); }

// ================================================================ 像素精靈
struct Spr { const char* const* rows; int w, h; u32 pal[128]; };
static void SprInit(Spr& s, const char* const* rows, int n, std::initializer_list<std::pair<char, u32>> p) {
    s.rows = rows; s.h = n; s.w = (int)strlen(rows[0]); memset(s.pal, 0, sizeof(s.pal));
    for (auto& q : p) s.pal[(int)q.first] = q.second | 0xFF000000u;
}
#define SPRI(s, arr, ...) SprInit(s, arr, (int)(sizeof(arr) / sizeof(arr[0])), { __VA_ARGS__ })
static int SprW(const Spr& s, bool lying) { return lying ? s.h : s.w; }
static int SprH(const Spr& s, bool lying) { return lying ? s.w : s.h; }
static u32 SprPx(const Spr& s, bool lying, bool flip, int x, int y) {
    int w = SprW(s, lying);
    if (flip) x = w - 1 - x;
    int sx = lying ? y : x, sy = lying ? s.h - 1 - x : y;
    return s.pal[(unsigned char)s.rows[sy][sx]];
}
static void DrawSpr(Canvas& c, const Spr& s, int x0, int y0, bool lying = false, bool flip = false, int k = 1, u32 tint = 0, float ta = 0) {
    int w = SprW(s, lying), h = SprH(s, lying);
    for (int y = 0; y < h * k; y++) for (int x = 0; x < w * k; x++) {
        u32 v = SprPx(s, lying, flip, x / k, y / k);
        if (v) PSet(c, x0 + x, y0 + y, ta > 0 ? Mix(v & 0xFFFFFF, tint, ta) : v);
    }
}

static const char* S_WATER[] = { "..BB..", "..BB..", ".oWLo.", ".oLLo.", "oWLLLo", "oWLLLo", "oRRRRo",
    "oRWWRo", "oRRRRo", "oWLLLo", "oLLLLo", "oWLLLo", "oLLLLo", ".oooo." };
static const char* S_COLA[] = { "..RR..", "..RR..", ".oDDo.", ".oDDo.", "oDHDDo", "oDHDDo", "oRRRRo",
    "oRWWRo", "oRRRRo", "oDHDDo", "oDDDDo", "oDHDDo", "oDDDDo", ".oooo." };
static const char* S_BEER[] = { "..YY..", "..YY..", "..LL..", "..HL..", ".oHLo.", "oLLLLo", "oHLLLo", "oCCCCo",
    "oCYYCo", "oCCCCo", "oHLLLo", "oLLLLo", "oHLLLo", "oLLLLo", ".oooo." };
static const char* S_JUICE[] = { "..GG..", ".oGGo.", "oHLLLo", "oLLLLo", "oHLLLo", "oCCCCo",
    "oCRCCo", "oCCCCo", "oHLLLo", "oLLLLo", "oLLLLo", ".oooo." };
static const char* S_CAN[] = { ".sss.", "sSSSs", "oRRRo", "oRWRo", "oRRRo", "oRRRo", "sSSSs", ".sss." };
static const char* S_PBAG[] = { ".W...W...", ".Ww.wW...", "..WWWWw..", ".wWWWWWw.", "wWWHWWWWw", "wWWWWWWw.", ".wwwwww.." };
static const char* S_CUP[] = { "...p..", "...p..", "..p...", "oooooo", "oWWWWo", ".oGGo.", ".oGGo.", ".oWWo.", ".oWWo.", "..oo.." };
static const char* S_FLIP[] = { ".ooooooo.", "oBBkBBBBo", "oBBBBkBBo", ".ooooooo." };
static const char* S_NET[] = { "..g.g.gF..", ".g.g.g.gF.", "g.g.g.g.g.", ".g.g.g.g.g", "..g.g.g.g.", "...g.g.g.." };
static const char* S_CHIPS[] = { "yyyyyyy", "oRRRRRo", "oRYYRRo", "oRYYRRo", "oRRRRRo", "oRRRRRo", "yyyyyyy" };
static const char* S_TIRE[] = { "...kkkk...", ".kkKKKKkk.", ".kKkkkkKk.", "kKk....kKk", "kKk....kKk",
    "kKk....kKk", "kKk....kKk", ".kKkkkkKk.", ".kkKKKKkk.", "...kkkk..." };
static const char* S_MSG[] = { "..kk..", "..CC..", ".oCCo.", "oCPPCo", "oCPPCo", "oCPPCo", "oCPPCo", "oCCCCo", ".oooo." };
static const char* S_COIN[] = { "..oooo..", ".oYYYYo.", "oYWYYYDo", "oYWYYYDo", "oYYYYYDo", "oYYYYDDo", ".oDDDDo.", "..oooo.." };
static const char* S_CRAB_A[] = { "R.R.....R.R", ".RR.....RR.", "..RkRRRkR..", ".RRRRRRRRR.", "RRDDDDDDDRR", ".R.R...R.R.", "R...R.R...R" };
static const char* S_CRAB_B[] = { "R.R.....R.R", ".RR.....RR.", "..RkRRRkR..", ".RRRRRRRRR.", "RRDDDDDDDRR", ".R..R.R..R.", "..R.....R.." };
static const char* S_GULL_A[] = { "g........g.", ".g......g..", "..gWWWWg...", "...WWWWWWo.", "....gg....." };
static const char* S_GULL_B[] = { "...........", "...........", "..WWWWWWWo.", ".g.WWWWg...", "g.......g.." };
static const char* S_STAR[] = { "..Y..", ".YYY.", "YYWYY", ".YYY.", "Y...Y" };

struct TrashDef { Spr spr; int value, weight, xp; bool rot; const wchar_t* name; bool rare; };
static const int NT = 12;
static TrashDef TD[NT];
static Spr SP_COIN, SP_CRAB[2], SP_GULL[2], SP_STAR;
enum { T_MSG = 11, T_TIRE = 10 };

static void InitSprites() {
    SPRI(TD[0].spr, S_WATER, {'B',0x1e5bd6},{'o',0x3f86a8},{'L',0xbfeaf7},{'W',0xffffff},{'R',0xe23b3b});
    SPRI(TD[1].spr, S_COLA, {'R',0xd62828},{'D',0x5a1f0e},{'H',0x9a4a2a},{'W',0xffffff},{'o',0x2a0c04});
    SPRI(TD[2].spr, S_BEER, {'Y',0xf2c230},{'L',0x2f9a3a},{'H',0x8fe39a},{'C',0xf4ead0},{'o',0x145a1e});
    SPRI(TD[3].spr, S_JUICE, {'G',0x2fb84a},{'L',0xff9a1f},{'H',0xffd08a},{'C',0xfff4dc},{'R',0xff5a5a},{'o',0xa8500a});
    SPRI(TD[4].spr, S_CAN, {'s',0x8a949d},{'S',0xd8dee3},{'o',0x7a1010},{'R',0xd83a3a},{'W',0xffffff});
    SPRI(TD[5].spr, S_PBAG, {'W',0xf4f6f8},{'w',0xa9b4bf},{'H',0xffffff});
    SPRI(TD[6].spr, S_CUP, {'p',0xff5fa2},{'o',0x8a7a6a},{'W',0xffffff},{'G',0x3aa35a});
    SPRI(TD[7].spr, S_FLIP, {'o',0x1f3b6b},{'B',0x3d7fe0},{'k',0xffffff});
    SPRI(TD[8].spr, S_NET, {'g',0x2e8b7a},{'F',0xff7a1a});
    SPRI(TD[9].spr, S_CHIPS, {'y',0xd0d0d0},{'R',0xffb020},{'Y',0xff4040},{'o',0xa06000});
    SPRI(TD[10].spr, S_TIRE, {'k',0x1c1c1c},{'K',0x474747});
    SPRI(TD[11].spr, S_MSG, {'k',0x8b5a2b},{'C',0xa8e0d0},{'P',0xf3e2b0},{'o',0x4e9a8a});
    const int val[NT] = { 1, 1, 2, 1, 1, 1, 1, 2, 3, 1, 5, 4 };
    const int wgt[NT] = { 14, 12, 8, 10, 12, 10, 9, 6, 4, 9, 2, 1 };
    const int xp[NT] = { 1, 1, 1, 1, 1, 1, 1, 2, 2, 1, 3, 5 };
    const bool rot[NT] = { 1, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 1 };
    const wchar_t* nm[NT] = { L"寶特瓶", L"可樂瓶", L"啤酒瓶", L"果汁瓶", L"鋁罐", L"塑膠袋", L"飲料杯",
                              L"拖鞋", L"漁網", L"零食袋", L"舊輪胎", L"漂流瓶" };
    for (int i = 0; i < NT; i++) { TD[i].value = val[i]; TD[i].weight = wgt[i]; TD[i].xp = xp[i]; TD[i].rot = rot[i]; TD[i].name = nm[i]; TD[i].rare = i >= 10; }
    SPRI(SP_COIN, S_COIN, {'o',0x8a5a00},{'Y',0xffd23a},{'W',0xfff6b0},{'D',0xe0a000});
    SPRI(SP_CRAB[0], S_CRAB_A, {'R',0xe2492f},{'D',0x9c2a17},{'k',0x111111});
    SPRI(SP_CRAB[1], S_CRAB_B, {'R',0xe2492f},{'D',0x9c2a17},{'k',0x111111});
    SPRI(SP_GULL[0], S_GULL_A, {'g',0x6f7c8a},{'W',0xffffff},{'o',0xffa726});
    SPRI(SP_GULL[1], S_GULL_B, {'g',0x6f7c8a},{'W',0xffffff},{'o',0xffa726});
    SPRI(SP_STAR, S_STAR, {'Y',0xffd23a},{'W',0xffffff});
}

// ================================================================ 垃圾袋 / 回收桶
static void DrawBag(Canvas& c, int cx, int bottom, float fill, bool tied, bool glow, int wob, int* outTop = nullptr) {
    const int GW = 40, GH = 40;
    static unsigned char m[GH][GW];
    memset(m, 0, sizeof(m));
    int ox = cx - GW / 2, oy = bottom - GH;
    int w = 14 + (int)lroundf(fill * 10), h = 10 + (int)lroundf(fill * 14);
    float a = w / 2.f, b = h / 2.f, yc = GH - b, xc = GW / 2.f + wob;
    for (int gy = 0; gy < GH; gy++) for (int gx = 0; gx < GW; gx++) {
        float dx = (gx + 0.5f - xc) / a, dy = (gy + 0.5f - yc) / b;
        if (powf(fabsf(dx), 2.4f) + powf(fabsf(dy), 2.4f) <= 1.f) m[gy][gx] = 1;
    }
    int top = GH;
    for (int gy = 0; gy < GH && top == GH; gy++) for (int gx = 0; gx < GW; gx++) if (m[gy][gx]) { top = gy; break; }
    int ix = (int)xc;
    if (tied) {
        for (int gy = top - 3; gy < top + 1; gy++) for (int gx = ix - 2; gx <= ix + 1; gx++) if (gy >= 0) m[gy][gx] = 1;
        const int ear[][2] = { {-4,-6},{-3,-6},{-3,-5},{-2,-5},{-2,-4}, {3,-6},{2,-6},{2,-5},{1,-5},{1,-4} };
        for (auto& e : ear) { int gy = top + e[1], gx = ix + e[0]; if (gy >= 0) m[gy][gx] = 1; }
    } else {
        int rw = (int)(w * 0.32f);
        for (int gx = ix - rw; gx <= ix + rw; gx++) if (top - 1 >= 0) m[top - 1][gx] = 2;
    }
    auto in = [&](int gx, int gy) { return gx >= 0 && gy >= 0 && gx < GW && gy < GH && m[gy][gx]; };
    for (int gy = 0; gy < GH; gy++) for (int gx = 0; gx < GW; gx++) {
        if (!m[gy][gx]) {
            if (glow && (in(gx - 1, gy) || in(gx + 1, gy) || in(gx, gy - 1) || in(gx, gy + 1))) PSet(c, ox + gx, oy + gy, 0xffe14d);
            continue;
        }
        bool edge = !in(gx - 1, gy) || !in(gx + 1, gy) || !in(gx, gy - 1) || !in(gx, gy + 1);
        u32 col;
        if (m[gy][gx] == 2) col = edge ? 0x0b0d10 : 0x59636f;
        else if (edge) col = 0x0b0d10;
        else {
            float rx = (gx + 0.5f - xc) / a, ry = (gy + 0.5f - yc) / b;
            col = 0x262b33;
            if (rx > 0.35f) col = 0x1a1e24;
            if (rx < -0.25f && rx > -0.62f && ry < 0.3f && ry > -0.75f && ((gx + gy) % 3 != 0)) col = 0x46505c;
            if (gy % 5 == 0 && fabsf(rx) < 0.5f && ((gx + gy / 5) % 4 == 0)) col = 0x1a1e24;
        }
        PSet(c, ox + gx, oy + gy, col);
    }
    if (!tied && fill > 0.04f) {
        const u32 caps[3] = { 0x1e5bd6, 0x2fb84a, 0xd62828 };
        const int off[3][2] = { {-4, -3}, {0, -4}, {3, -3} };
        int n = fill > 0.5f ? 3 : (fill > 0.2f ? 2 : 1);
        for (int i = 0; i < n; i++) FillR(c, ox + ix + off[i][0], oy + top + off[i][1], ox + ix + off[i][0] + 2, oy + top - 1, caps[i]);
    }
    if (outTop) *outTop = oy + top - (tied ? 6 : 1);
}
static void DrawBin(Canvas& c, int x0, int x1, int bottom, bool glow) {
    int h = 20, top = bottom - h;
    if (glow) Frame(c, x0 - 2, top - 4, x1 + 2, bottom + 1, 0xffe14d);
    for (int y = top + 3; y < bottom; y++) {
        int inset = (y - top) / 7;
        for (int x = x0 + inset; x < x1 - inset; x++) {
            u32 col = 0x2e9e4f;
            if (x == x0 + inset || x == x1 - inset - 1 || y == bottom - 1) col = 0x0f3d1d;
            else if (x < x0 + inset + 3) col = 0x4fc46d;
            else if (x > x1 - inset - 4) col = 0x22803c;
            PSet(c, x, y, col);
        }
    }
    FillR(c, x0 - 1, top, x1 + 1, top + 3, 0x22803c);
    Frame(c, x0 - 1, top, x1 + 1, top + 3, 0x0f3d1d);
    FillR(c, (x0 + x1) / 2 - 2, top - 2, (x0 + x1) / 2 + 2, top, 0x0f3d1d);
    // 回收符號（三角箭頭）
    int cx = (x0 + x1) / 2, cy = top + 11;
    const int tri[][2] = { {0,-4},{-1,-3},{1,-3},{-2,-2},{2,-2},{-3,-1},{3,-1},{-3,0},{3,0},{-4,1},{4,1},{-4,2},{-3,2},{-2,2},{-1,2},{1,2},{2,2},{3,2},{4,2} };
    for (auto& p : tri) PSet(c, cx + p[0], cy + p[1], 0xffffff);
}

// ================================================================ 沙灘背景
static u32 g_bg[LW * LH];
static u32 g_rng = 1;
static u32 Rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }
static const float BAYER[4] = { 0.f, 0.5f, 0.75f, 0.25f };
static bool g_customBg = false;

struct Theme {
    const wchar_t* name; int price;
    u32 skyTop, skyBot, seaTop, seaBot, horizon, wetTop, wetBot, sand, sandDark, sandLight, ripple, cloud, cloudShade, shallow, foam, sparkle;
    float palmDark;
};
static const Theme THEMES[3] = {
    { L"白天", 0,   0x4aa8f0, 0xc4e9ff, 0x2d78c4, 0x5fc3e3, 0x2a6db5, 0xcfa968, 0xe9cb8f, 0xf0d39a, 0xe3c07f, 0xf9e6bd, 0xd9b57a, 0xffffff, 0xdcedf9, 0x7fd6ea, 0xffffff, 0xffffff, 0.f },
    { L"夕陽", 300, 0x4b3a8c, 0xffa86a, 0x3b4a86, 0xd98a6e, 0x2d3570, 0xb98a5c, 0xd8a878, 0xe8b888, 0xd9a070, 0xf5cfa0, 0xc99060, 0xffd2b8, 0xf0a890, 0xf0b090, 0xfff0e0, 0xffe0a0, 0.3f },
    { L"夜晚", 500, 0x050a1e, 0x1f3166, 0x0b1e44, 0x1f4a7a, 0x081633, 0x5d5646, 0x7a705a, 0x8f8366, 0x7d7258, 0xa69a7c, 0x7a6e54, 0x3a4870, 0x2c3858, 0x2e5f8a, 0xbfd8ff, 0x9fc0ff, 0.55f },
};
static int g_themeIdx = 0;

static void DrawPalm(Canvas& c, float dk) {
    auto P = [&](int x, int y, u32 col) { PSet(c, x, y, Mix(col, 0x0a1020, dk)); };
    float bx = 9, by = 141, tx = 0, ty = 0;
    for (int i = 0; i <= 180; i++) {
        float t = i / 180.f, x = bx + 3 * t + 11 * t * t, y = by - 86 * t;
        int wdt = t < 0.5f ? 4 : 3, seg = ((int)y / 3) & 1;
        for (int k = 0; k < wdt; k++) {
            u32 col = seg ? 0x8b5a2b : 0x7a4c22;
            if (k == 0) col = 0x5e3a1a;
            if (k == wdt - 1) col = seg ? 0xa8743e : 0x996633;
            P((int)x + k, (int)y, col);
        }
        tx = x + 1.5f; ty = y;
    }
    const float angs[] = { 168, 140, 108, 72, 38, 8, -14, 196 };
    const float lens[] = { 24, 22, 18, 19, 23, 26, 21, 19 };
    for (int f = 0; f < 8; f++) {
        float a = angs[f] * 3.14159f / 180.f, dx = cosf(a), dy = -sinf(a) * 0.65f;
        for (int k = 0; k < (int)lens[f]; k++) {
            float x = tx + dx * k, y = ty + dy * k + 0.03f * k * k;
            P((int)x, (int)y, 0x2e7d32); P((int)x, (int)y + 1, 0x2e7d32);
            if (k > 2 && (k % 2 == 0)) {
                int ll = k < lens[f] - 4 ? 3 : 2;
                for (int j = 1; j <= ll; j++) P((int)x - (dx > 0 ? j / 2 : -j / 2), (int)y + 1 + j, j == ll ? 0x7cc576 : 0x43a047);
            }
        }
    }
    Disc(c, tx - 1.5f, ty + 3, 1.8f, Mix(0x6d4c2f, 0x0a1020, dk)); Disc(c, tx + 2.0f, ty + 3.5f, 1.8f, Mix(0x5a3d24, 0x0a1020, dk)); Disc(c, tx + 0.3f, ty + 5.5f, 1.8f, Mix(0x6d4c2f, 0x0a1020, dk));
}
static void GenBeach(int theme) {
    g_themeIdx = theme;
    const Theme& T = THEMES[theme];
    Canvas c{ g_bg, LW, LH };
    g_rng = 20261208;
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) {
        float d = BAYER[(x & 1) + (y & 1) * 2];
        u32 col;
        if (y < 42) { float t = y / 41.f, q = floorf(t * 6 + d) / 6.f; col = Mix(T.skyTop, T.skyBot, q); }
        else if (y < 70) { float t = (y - 42) / 27.f, q = floorf(t * 5 + d) / 5.f; col = Mix(T.seaTop, T.seaBot, q); if (y == 42) col = T.horizon; }
        else if (y < 78) { float t = (y - 70) / 7.f, q = floorf(t * 3 + d) / 3.f; col = Mix(T.wetTop, T.wetBot, q); }
        else { col = T.sand; u32 r = Rnd() % 100; if (r < 9) col = T.sandDark; else if (r < 13) col = T.sandLight; }
        c.p[y * LW + x] = col;
    }
    if (theme == 2) {   // 星星 + 月亮
        for (int i = 0; i < 70; i++) { int x = Rnd() % LW, y = Rnd() % 38; PSet(c, x, y, (Rnd() & 3) ? 0x8fa4d8 : 0xffffff); }
        Disc(c, 206, 26, 7, 0xf4f1d0);
        PSet(c, 203, 25, 0xd8d3a8); PSet(c, 205, 29, 0xd8d3a8); PSet(c, 208, 23, 0xd8d3a8); PSet(c, 209, 28, 0xd8d3a8);
        for (int y = 46; y < 68; y += 2) { int w = 3 + (y - 46) / 4; for (int k = -w; k <= w; k += 2) Blend(c, 206 + k + (y % 4), y, 0xf4f1d0, 0.35f); }
    } else if (theme == 1) {   // 夕陽沉到海平面
        for (int y = 24; y < 42; y++) for (int x = 110; x < 146; x++) {
            float dx = x + 0.5f - 128, dy = y + 0.5f - 42, r = sqrtf(dx * dx + dy * dy);
            if (r < 12) PSet(c, x, y, r < 9 ? 0xffd27a : 0xff8a4a); else if (r < 16 && ((x + y) & 1)) Blend(c, x, y, 0xffb070, 0.4f);
        }
        for (int y = 44; y < 70; y += 2) { int w = 10 - (y - 44) / 4; for (int k = -w; k <= w; k++) if (((k + y) % 3) != 0) Blend(c, 128 + k, y, 0xffc070, 0.55f); }
    } else {
        for (int y = 2; y < 34; y++) for (int x = 22; x < 58; x++) {
            float dx = x + 0.5f - 40, dy = y + 0.5f - 17, r = sqrtf(dx * dx + dy * dy);
            if (r < 6.5f) PSet(c, x, y, 0xfff7c2); else if (r < 8.5f) PSet(c, x, y, 0xffe066);
            else if (r < 11 && ((x + y) & 1)) Blend(c, x, y, 0xfff0a0, 0.35f);
        }
    }
    for (int x = 168; x < 216; x++) {
        int hgt = (int)(6 * sinf((x - 168) / 48.f * 3.14159f));
        for (int y = 42 - hgt; y < 42; y++) PSet(c, x, y, Mix(y == 42 - hgt ? 0x4f9e66 : 0x3a7f52, T.skyTop, T.palmDark));
    }
    for (int i = 0; i < 30; i++) { int x = Rnd() % LW, y = 45 + Rnd() % 22, l = 2 + Rnd() % 4; for (int k = 0; k < l; k++) Blend(c, x + k, y, T.sparkle, 0.35f); }
    for (int y = 84; y < LH; y += 7) for (int x = 0; x < LW; x++) {
        int yy = y + (int)lroundf(1.2f * sinf(x * 0.09f + y));
        if (((x / 2) % 5) != 0) Blend(c, x, yy, T.ripple, 0.35f);
    }
    for (int i = 0; i < 8; i++) {
        int x = 70 + Rnd() % 170, y = 82 + Rnd() % 55;
        u32 a = Mix(0xf6b8c6, 0x0a1020, T.palmDark), b2 = Mix(0xffffff, 0x0a1020, T.palmDark), e = Mix(0xe08aa0, 0x0a1020, T.palmDark);
        PSet(c, x, y, a); PSet(c, x + 1, y, b2); PSet(c, x + 2, y, a);
        PSet(c, x, y + 1, e); PSet(c, x + 1, y + 1, a); PSet(c, x + 2, y + 1, e);
    }
    for (int i = 0; i < 2; i++) {
        int x = 90 + Rnd() % 100, y = 90 + Rnd() % 40;
        const int st[][2] = { {0,-2},{0,-1},{-2,0},{-1,0},{0,0},{1,0},{2,0},{-1,1},{1,1},{-2,2},{2,2} };
        for (auto& p : st) PSet(c, x + p[0], y + p[1], Mix(0xff8a3d, 0x0a1020, T.palmDark));
    }
    DrawPalm(c, T.palmDark);
}
static void DrawCloud(Canvas& c, float cx, float cy, float s) {
    const float circ[][3] = { {0,0,5}, {6,-3,6}, {12,0,5}, {6,2,5}, {-4,2,3}, {16,2,3} };
    for (auto& k : circ) {
        float x0 = cx + k[0] * s, y0 = cy + k[1] * s, r = k[2] * s;
        for (int y = (int)(y0 - r); y <= (int)(y0 + r); y++) for (int x = (int)(x0 - r); x <= (int)(x0 + r); x++) {
            if (y >= 41) continue;
            float dx = x + 0.5f - x0, dy = y + 0.5f - y0;
            if (dx * dx + dy * dy <= r * r) PSet(c, x, y, (y > cy + 3 * s) ? THEMES[g_themeIdx].cloudShade : THEMES[g_themeIdx].cloud);
        }
    }
}

// ================================================================ 遊戲狀態
struct Trash { int type, x, y; bool lying, flip; int y0 = 0; u32 age = 0; };   // y0 = 生成位置，age = 已漂流毫秒
struct Crab { float x, y; int dir; u32 born; bool flee; };
struct Gull { float x, y; int dir; u32 born; };
struct Floater { float x, y; std::wstring s; u32 col; u32 t0; int font; };
struct Particle { float x, y, vx, vy; u32 col; u32 t0, life; };
struct Fly { int type; bool lying, flip; float sx, sy; u32 t0; };

struct SaveData {
    int money = 0, capacity = BASE_CAP, bagCount = 0, bagValue = 0; bool hasBag = false;
    int level = 1, xp = 0;
    int upAuto = 0, upValue = 0, upLuck = 0, upSweep = 0;
    int picked = 0, discards = 0, earned = 0, msgBottles = 0, bestCombo = 0, gulls = 0;
    int bestTA = 0, bestSurvSec = 0, bestSurvItems = 0;
    unsigned ach = 0; int lastDaily = 0, streak = 0;
    int sizeLevel = 0, zmode = 0, winx = INT_MIN, winy = INT_MIN; bool autoCasual = false, mute = false;
    long long last = 0;
    int found[NT] = { 0 };
    int qDay = 0, qType[3] = { 0, 1, 2 }, qProg[3] = { 0, 0, 0 }; unsigned qDone = 0;
    int theme = 0; unsigned themesOwned = 1;
    int upNet = 0, lost = 0, bestNoLoss = 0; bool musicOff = false, themeAuto = false;
    std::string syncCode; unsigned devId = 0; long long syncSeen = 0;
} S;

enum Scene { SC_LOADING, SC_TITLE, SC_PLAY, SC_RESULT };
enum GMode { GM_CASUAL, GM_TA, GM_SURV };
enum Overlay { OV_NONE, OV_SHOP, OV_STATS, OV_HELP, OV_PAUSE, OV_QUESTS, OV_BOOK, OV_SETTINGS, OV_SYNC, OV_DEMOEND };
enum DragM { DR_NONE, DR_BAGPRESS, DR_BAG_DESK, DR_BAG_GAME };
static u32 DriftMs() { return DRIFT_BASE_MS + 20000u * (u32)S.upNet; }
enum {
    B_SHOP = 1, B_FULL, B_MENU, B_HOME, B_PAUSE, B_M_CASUAL, B_M_TA, B_M_SURV, B_STATS, B_HELP, B_CLOSE,
    B_BUY0, B_BUY1, B_BUY2, B_BUY3, B_BUY4, B_BUY5, B_RESUME, B_QUITRUN, B_AGAIN, B_TITLE,
    B_QUESTS, B_BOOK, B_SND, B_MUSIC, B_THAUTO, B_AUTOC, B_TH0, B_TH1, B_TH2, B_MORE, B_EXIT, B_GETBAG, B_FSROW, B_CLOSEAPP, B_MINI, B_SYNC, B_SYNC_NEW, B_SYNC_ENTER, B_SYNC_NOW, B_SYNC_OFF, B_SYNC_OK, B_SYNC_BACK,
    B_DL, B_KEY0, B_KEY1, B_KEY2, B_KEY3, B_KEY4, B_KEY5, B_KEY6, B_KEY7, B_KEY8, B_KEY9, B_KEYDEL
};

static Scene g_scene = SC_LOADING;
static GMode g_mode = GM_CASUAL;
static Overlay g_ov = OV_NONE;
static DragM g_drag = DR_NONE;
static float g_dragX = 0, g_dragY = 0, g_downX = 0, g_downY = 0;
static bool g_visible = true;

static std::vector<Trash> g_trash, g_casualBackup;
static std::vector<Crab> g_crabs;
static std::vector<Gull> g_gulls;
static std::vector<Floater> g_floats;
static std::vector<Particle> g_parts;
static std::vector<Fly> g_flies;
static u32 g_t0 = 0, g_loadT0 = 0, g_casualAcc = 0, g_lastFrame = 0;
static u32 g_nextEvent = 0, g_goldenUntil = 0, g_tideUntil = 0, g_nextAuto = 0, g_bagShakeT = 0;
static std::wstring g_toast; static u32 g_toastUntil = 0;
static int g_combo = 0; static u32 g_lastPickT = 0;
static bool g_dirty = false;
// 挑戰回合
static u32 g_runT = 0, g_runSpawnAcc = 0, g_nextCrabT = 0, g_nextGullT = 0;
static int g_score = 0, g_runPicked = 0, g_runReward = 0; static bool g_paused = false, g_newBest = false, g_lost = false;
static int g_bagTop = 110;
static u32 g_noLossMs = 0, g_stormUntil = 0, g_lastThemeCheck = 0, g_lastLossToast = 0; static int g_noLossSec = 0;
static volatile int g_musicTrack = 0;   // 給音訊執行緒讀
static const u32 DEMO_MS = 10 * 60 * 1000;   // 試玩版每次可以玩 10 分鐘
static u32 g_demoPlayMs = 0;
static bool DemoOver() { return P_IsDemo() && g_demoPlayMs >= DEMO_MS; }

static void Toast(const std::wstring& s, u32 ms = 2300) { g_toast = s; g_toastUntil = Now() + ms; }
static void DemoLocked(const wchar_t* what) { Toast(std::wstring(what) + L"是完整版功能，到官網下載就能玩", 3000); P_Beep(2); }
static void Float(float x, float y, const std::wstring& s, u32 col, int font = F_SMALL) { g_floats.push_back({ x, y, s, col, Now(), font }); }
static void Burst(float x, float y, u32 col, int n) {
    for (int i = 0; i < n; i++) {
        float a = (rand() % 628) / 100.f, sp = 12 + rand() % 30;
        g_parts.push_back({ x, y, cosf(a) * sp, sinf(a) * sp - 15, col, Now(), (u32)(350 + rand() % 300) });
    }
}
static int TrashKey(const Trash& t) { return t.y + SprH(TD[t.type].spr, t.lying); }
static void InsertTrash(const Trash& t) {
    auto it = std::upper_bound(g_trash.begin(), g_trash.end(), TrashKey(t), [](int k, const Trash& o) { return k < TrashKey(o); });
    g_trash.insert(it, t);
}
static int PickType() {
    int w[NT], tot = 0;
    for (int i = 0; i < NT; i++) { w[i] = TD[i].weight + (TD[i].rare ? S.upLuck : 0); tot += w[i]; }
    int r = rand() % tot;
    for (int i = 0; i < NT; i++) { if (r < w[i]) return i; r -= w[i]; }
    return 0;
}
static bool SpawnTrash(bool shore = false) {
    if ((int)g_trash.size() >= BEACH_MAX) return false;
    Trash t; t.type = PickType();
    t.lying = TD[t.type].rot && (rand() % 100) < 60;
    t.flip = rand() & 1;
    int w = SprW(TD[t.type].spr, t.lying), h = SprH(TD[t.type].spr, t.lying);
    int maxX = (g_mode == GM_CASUAL || g_scene != SC_PLAY) ? CASUAL_MAX_X : LW - 4;
    t.x = 3 + rand() % std::max(1, maxX - w - 3);
    int ymin = 96, ymax = LH - 4 - h;
    if (g_scene == SC_PLAY && g_mode == GM_SURV) ymin = 68;
    t.y0 = ymin + rand() % std::max(1, ymax - ymin + 1);
    t.age = shore ? (u32)(DriftMs() * (0.35f + (rand() % 30) / 100.f)) : 0;
    t.y = t.y0 - (int)((t.y0 - SEA_Y) * (float)t.age / DriftMs());
    InsertTrash(t);
    g_dirty = true;
    return true;
}

// ================================================================ 存檔
static std::string Serialize() {
    std::string s; char b[256];
    auto kv = [&](const char* k, long long v) { snprintf(b, sizeof(b), "%s=%lld\n", k, v); s += b; };
    S.last = (long long)time(nullptr);
    kv("money", S.money); kv("capacity", S.capacity); kv("hasBag", S.hasBag); kv("bagCount", S.bagCount); kv("bagValue", S.bagValue);
    kv("level", S.level); kv("xp", S.xp); kv("upAuto", S.upAuto); kv("upValue", S.upValue); kv("upLuck", S.upLuck); kv("upSweep", S.upSweep);
    kv("picked", S.picked); kv("discards", S.discards); kv("earned", S.earned); kv("msgBottles", S.msgBottles);
    kv("bestCombo", S.bestCombo); kv("gulls", S.gulls); kv("bestTA", S.bestTA); kv("bestSurvSec", S.bestSurvSec);
    kv("bestSurvItems", S.bestSurvItems); kv("ach", S.ach); kv("lastDaily", S.lastDaily); kv("streak", S.streak);
    kv("size", S.sizeLevel); kv("zmode", S.zmode); kv("x", S.winx); kv("y", S.winy); kv("autoCasual", S.autoCasual); kv("mute", S.mute); kv("last", S.last); kv("qDay", S.qDay); kv("qDone", S.qDone); kv("theme", S.theme); kv("themesOwned", S.themesOwned); kv("upNet", S.upNet); kv("lost", S.lost); kv("bestNoLoss", S.bestNoLoss); kv("musicOff", S.musicOff); kv("themeAuto", S.themeAuto); kv("devId", S.devId); kv("syncSeen", S.syncSeen);
    s += "sync=" + S.syncCode + "\n";
    for (int i = 0; i < 3; i++) { snprintf(b, sizeof(b), "q%d=%d,%d\n", i, S.qType[i], S.qProg[i]); s += b; }
    s += "found="; for (int i = 0; i < NT; i++) { snprintf(b, sizeof(b), "%d,", S.found[i]); s += b; } s += "\n";
    s += "trash=";
    const std::vector<Trash>& L = (g_scene == SC_PLAY && g_mode != GM_CASUAL) || g_scene == SC_RESULT ? g_casualBackup : g_trash;
    for (auto& t : L) { snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d,%u;", t.type, t.x, t.y, t.lying ? 1 : 0, t.flip ? 1 : 0, t.y0, t.age); s += b; }
    s += "\n";
    return s;
}
static bool g_syncDirtyFlag = false;
static void SaveNow() { P_SaveFile(Serialize()); g_dirty = false; g_syncDirtyFlag = true; }
static bool Deserialize(const std::string& data) {
    if (data.empty()) return false;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t e = data.find('\n', pos); if (e == std::string::npos) e = data.size();
        std::string line = data.substr(pos, e - pos); pos = e + 1;
        size_t eq = line.find('='); if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq); const char* v = line.c_str() + eq + 1;
        long long n = atoll(v);
        if (k == "found") { const char* p = v; for (int i = 0; i < NT && *p; i++) { S.found[i] = atoi(p); const char* q = strchr(p, ','); if (!q) break; p = q + 1; } continue; }
        if (k.size() == 2 && k[0] == 'q' && k[1] >= '0' && k[1] <= '2') { int i = k[1] - '0'; sscanf(v, "%d,%d", &S.qType[i], &S.qProg[i]); continue; }
        if (k == "sync") { std::string c; for (const char* p = v; *p; p++) if (*p >= '0' && *p <= '9') c += *p; S.syncCode = c.size() == 12 ? c : ""; continue; }
        if (k == "trash") {
            const char* p = v;
            while (*p) {
                int t, x, y, l, f, y0 = 0, used = 0; unsigned age = 0;
                const char* semi = strchr(p, ';'); if (!semi) break;
                int nf = sscanf(p, "%d,%d,%d,%d,%d,%d,%u", &t, &x, &y, &l, &f, &y0, &age);
                used = (int)(semi - p) + 1;
                if (nf >= 5 && t >= 0 && t < NT && (int)g_trash.size() < BEACH_MAX) {
                    Trash tr{ t, x, y, l != 0, f != 0 };
                    if (nf >= 7) { tr.y0 = y0; tr.age = age; } else { tr.y0 = std::max(y, 96); tr.age = 0; tr.y = tr.y0; }
                    InsertTrash(tr);
                }
                p += used;
            }
            continue;
        }
#define LD(name, field) else if (k == name) S.field = (decltype(S.field))n
        if (0) {}
        LD("money", money); LD("capacity", capacity); LD("hasBag", hasBag); LD("bagCount", bagCount); LD("bagValue", bagValue);
        LD("level", level); LD("xp", xp); LD("upAuto", upAuto); LD("upValue", upValue); LD("upLuck", upLuck); LD("upSweep", upSweep);
        LD("picked", picked); LD("discards", discards); LD("earned", earned); LD("msgBottles", msgBottles);
        LD("bestCombo", bestCombo); LD("gulls", gulls); LD("bestTA", bestTA); LD("bestSurvSec", bestSurvSec);
        LD("bestSurvItems", bestSurvItems); LD("ach", ach); LD("lastDaily", lastDaily); LD("streak", streak);
        LD("size", sizeLevel); LD("zmode", zmode); LD("x", winx); LD("y", winy); LD("autoCasual", autoCasual); LD("mute", mute); LD("last", last); LD("qDay", qDay); LD("qDone", qDone); LD("theme", theme); LD("themesOwned", themesOwned); LD("upNet", upNet); LD("lost", lost); LD("bestNoLoss", bestNoLoss); LD("musicOff", musicOff); LD("themeAuto", themeAuto); LD("devId", devId); LD("syncSeen", syncSeen);
#undef LD
    }
    S.capacity = std::max(BASE_CAP, S.capacity); S.level = std::max(1, S.level);
    S.sizeLevel = std::min(3, std::max(0, S.sizeLevel)); S.zmode = std::min(2, std::max(0, S.zmode));
    S.bagCount = std::min(std::max(0, S.bagCount), S.capacity);
    S.themesOwned |= 1; S.theme = std::min(2, std::max(0, S.theme)); if (!(S.themesOwned & (1u << S.theme))) S.theme = 0;
    for (int i = 0; i < 3; i++) S.qType[i] = std::min(8, std::max(0, S.qType[i]));
    return true;
}

// ================================================================ 成就 / 等級 / 每日
struct Ach { const wchar_t* name; const wchar_t* desc; int reward; };
static const Ach ACH[] = {
    { L"第一步", L"撿起第一個垃圾", 10 },
    { L"淨灘新手", L"累計撿 100 個", 50 },
    { L"淨灘達人", L"累計撿 1000 個", 300 },
    { L"第一袋", L"丟掉第一袋垃圾", 20 },
    { L"回收常客", L"丟掉 20 袋", 150 },
    { L"小富翁", L"累計賺 $500", 50 },
    { L"大富翁", L"累計賺 $5000", 500 },
    { L"連擊高手", L"連擊達到 20", 80 },
    { L"手速驚人", L"限時挑戰 80 分", 100 },
    { L"海灘守護者", L"生存模式撐過 90 秒", 100 },
    { L"尋寶家", L"找到 5 個漂流瓶", 100 },
    { L"海鷗之友", L"收到 10 次海鷗禮物", 80 },
    { L"圖鑑大師", L"12 種垃圾全部撿過", 200 },
    { L"滴水不漏", L"休閒模式連續 3 分鐘沒垃圾流進海", 150 },
};
static const int NACH = sizeof(ACH) / sizeof(ACH[0]);
static int BookCount() { int n = 0; for (int i = 0; i < NT; i++) n += S.found[i] > 0; return n; }
static void CheckAch() {
    bool cond[NACH] = { S.picked >= 1, S.picked >= 100, S.picked >= 1000, S.discards >= 1, S.discards >= 20,
        S.earned >= 500, S.earned >= 5000, S.bestCombo >= 20, S.bestTA >= 80, S.bestSurvSec >= 90, S.msgBottles >= 5, S.gulls >= 10, BookCount() == NT, S.bestNoLoss >= 180 };
    for (int i = 0; i < NACH; i++) if (cond[i] && !(S.ach & (1u << i))) {
        S.ach |= 1u << i;
        S.money += ACH[i].reward; S.earned += ACH[i].reward;
        P_Popup(WF(L"★ 成就解鎖：") + ACH[i].name + WF(L"　+$%d", ACH[i].reward));
        g_dirty = true;
    }
}
static int XpNeed(int lv) { return 10 + 8 * lv; }
static void AddXp(int n) {
    S.xp += n;
    while (S.xp >= XpNeed(S.level)) {
        S.xp -= XpNeed(S.level); S.level++;
        int r = S.level * 10; S.money += r; S.earned += r;
        P_Popup(WF(L"升級！Lv.%d　獎勵 $%d", S.level, r));
        P_Beep(1);
    }
}
#ifdef BT_WEB
int g_tzOffsetSec = 0;   // 網頁版：瀏覽器時區（WASI 沒有時區資料）
static struct tm* LocalTm(time_t t) { t += g_tzOffsetSec; return gmtime(&t); }
#else
static struct tm* LocalTm(time_t t) { return localtime(&t); }
#endif
static int DayNum(time_t t) { struct tm* lt = LocalTm(t); return (lt->tm_year + 1900) * 10000 + (lt->tm_mon + 1) * 100 + lt->tm_mday; }
static void DailyBonus() {
    time_t now = time(nullptr);
    int today = DayNum(now), yest = DayNum(now - 86400);
    if (S.lastDaily == today) return;
    S.streak = (S.lastDaily == yest) ? S.streak + 1 : 1;
    S.lastDaily = today;
    int r = 20 + 10 * std::min(S.streak, 7);
    S.money += r; S.earned += r;
    P_Popup(WF(L"每日登入獎勵（連續第 %d 天）+$%d", S.streak, r));
    g_dirty = true;
}

// ================================================================ 每日任務
enum { Q_PICK, Q_BAG, Q_COMBO, Q_TA, Q_SURV, Q_GULL, Q_RARE, Q_EARN, Q_SAVE, NQ };
struct QDef { const wchar_t* fmt; int target, reward; bool best; };
static const QDef QD[NQ] = {
    { L"撿 %d 個垃圾", 60, 50, false }, { L"丟掉 %d 袋垃圾", 2, 60, false }, { L"連擊達到 %d", 12, 50, true },
    { L"限時挑戰拿到 %d 分", 40, 70, true }, { L"生存模式撐過 %d 秒", 45, 70, true }, { L"點到 %d 隻海鷗", 1, 40, false },
    { L"撿到 %d 個稀有垃圾", 1, 60, false }, { L"賺到 $%d", 150, 50, false },
    { L"連續 %d 秒沒垃圾流進海", 90, 60, true },
};
static std::wstring QText(int q) { return WF(QD[q].fmt, QD[q].target); }
static void EnsureQuests() {
    int d = DayNum(time(nullptr));
    if (S.qDay == d) return;
    S.qDay = d; S.qDone = 0;
    unsigned seed = (unsigned)d * 2654435761u; bool used[NQ] = {}; int n = 0;
    while (n < 3) { seed = seed * 1103515245u + 12345u; int q = (seed >> 16) % NQ; if (used[q]) continue; used[q] = true; S.qType[n] = q; S.qProg[n] = 0; n++; }
    g_dirty = true;
}
static void QuestEvent(int type, int amount) {
    EnsureQuests();
    for (int i = 0; i < 3; i++) {
        if (S.qType[i] != type || (S.qDone & (1u << i))) continue;
        const QDef& q = QD[type];
        S.qProg[i] = q.best ? std::max(S.qProg[i], amount) : S.qProg[i] + amount;
        if (S.qProg[i] >= q.target) {
            S.qProg[i] = q.target; S.qDone |= 1u << i;
            S.money += q.reward; S.earned += q.reward;
            P_Popup(WF(L"每日任務完成：") + QText(type) + WF(L"　+$%d", q.reward));
            P_Beep(1);
        }
        g_dirty = true;
    }
}
static std::wstring BagKey() { return P_IsMobile() ? std::wstring(L"點右下角「拿袋子」") : std::wstring(L"按 Alt+T+C"); }

// ================================================================ 雲端同步（同步碼 12 位數字）
enum { REQ_PULL = 1, REQ_PUSH, REQ_CREATE, REQ_LINK, REQ_FLUSH };
static bool g_syncBusy = false, g_syncDirty = false, g_applying = false;
static u32 g_nextSync = 0, g_syncOkAt = 0;
static std::wstring g_syncStatus = L"";
static std::string g_syncEntry, g_pendingCode;
static bool g_syncEntering = false;
static std::wstring CodeW(const std::string& c) {
    std::wstring w; for (size_t i = 0; i < c.size(); i++) { if (i && i % 4 == 0) w += L' '; w += (wchar_t)c[i]; } return w;
}
static std::string SyncPayload() {
    char h[64]; snprintf(h, sizeof(h), "%lld\n%u\n", (long long)time(nullptr), S.devId);
    return std::string(h) + Serialize();
}
static void SendPush(bool blocking) {
    if (S.syncCode.empty()) return;
    g_syncBusy = !blocking;
    P_Http(blocking ? REQ_FLUSH : REQ_PUSH, "PUT", "/api/sync?code=" + S.syncCode, SyncPayload(), blocking);
}
static void Game_SyncFlush() { if (g_syncDirtyFlag) { g_syncDirtyFlag = false; g_syncDirty = true; } if (!S.syncCode.empty() && g_syncDirty) SendPush(true); }
// 把雲端的存檔套用到本機，但保留這台裝置自己的設定
static void ApplyRemote(const std::string& data) {
    SaveData keep = S;
    std::vector<Trash> keepTrash = g_trash;
    S = SaveData();
    g_trash.clear();
    g_applying = true;
    bool ok = Deserialize(data);
    g_applying = false;
    if (!ok) { S = keep; g_trash = keepTrash; return; }
    S.winx = keep.winx; S.winy = keep.winy; S.sizeLevel = keep.sizeLevel; S.zmode = keep.zmode;
    S.mute = keep.mute; S.musicOff = keep.musicOff; S.autoCasual = keep.autoCasual;
    S.syncCode = keep.syncCode; S.devId = keep.devId; S.syncSeen = keep.syncSeen;
    if (g_scene == SC_PLAY && g_mode != GM_CASUAL) { g_casualBackup = g_trash; g_trash = keepTrash; }
    if (!g_customBg) GenBeach(S.theme);
    P_SaveFile(Serialize());
    g_dirty = false; g_syncDirty = false;
}
// 回傳 false 表示格式不對
static bool ParseRemote(const std::string& body, long long* upd, unsigned* dev, std::string* data) {
    size_t a = body.find('\n'); if (a == std::string::npos) return false;
    size_t b = body.find('\n', a + 1); if (b == std::string::npos) return false;
    *upd = atoll(body.c_str()); *dev = (unsigned)strtoul(body.c_str() + a + 1, nullptr, 10); *data = body.substr(b + 1);
    return true;
}
static void Game_HttpDone(int req, int status, const std::string& body) {
    g_syncBusy = false;
    u32 now = Now();
    if (status <= 0) { g_syncStatus = L"連不上伺服器，稍後會再試"; g_nextSync = now + 60000; if (req == REQ_LINK || req == REQ_CREATE) Toast(L"連不上伺服器，請檢查網路"); return; }
    if (status == 503) { g_syncStatus = L"伺服器還沒設定好同步功能"; g_nextSync = now + 300000; return; }
    long long upd = 0; unsigned dev = 0; std::string data;
    switch (req) {
    case REQ_PULL:
        if (status == 200 && ParseRemote(body, &upd, &dev, &data)) {
            if (dev != S.devId && upd > S.syncSeen) {
                S.syncSeen = upd; ApplyRemote(data);
                Toast(L"已同步另一台裝置的進度", 3000);
                g_syncOkAt = now; g_syncStatus = L"已同步"; g_nextSync = now + 30000;
                return;
            }
            S.syncSeen = std::max(S.syncSeen, upd);
        }
        if (status == 200 || status == 404) {
            if (g_syncDirty || status == 404) { SendPush(false); return; }
            g_syncOkAt = now; g_syncStatus = L"已同步";
        } else g_syncStatus = WF(L"同步失敗（%d）", status);
        g_nextSync = now + 30000;
        break;
    case REQ_PUSH: case REQ_FLUSH:
        if (status == 200) { S.syncSeen = atoll(body.c_str()); g_syncDirty = false; g_syncOkAt = now; g_syncStatus = L"已同步"; P_SaveFile(Serialize()); }
        else g_syncStatus = WF(L"上傳失敗（%d）", status);
        g_nextSync = now + 30000;
        break;
    case REQ_CREATE:
        if (status == 200) {
            S.syncCode = g_pendingCode; S.syncSeen = atoll(body.c_str()); g_syncDirty = false; g_syncOkAt = now; g_syncStatus = L"已同步";
            SaveNow(); Toast(L"同步碼建立好了！在另一台裝置輸入它", 3500); P_Beep(0);
        } else if (status == 409) Toast(L"同步碼重複了，請再按一次"); else Toast(WF(L"建立失敗（%d）", status));
        break;
    case REQ_LINK:
        if (status == 200 && ParseRemote(body, &upd, &dev, &data)) {
            S.syncCode = g_pendingCode; S.syncSeen = upd;
            ApplyRemote(data);
            S.syncCode = g_pendingCode; S.syncSeen = upd; P_SaveFile(Serialize());
            g_syncEntering = false; g_syncOkAt = now; g_syncStatus = L"已同步"; g_nextSync = now + 30000;
            Toast(L"連結成功！已載入雲端上的進度", 3500); P_Beep(1);
        } else if (status == 404) { Toast(L"找不到這個同步碼，請再確認"); P_Beep(2); }
        else Toast(WF(L"連結失敗（%d）", status));
        break;
    }
}
static void SyncTick() {
    if (g_syncDirtyFlag) { g_syncDirtyFlag = false; g_syncDirty = true; }
    if (S.syncCode.empty() || g_syncBusy || g_applying) return;
    u32 now = Now();
    if (now < g_nextSync) return;
    g_syncBusy = true;
    g_nextSync = now + 30000;
    P_Http(REQ_PULL, "GET", "/api/sync?code=" + S.syncCode, "", false);
}
static void SyncCreate() {
    if (g_syncBusy) return;
    std::string c;
    unsigned r = (unsigned)time(nullptr) ^ (S.devId * 2654435761u) ^ Now();
    for (int i = 0; i < 12; i++) { r = r * 1103515245u + 12345u + (unsigned)rand(); c += (char)('0' + (r >> 16) % 10); }
    if (c[0] == '0') c[0] = '7';
    g_pendingCode = c; g_syncBusy = true;
    P_Http(REQ_CREATE, "PUT", "/api/sync?create=1&code=" + c, SyncPayload(), false);
}
static void SyncLink() {
    if (g_syncEntry.size() != 12) { Toast(L"同步碼是 12 位數字"); return; }
    if (g_syncBusy) return;
    g_pendingCode = g_syncEntry; g_syncBusy = true;
    P_Http(REQ_LINK, "GET", "/api/sync?code=" + g_syncEntry, "", false);
}

// ================================================================ 商店
struct ShopItem { const wchar_t* name; int maxLv; };
static const int NSHOP = 6;
static const ShopItem SHOP[NSHOP] = { { L"大垃圾袋", 999 }, { L"自動夾子", 5 }, { L"價值提升", 10 }, { L"幸運星", 5 }, { L"大掃把", 4 }, { L"攔截網", 4 } };
static int ShopLv(int i) { int v[NSHOP] = { (S.capacity - BASE_CAP) / UPGRADE_ADD, S.upAuto, S.upValue, S.upLuck, S.upSweep, S.upNet }; return v[i]; }
static int ShopPrice(int i) {
    int lv = ShopLv(i);
    switch (i) {
    case 0: return UPGRADE_COST;
    case 1: return 150 << lv;
    case 2: return 100 + 100 * lv;
    case 3: return 120 + 120 * lv;
    case 4: return 200 + 200 * lv;
    default: return 150 + 150 * lv;
    }
}
static std::wstring ShopDesc(int i) {
    switch (i) {
    case 0: return WF(L"每袋 +6 格（目前每袋 %d 個）", S.capacity);
    case 1: return S.upAuto ? WF(L"每 %d 秒自動撿一個（要有袋子）", std::max(4, 14 - 2 * S.upAuto)) : WF(L"每 12 秒自動幫你撿一個（要有袋子）");
    case 2: return WF(L"丟袋收入 +10%%（目前 +%d%%）", S.upValue * 10);
    case 3: return WF(L"稀有垃圾更常出現、螃蟹變少");
    case 4: return WF(L"點一下多撿周圍 %d 個", S.upSweep + 1);
    default: return WF(L"垃圾漂流時間 +20 秒（目前 %d 秒）", (int)(DriftMs() / 1000));
    }
}
static u32 AutoInterval() { return (u32)std::max(4, 14 - 2 * S.upAuto) * 1000; }
static bool ShopLocked(int i) { return P_IsDemo() && i >= 2; }
static void Buy(int i) {
    if (ShopLocked(i)) { g_ov = OV_NONE; DemoLocked(SHOP[i].name); return; }
    if (ShopLv(i) >= SHOP[i].maxLv) { Toast(L"已經是最高等級"); return; }
    int p = ShopPrice(i);
    if (S.money < p) { Toast(WF(L"錢不夠！需要 $%d", p)); P_Beep(2); return; }
    S.money -= p;
    switch (i) {
    case 0: S.capacity += UPGRADE_ADD; break;
    case 1: S.upAuto++; g_nextAuto = Now() + AutoInterval(); break;
    case 2: S.upValue++; break;
    case 3: S.upLuck++; break;
    case 4: S.upSweep++; break;
    case 5: { u32 o = DriftMs(); S.upNet++; u32 n = DriftMs(); for (auto& t : g_trash) t.age = (u32)((double)t.age * n / o); break; }
    }
    Toast(WF(L"購買成功：") + SHOP[i].name);
    P_Beep(1);
    SaveNow();
}

// ================================================================ 動作
static const wchar_t* MSG_QUOTES[] = {
    L"「謝謝你讓海變乾淨了一點點。」", L"「每個瓶子都有自己回家的路。」", L"「今天也是撿垃圾的好日子！」",
    L"「海龜們向你致敬。」", L"「少用一次性塑膠，海浪會記得你。」", L"「這張紙條漂了三年才遇到你。」",
};
static void GetBag() {
    if (S.hasBag) { Toast(L"永遠只能有一個袋子喔！"); return; }
    S.hasBag = true; S.bagCount = 0; S.bagValue = 0; g_dirty = true; g_bagShakeT = Now();
    Toast(L"拿到新的垃圾袋！點垃圾把它裝進去");
}
static void Discard() {
    if (!S.hasBag || S.bagCount == 0) { Toast(L"袋子是空的，先撿點垃圾吧"); return; }
    bool full = S.bagCount >= S.capacity;
    float mult = (1.f + 0.1f * S.upValue) * (full ? 1.2f : 1.f);
    int reward = std::max(1, (int)lroundf(S.bagValue * mult));
    S.money += reward; S.earned += reward; S.discards++;
    S.hasBag = false; S.bagCount = 0; S.bagValue = 0;
    P_Popup(WF(L"已丟棄，賺取%d元", reward));
    QuestEvent(Q_BAG, 1); QuestEvent(Q_EARN, reward);
    Float(BAG_CX - 10, 100, WF(L"+$%d", reward), 0xffe25a, F_BIG);
    if (full) Toast(L"滿袋加成 +20%！" + BagKey() + L"拿新袋子", 3500);
    else Toast(BagKey() + L"拿新袋子", 3000);
    P_Beep(0);
    CheckAch();
    SaveNow();
}
static void Collect(const Trash& t, bool byAuto) {
    const TrashDef& d = TD[t.type];
    u32 now = Now();
    int w = SprW(d.spr, t.lying), h = SprH(d.spr, t.lying);
    float cx = t.x + w / 2.f, cy = t.y + h / 2.f;
    bool golden = now < g_goldenUntil && g_mode == GM_CASUAL;
    int val = d.value * (golden ? 2 : 1);
    if (!byAuto) {
        g_combo = (now - g_lastPickT <= 1200) ? g_combo + 1 : 1;
        g_lastPickT = now;
        if (g_combo > S.bestCombo) S.bestCombo = g_combo;
        QuestEvent(Q_COMBO, g_combo);
    }
    if (g_mode == GM_CASUAL) {
        S.bagCount++; S.bagValue += val;
        g_flies.push_back({ t.type, t.lying, t.flip, cx, cy, now });
        if (!byAuto && g_combo >= 5 && g_combo % 5 == 0) {
            int b = g_combo / 5 * 2; S.money += b; S.earned += b;
            Float(cx, cy - 10, WF(L"%d 連擊！+$%d", g_combo, b), 0xffe25a, F_HUD);
        }
        if (S.bagCount >= S.capacity) Toast(L"裝滿了！拖到資源回收筒丟掉（現在丟也可以）", 3000);
    } else {
        int pts = (int)lroundf(val * (1.f + g_combo / 10.f));
        g_score += pts; g_runPicked++;
        Float(cx, cy - 6, WF(L"+%d", pts), 0xffffff, F_SMALL);
    }
    if (t.type == T_MSG) {
        S.msgBottles++;
        int bonus = 10; S.money += bonus; S.earned += bonus;
        P_Popup(WF(L"撿到漂流瓶！") + MSG_QUOTES[rand() % 6] + WF(L" +$%d", bonus));
    }
    Burst(cx, cy, golden ? 0xffe14d : 0xffffff, byAuto ? 4 : 7);
    if (!byAuto && t.type != T_MSG) P_Beep(3);
    if (S.found[t.type] == 0) Float(cx, cy - 14, std::wstring(L"圖鑑新增：") + d.name, 0x9fffb0, F_SMALL);
    S.found[t.type]++;
    QuestEvent(Q_PICK, 1);
    if (d.rare) QuestEvent(Q_RARE, 1);
    S.picked++;
    AddXp(d.xp);
    g_dirty = true;
    CheckAch();
}
static int HitTrash(float lx, float ly) {
    for (int i = (int)g_trash.size() - 1; i >= 0; i--) {
        Trash& t = g_trash[i];
        int w = SprW(TD[t.type].spr, t.lying), h = SprH(TD[t.type].spr, t.lying);
        if (lx >= t.x - 1 && lx < t.x + w + 1 && ly >= t.y - 1 && ly < t.y + h + 1) return i;
    }
    return -1;
}
static bool CanCollect() {
    if (g_mode != GM_CASUAL) return true;
    if (!S.hasBag) { Toast(L"沒有垃圾袋！" + BagKey() + L"拿一個"); P_Beep(2); return false; }
    if (S.bagCount >= S.capacity) { Toast(L"袋子滿了！先拖去資源回收筒"); P_Beep(2); return false; }
    return true;
}
static void PickAt(int idx) {
    if (!CanCollect()) return;
    Trash t = g_trash[idx];
    g_trash.erase(g_trash.begin() + idx);
    Collect(t, false);
    if (S.upSweep > 0) {   // 大掃把
        int extra = S.upSweep;
        float cx = t.x + 3, cy = t.y + 3, r = 10.f + 3 * S.upSweep;
        for (int i = (int)g_trash.size() - 1; i >= 0 && extra > 0; i--) {
            Trash& o = g_trash[i];
            float dx = o.x + 3 - cx, dy = o.y + 3 - cy;
            if (dx * dx + dy * dy <= r * r) {
                if (g_mode == GM_CASUAL && S.bagCount >= S.capacity) break;
                Trash cp = o; g_trash.erase(g_trash.begin() + i); Collect(cp, true); extra--;
            }
        }
    }
}
static void StartRun(GMode m) {
    if (g_scene == SC_PLAY && g_mode != GM_CASUAL) {} else g_casualBackup = g_trash;
    g_mode = m; g_scene = SC_PLAY; g_ov = OV_NONE;
    g_trash.clear(); g_crabs.clear(); g_gulls.clear(); g_flies.clear(); g_floats.clear();
    g_runT = 0; g_runSpawnAcc = 0; g_score = 0; g_runPicked = 0; g_combo = 0; g_paused = false;
    g_nextCrabT = 5000; g_nextGullT = 8000;
    int init = m == GM_TA ? 25 : 10;
    for (int i = 0; i < init; i++) SpawnTrash();
    Toast(m == GM_TA ? L"限時 60 秒！盡量撿，連擊有加分" : L"別讓沙灘被淹沒！垃圾到 50 個就輸了", 3000);
}
static void LeaveRunToTitle() {
    if (g_mode != GM_CASUAL) { g_trash = g_casualBackup; g_crabs.clear(); g_gulls.clear(); }
    g_mode = GM_CASUAL; g_scene = SC_TITLE; g_ov = OV_NONE; g_paused = false;
}
static void EndRun(bool lost) {
    g_lost = lost;
    g_newBest = false;
    if (g_mode == GM_TA) {
        if (g_score > S.bestTA) { S.bestTA = g_score; g_newBest = true; }
        g_runReward = g_score / 3;
        QuestEvent(Q_TA, g_score);
    } else {
        int sec = (int)(g_runT / 1000);
        if (sec > S.bestSurvSec) { S.bestSurvSec = sec; g_newBest = true; }
        if (g_runPicked > S.bestSurvItems) S.bestSurvItems = g_runPicked;
        g_runReward = g_runPicked / 3 + sec / 5;
        QuestEvent(Q_SURV, sec);
    }
    S.money += g_runReward; S.earned += g_runReward;
    QuestEvent(Q_EARN, g_runReward);
    g_scene = SC_RESULT; g_ov = OV_NONE;
    P_Beep(lost ? 2 : 0);
    CheckAch();
    SaveNow();
}
static void StartCasual() {
    if (g_mode != GM_CASUAL) { g_trash = g_casualBackup; g_mode = GM_CASUAL; }
    g_scene = SC_PLAY; g_ov = OV_NONE;
    if (!S.hasBag) Toast(BagKey() + L"拿垃圾袋，開始清沙灘！", 4000);
}
static void FinishLoading() {
    g_scene = S.autoCasual ? SC_PLAY : SC_TITLE;
    if (g_scene == SC_PLAY) StartCasual();
    DailyBonus();
    EnsureQuests();
    g_nextEvent = Now() + 30000 + rand() % 30000;
}
static void OnButton(int id) {
    switch (id) {
    case B_SHOP: g_ov = OV_SHOP; if (g_mode != GM_CASUAL && g_scene == SC_PLAY) g_paused = true; break;
    case B_STATS: g_ov = OV_STATS; break;
    case B_HELP: g_ov = OV_HELP; break;
    case B_CLOSE: g_ov = OV_NONE; g_paused = false; break;
    case B_FULL: P_ToggleFullscreen(); break;
    case B_MENU: g_ov = OV_SETTINGS; if (g_mode != GM_CASUAL && g_scene == SC_PLAY) g_paused = true; break;
    case B_QUESTS: EnsureQuests(); g_ov = OV_QUESTS; break;
    case B_BOOK: g_ov = OV_BOOK; break;
    case B_SND: S.mute = !S.mute; g_dirty = true; P_Beep(3); break;
    case B_MUSIC: S.musicOff = !S.musicOff; g_dirty = true; break;
    case B_THAUTO: S.themeAuto = !S.themeAuto; g_dirty = true; g_lastThemeCheck = 0; break;
    case B_AUTOC: S.autoCasual = !S.autoCasual; g_dirty = true; break;
    case B_TH0: case B_TH1: case B_TH2: {
        int t = id - B_TH0;
        if (P_IsDemo() && t > 0) { g_ov = OV_NONE; DemoLocked(L"夕陽和夜晚主題"); break; }
        if (!(S.themesOwned & (1u << t))) {
            if (S.money < THEMES[t].price) { P_Beep(2); break; }
            S.money -= THEMES[t].price; S.themesOwned |= 1u << t; P_Beep(0);
        }
        S.theme = t; if (!g_customBg) GenBeach(t); SaveNow(); break;
    }
    case B_MORE: g_ov = OV_NONE; P_ShowMenu(); break;
    case B_FSROW: P_ToggleFullscreen(); break;
    case B_EXIT: SaveNow(); P_Exit(); break;
    case B_GETBAG: GetBag(); break;
    case B_CLOSEAPP: SaveNow(); Game_SyncFlush(); P_Exit(); break;
    case B_MINI: P_Minimize(); break;
    case B_SYNC: if (P_IsDemo()) { g_ov = OV_NONE; DemoLocked(L"雲端同步"); break; } g_ov = OV_SYNC; g_syncEntering = false; g_syncEntry.clear(); break;
    case B_SYNC_NEW: SyncCreate(); break;
    case B_SYNC_ENTER: g_syncEntering = true; g_syncEntry.clear(); break;
    case B_SYNC_BACK: g_syncEntering = false; break;
    case B_SYNC_OK: SyncLink(); break;
    case B_SYNC_NOW: g_nextSync = 0; g_syncDirtyFlag = true; g_syncStatus = L"同步中…"; break;
    case B_SYNC_OFF: S.syncCode.clear(); S.syncSeen = 0; SaveNow(); Toast(L"已解除同步（雲端資料還在，可以再輸入同步碼連回來）", 3500); break;
    case B_KEYDEL: if (!g_syncEntry.empty()) g_syncEntry.pop_back(); break;
    case B_HOME: if (g_mode != GM_CASUAL && g_scene == SC_PLAY) g_ov = OV_PAUSE; else LeaveRunToTitle(); break;
    case B_PAUSE: g_ov = OV_PAUSE; break;
    case B_RESUME: g_ov = OV_NONE; g_paused = false; break;
    case B_QUITRUN: LeaveRunToTitle(); break;
    case B_M_CASUAL: StartCasual(); if (DemoOver()) g_ov = OV_DEMOEND; break;
    case B_M_TA: StartRun(GM_TA); if (DemoOver()) g_ov = OV_DEMOEND; break;
    case B_M_SURV: if (P_IsDemo()) { DemoLocked(L"生存模式"); break; } StartRun(GM_SURV); break;
    case B_AGAIN: if (P_IsDemo() && g_mode == GM_SURV) break; StartRun(g_mode); if (DemoOver()) g_ov = OV_DEMOEND; break;
    case B_DL: P_OpenUrl("/download"); break;
    case B_TITLE: LeaveRunToTitle(); break;
    default:
        if (id >= B_BUY0 && id <= B_BUY5) Buy(id - B_BUY0);
        else if (id >= B_KEY0 && id <= B_KEY9 && g_syncEntry.size() < 12) g_syncEntry += (char)('0' + id - B_KEY0);
        break;
    }
}

// ================================================================ 輸入
// 回傳 1 = 點到空白背景（平台可以拖移視窗）
static int Game_MouseDown(float lx, float ly) {
    g_mx = lx; g_my = ly; g_downX = lx; g_downY = ly;
    if (g_scene == SC_LOADING) return 0;
    int b = HitBtn(lx, ly);
    if (b >= 0) { g_pressBtn = b; return 0; }
    if (g_ov != OV_NONE) return 0;
    if (g_scene != SC_PLAY) return 1;
    u32 now = Now();
    if (g_mode == GM_CASUAL && S.hasBag) {
        if (lx >= BAG_CX - 15 && lx < BAG_CX + 15 && ly >= g_bagTop - 2 && ly < BAG_BOTTOM + 2) { g_drag = DR_BAGPRESS; return 0; }
    }
    if (g_paused) return 0;
    for (size_t i = 0; i < g_gulls.size(); i++) {
        Gull& g = g_gulls[i];
        if (lx >= g.x - 2 && lx < g.x + 13 && ly >= g.y - 2 && ly < g.y + 8) {
            S.gulls++; QuestEvent(Q_GULL, 1);
            if (g_mode == GM_CASUAL) { S.money += 5; S.earned += 5; QuestEvent(Q_EARN, 5); Float(g.x, g.y, L"+$5 海鷗的禮物", 0xffe25a, F_HUD); }
            else { g_score += 8; Float(g.x, g.y, L"+8", 0xffe25a, F_HUD); }
            for (int k = 0; k < 6; k++) g_parts.push_back({ g.x + 5, g.y + 4, (float)(rand() % 40 - 20), (float)(-20 - rand() % 20), 0xffd23a, now, 900 });
            g_gulls.erase(g_gulls.begin() + i); P_Beep(1); CheckAch(); g_dirty = true;
            return 0;
        }
    }
    for (auto& c : g_crabs) {
        if (!c.flee && lx >= c.x - 1 && lx < c.x + 12 && ly >= c.y - 1 && ly < c.y + 8) {
            c.flee = true;
            if (g_mode == GM_CASUAL) { int p = std::min(S.money, 3); S.money -= p; Toast(WF(L"螃蟹不是垃圾！放牠走吧（-$%d）", p)); }
            else { g_score = std::max(0, g_score - 5); g_combo = 0; Float(c.x, c.y - 4, L"-5 螃蟹不是垃圾", 0xff6060, F_SMALL); }
            P_Beep(2);
            return 0;
        }
    }
    int i = HitTrash(lx, ly);
    if (i >= 0) { PickAt(i); return 0; }
    return 1;
}
static void Game_MouseMove(float lx, float ly) {
    g_mx = lx; g_my = ly; g_mouseIn = true;
    if (g_drag == DR_BAGPRESS && fabsf(lx - g_downX) + fabsf(ly - g_downY) > 3) {
        if (S.bagCount == 0) { Toast(L"袋子是空的，先撿點垃圾吧"); g_drag = DR_NONE; return; }
        if (P_Fullscreen()) { g_drag = DR_BAG_GAME; }
        else { g_drag = DR_BAG_DESK; P_BeginGhost(); }
    }
    if (g_drag == DR_BAG_DESK) P_MoveGhost();
    if (g_drag == DR_BAG_GAME) { g_dragX = lx; g_dragY = ly; }
}
static bool OverGameBin(float lx, float ly) { return lx >= BIN_X0 - 4 && lx < BIN_X1 + 4 && ly >= BIN_BOTTOM - 26 && ly < BIN_BOTTOM + 3; }
static void Game_MouseUp(float lx, float ly) {
    if (g_pressBtn >= 0) { int id = g_pressBtn; g_pressBtn = -1; if (HitBtn(lx, ly) == id) OnButton(id); return; }
    if (g_drag == DR_BAG_DESK) {
        g_drag = DR_NONE;
        int r = P_EndGhost();
        if (r == 2) Discard();
        else if (r == 0) Toast(L"找不到桌面的資源回收筒（要顯示桌面圖示）。也可以按 F11 用遊戲內回收桶", 4000);
        else Toast(L"要放到桌面的資源回收筒上才算喔！", 2500);
    } else if (g_drag == DR_BAG_GAME) {
        g_drag = DR_NONE;
        if (OverGameBin(lx, ly)) Discard(); else Toast(L"把袋子拖到旁邊的綠色回收桶");
    } else if (g_drag == DR_BAGPRESS) {
        g_drag = DR_NONE;
        Toast(P_Fullscreen() ? WF(L"袋子 %d/%d，價值 $%d。拖到綠色回收桶就能丟", S.bagCount, S.capacity, S.bagValue)
                             : WF(L"袋子 %d/%d，價值 $%d。拖到桌面資源回收筒就能丟", S.bagCount, S.capacity, S.bagValue), 3000);
    }
}
static void Game_CancelDrag() { g_drag = DR_NONE; g_pressBtn = -1; }
static bool Game_WantsHand(float lx, float ly) {
    if (g_drag == DR_BAG_DESK || g_drag == DR_BAG_GAME) return true;
    if (HitBtn(lx, ly) >= 0) return true;
    if (g_scene != SC_PLAY || g_ov != OV_NONE) return false;
    if (g_mode == GM_CASUAL && S.hasBag && lx >= BAG_CX - 15 && lx < BAG_CX + 15 && ly >= g_bagTop - 2 && ly < BAG_BOTTOM + 2) return true;
    return HitTrash(lx, ly) >= 0;
}
static void Game_Key(int key) {   // 27 = Esc, 'P' = pause, 數字/Backspace/Enter 用在同步碼
    if (g_ov == OV_DEMOEND) return;
    if (g_ov == OV_SYNC && g_syncEntering) {
        if (key >= '0' && key <= '9') { if (g_syncEntry.size() < 12) g_syncEntry += (char)key; return; }
        if (key == 8) { if (!g_syncEntry.empty()) g_syncEntry.pop_back(); return; }
        if (key == 13) { SyncLink(); return; }
    }
    if (key == 27) {
        if (g_ov != OV_NONE && g_ov != OV_PAUSE) { g_ov = OV_NONE; return; }
        if (g_scene == SC_PLAY && g_mode != GM_CASUAL) { g_ov = g_ov == OV_PAUSE ? OV_NONE : OV_PAUSE; return; }
        if (P_Fullscreen()) { P_ToggleFullscreen(); return; }
        if (g_scene == SC_PLAY || g_scene == SC_RESULT) LeaveRunToTitle();
    }
    if (key == 'P' && g_scene == SC_PLAY && (g_ov == OV_NONE || g_ov == OV_PAUSE)) g_ov = g_ov == OV_PAUSE ? OV_NONE : OV_PAUSE;
}

// ================================================================ 漂流 / 主題
static void LoseToSea(const Trash& t) {
    int w = SprW(TD[t.type].spr, t.lying);
    float cx = t.x + w / 2.f;
    if (g_mode == GM_CASUAL) {
        int p = std::min(S.money, 1); S.money -= p;
        Float(cx, SEA_Y + 2, p ? L"-$1" : L"流走了", 0xff6060, F_SMALL);
    } else { g_score = std::max(0, g_score - 1); Float(cx, SEA_Y + 2, L"-1", 0xff6060, F_SMALL); }
    for (int k = 0; k < 8; k++) g_parts.push_back({ cx, (float)SEA_Y + 3, (float)(rand() % 30 - 15), (float)(-15 - rand() % 25), (k & 1) ? 0xffffffu : 0x7fd6eau, Now(), 500 });
    S.lost++; g_noLossMs = 0; g_noLossSec = 0; g_dirty = true;
    P_Beep(4);
    if (Now() - g_lastLossToast > 6000) { g_lastLossToast = Now(); Toast(L"垃圾流進海裡了！每個扣 $1，快撿！", 2500); }
}
static void DriftTrash(u32 dt) {
    u32 life = DriftMs(), add = dt * (Now() < g_stormUntil ? 2u : 1u);
    for (size_t i = 0; i < g_trash.size();) {
        Trash& t = g_trash[i];
        t.age += add;
        if (t.age >= life) { Trash cp = t; g_trash.erase(g_trash.begin() + i); LoseToSea(cp); continue; }
        t.y = t.y0 - (int)((t.y0 - SEA_Y) * (float)t.age / life);
        i++;
    }
    std::stable_sort(g_trash.begin(), g_trash.end(), [](const Trash& a, const Trash& b) { return TrashKey(a) < TrashKey(b); });
}
static void AutoTheme() {
    if (!S.themeAuto || g_customBg) return;
    time_t now = time(nullptr); struct tm* lt = LocalTm(now);
    int h = lt->tm_hour, d = (h >= 19 || h < 5) ? 2 : (h >= 17 ? 1 : 0);
    while (d > 0 && !(S.themesOwned & (1u << d))) d--;
    if (d != S.theme) { S.theme = d; GenBeach(d); g_dirty = true; }
}

// ================================================================ 更新
static void Game_Init() {
    InitSprites();
    Deserialize(P_LoadFile());
    if (!g_customBg) GenBeach(std::min(2, std::max(0, S.theme)));
    if (S.last <= 0) for (int i = 0; i < 8; i++) SpawnTrash(true);   // 關掉遊戲時沙灘會暫停，不會偷扣錢
    g_t0 = g_loadT0 = g_lastFrame = Now();
    g_nextAuto = Now() + AutoInterval();
    if (S.devId == 0) { S.devId = ((unsigned)time(nullptr) * 2654435761u) ^ ((unsigned)rand() << 8) ^ Now(); if (!S.devId) S.devId = 1; }
    g_nextSync = Now() + 1500;
    g_scene = SC_LOADING;
}
static void Game_Update() {
    u32 now = Now();
    u32 dt = now - g_lastFrame; g_lastFrame = now;
    float fdt = std::min<u32>(dt, 100) / 1000.f;
    SyncTick();
    if (g_scene == SC_LOADING) { if (now - g_loadT0 >= LOAD_MS) FinishLoading(); return; }

    if (now - g_lastThemeCheck > 30000 || g_lastThemeCheck == 0) { g_lastThemeCheck = now; AutoTheme(); }
    g_musicTrack = (g_scene == SC_PLAY || g_scene == SC_RESULT) && g_mode != GM_CASUAL ? 1 : (g_themeIdx == 2 ? 2 : 0);
    if (P_IsDemo() && g_scene == SC_PLAY && g_ov == OV_NONE && g_visible && !g_paused) {
        g_demoPlayMs += std::min<u32>(dt, 1000);
        if (DemoOver()) { g_ov = OV_DEMOEND; SaveNow(); }
    }
    bool frozen = false;
    bool casualSim = g_scene == SC_PLAY && g_mode == GM_CASUAL && g_ov == OV_NONE && g_visible;
    if (casualSim) {
        u32 d = std::min<u32>(dt, 1000);
        g_casualAcc += d;
        while (g_casualAcc >= CASUAL_SPAWN_MS) { g_casualAcc -= CASUAL_SPAWN_MS; SpawnTrash(); }
        DriftTrash(d);
        g_noLossMs += d;
        if ((int)(g_noLossMs / 1000) != g_noLossSec) {
            g_noLossSec = g_noLossMs / 1000;
            if (g_noLossSec > S.bestNoLoss) { S.bestNoLoss = g_noLossSec; if (g_noLossSec == 180) CheckAch(); }
            QuestEvent(Q_SAVE, g_noLossSec);
        }
    }
    if (g_scene == SC_PLAY && g_mode == GM_CASUAL && g_ov == OV_NONE) {
        // 隨機事件
        if (now >= g_nextEvent) {
            int r = rand() % 100, crabW = std::max(10, 30 - S.upLuck * 4);
            if (r < 33) g_gulls.push_back({ (rand() & 1) ? -12.f : (float)LW, 14.f + rand() % 16, 0, now });
            else if (r < 33 + crabW) g_crabs.push_back({ 20.f + rand() % 150, 90.f + rand() % 40, (rand() & 1) ? 1 : -1, now, false });
            else if (r < 72) {
                g_tideUntil = now + 1800; int n = 0;
                for (int k = 0; k < 6; k++) n += SpawnTrash(true) ? 1 : 0;
                Toast(n ? WF(L"漲潮了！海浪沖上 %d 個垃圾", n) : WF(L"漲潮了！沙灘已經滿滿都是垃圾…"));
            } else if (r < 90) { g_goldenUntil = now + 20000; Toast(L"黃金時刻！20 秒內垃圾價值 x2", 3000); P_Beep(1); }
            else { g_stormUntil = now + 20000; Toast(L"暴風雨來了！垃圾漂得兩倍快", 3000); P_Beep(2); }
            for (auto& g : g_gulls) if (g.dir == 0) g.dir = g.x < 0 ? 1 : -1;
            g_nextEvent = now + 35000 + rand() % 55000;
        }
        // 自動夾子
        if (S.upAuto > 0 && now >= g_nextAuto) {
            g_nextAuto = now + AutoInterval();
            if (S.hasBag && S.bagCount < S.capacity && !g_trash.empty()) {
                int i = rand() % g_trash.size(); Trash t = g_trash[i];
                g_trash.erase(g_trash.begin() + i);
                Float(t.x, t.y - 4, L"自動夾子！", 0xa0e8ff);
                Collect(t, true);
            }
        }
    } else if (g_scene == SC_PLAY) {
        frozen = g_paused || g_ov != OV_NONE || !g_visible;
        if (!frozen) {
            g_runT += std::min<u32>(dt, 200);
            g_runSpawnAcc += std::min<u32>(dt, 200);
            u32 iv = g_mode == GM_TA ? 500 : (u32)std::max(320.f, 1600.f - g_runT / 1000.f * 13.f);
            while (g_runSpawnAcc >= iv) { g_runSpawnAcc -= iv; if (g_mode == GM_SURV && (int)g_trash.size() >= BEACH_MAX) break; SpawnTrash(); }
            if (g_runT >= g_nextCrabT) { g_crabs.push_back({ 20.f + rand() % 200, 90.f + rand() % 40, (rand() & 1) ? 1 : -1, now, false }); g_nextCrabT = g_runT + 7000 + rand() % 6000; }
            if (g_runT >= g_nextGullT) { bool l = rand() & 1; g_gulls.push_back({ l ? -12.f : (float)LW, 14.f + rand() % 16, l ? 1 : -1, now }); g_nextGullT = g_runT + 9000 + rand() % 7000; }
            if (g_mode == GM_TA) DriftTrash(std::min<u32>(dt, 200));
            if (g_mode == GM_TA && g_runT >= TA_MS) EndRun(false);
            else if (g_mode == GM_SURV && (int)g_trash.size() >= BEACH_MAX) EndRun(true);
        }
    }
    if (!frozen) {
        for (size_t i = 0; i < g_crabs.size();) {
            Crab& c = g_crabs[i];
            float sp = c.flee ? 45.f : 8.f;
            if (!c.flee && now - c.born > 25000) c.flee = true;
            if (c.flee && c.dir == 0) c.dir = 1;
            c.x += c.dir * sp * fdt;
            if (!c.flee && (c.x < 4 || c.x > (g_mode == GM_CASUAL ? CASUAL_MAX_X - 12 : LW - 16))) c.dir = -c.dir;
            if (c.x < -20 || c.x > LW + 20) { g_crabs.erase(g_crabs.begin() + i); continue; }
            i++;
        }
        for (size_t i = 0; i < g_gulls.size();) {
            Gull& g = g_gulls[i];
            g.x += g.dir * 32.f * fdt;
            if (g.x < -20 || g.x > LW + 20) { g_gulls.erase(g_gulls.begin() + i); continue; }
            i++;
        }
    }
    for (size_t i = 0; i < g_parts.size();) {
        Particle& p = g_parts[i];
        if (now - p.t0 > p.life) { g_parts.erase(g_parts.begin() + i); continue; }
        p.x += p.vx * fdt; p.y += p.vy * fdt; p.vy += 60 * fdt; i++;
    }
    for (size_t i = 0; i < g_floats.size();) { if (now - g_floats[i].t0 > 1300) g_floats.erase(g_floats.begin() + i); else i++; }
}

// ================================================================ 繪製
static void DrawWorld(Canvas& c, float t, int frame, bool waves) {
    memcpy(c.p, g_bg, sizeof(g_bg));
    u32 now = Now();
    if (!g_customBg) {
        DrawCloud(c, fmodf(120 + t * 1.2f, LW + 60) - 30, 11, 1.0f);
        DrawCloud(c, fmodf(10 + t * 0.7f, LW + 60) - 30, 25, 0.7f);
        DrawCloud(c, fmodf(210 + t * 0.9f, LW + 60) - 30, 6, 0.6f);
        for (int i = 0; i < 12; i++) {
            u32 h = (u32)(i * 2654435761u) ^ (u32)((frame / 7) * 40503u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
            int x = h % LW, y = 44 + (h >> 8) % 22;
            u32 sp = THEMES[g_themeIdx].sparkle; if (((frame / 3) + i) % 3 == 0) { PSet(c, x, y, sp); Blend(c, x - 1, y, sp, 0.4f); Blend(c, x + 1, y, sp, 0.4f); }
        }
        if (waves) {
            float tide = now < g_tideUntil ? sinf((g_tideUntil - now) / 1800.f * 3.14159f) * 7 : 0;
            for (int x = 0; x < LW; x++) {
                float w = 1.6f * sinf(t * 1.6f + x * 0.11f) + 0.8f * sinf(t * 0.9f - x * 0.04f);
                int yw = 73 + (int)lroundf(w + tide);
                for (int y = 66; y < yw; y++) Blend(c, x, y, THEMES[g_themeIdx].shallow, 0.8f);
                if (((x + frame / 2) % 9) != 0) PSet(c, x, yw - 1, THEMES[g_themeIdx].foam);
                Blend(c, x, yw, 0x8a6a3a, 0.18f);
                int y2 = 62 + (int)lroundf(1.2f * sinf(t * 1.1f + x * 0.07f + 2));
                if (((x / 3 + frame / 5) % 4) == 0) Blend(c, x, y2, THEMES[g_themeIdx].foam, 0.6f);
            }
        }
    }
}
static void DrawTrashLayer(Canvas& c, int frame) {
    u32 now = Now();
    bool golden = now < g_goldenUntil && g_mode == GM_CASUAL && g_scene == SC_PLAY;
    int i = 0;
    for (auto& t : g_trash) {
        const Spr& s = TD[t.type].spr;
        int w = SprW(s, t.lying), h = SprH(s, t.lying);
        for (int x = 1; x <= w; x++) Blend(c, t.x + x, t.y + h, 0x6b4a1e, 0.35f);
        bool warn = g_scene == SC_PLAY && g_mode != GM_SURV && t.age + 15000 > DriftMs() && ((Now() / 220) & 1);
        DrawSpr(c, s, t.x, t.y, t.lying, t.flip, 1, warn ? 0xff2020 : 0xffd23a, warn ? 0.5f : (golden ? 0.3f : 0));
        if ((TD[t.type].rare || golden) && ((frame / 4 + i * 3) % 9) == 0) {
            int sx = t.x + (i * 7) % std::max(1, w), sy = t.y + (i * 5) % std::max(1, h);
            PSet(c, sx, sy - 1, 0xffffff); PSet(c, sx - 1, sy, 0xffffff); PSet(c, sx + 1, sy, 0xffffff); PSet(c, sx, sy + 1, 0xffffff);
        }
        i++;
    }
    for (auto& cr : g_crabs) {
        for (int x = 1; x < 11; x++) Blend(c, (int)cr.x + x, (int)cr.y + 7, 0x6b4a1e, 0.3f);
        DrawSpr(c, SP_CRAB[(frame / (cr.flee ? 2 : 5)) & 1], (int)cr.x, (int)cr.y);
    }
}
static void DrawFX(Canvas& c) {
    u32 now = Now();
    for (auto& p : g_parts) {
        float a = 1.f - (float)(now - p.t0) / p.life;
        if (a > 0.6f) PSet(c, (int)p.x, (int)p.y, p.col); else Blend(c, (int)p.x, (int)p.y, p.col, a / 0.6f);
    }
    for (auto& g : g_gulls) DrawSpr(c, SP_GULL[(now / 180) & 1], (int)g.x, (int)(g.y + sinf(now / 300.f + g.born) * 2), false, g.dir < 0);
    for (auto& f : g_floats) {
        float u = (now - f.t0) / 1300.f;
        float y = f.y - u * 14;
        float w = MeasureW(f.font, f.s) + 4;
        Txt(f.x - w / 2, y - 6, f.x + w / 2, y + 6, f.s, f.col, f.font);
    }
}
static void TopBar(Canvas& c, bool shopBtn) {
    Panel(c, 0, 0, LW, 14, 0.55f);
    DrawSpr(c, SP_COIN, 3, 3);
    std::wstring m = WF(L"$ %d", S.money);
    int mw = TW(F_HUD, m);
    Txt(13, 0, 13 + mw + 2, 14, m, 0xffe25a, F_HUD, 1);
    int lx = 13 + mw + 8;
    std::wstring lv = WF(L"Lv.%d", S.level);
    int lw = TW(F_SMALL, lv);
    Txt((float)lx, 0, (float)lx + lw + 2, 14, lv, 0xa0e8ff, F_SMALL, 1);
    int bx = lx + lw + 4, bw = 34;
    FillR(c, bx, 5, bx + bw, 9, 0x0b1220);
    int fillw = (int)(bw * (float)S.xp / XpNeed(S.level));
    FillR(c, bx, 5, bx + fillw, 9, 0x4fc3f7);
    for (int x = bx; x < bx + fillw; x++) PSet(c, x, 5, 0xa0e8ff);
    Frame(c, bx - 1, 4, bx + bw + 1, 10, 0x0e1620);
    if (P_IsDemo()) {
        u32 left = DEMO_MS > g_demoPlayMs ? DEMO_MS - g_demoPlayMs : 0;
        int sec = (int)((left / 1000) % 60);
        std::wstring dm = WF(L"試玩 %d:", (int)(left / 60000)) + (sec < 10 ? L"0" : L"") + WF(L"%d", sec);
        int dw = TW(F_SMALL, dm) + 8, dx = bx + bw + 6;
        FillR(c, dx, 2, dx + dw, 12, left < 60000 && ((Now() / 300) & 1) ? 0xb03a3a : 0x7a5cd6);
        Frame(c, dx, 2, dx + dw, 12, 0x0e1620);
        Txt((float)dx, 2, (float)dx + dw, 12, dm, 0xffffff, F_SMALL);
    }
    int r = LW - 2;
    if (P_CanExit()) { UIIconButton(c, r - 14, 1, r, 13, 3, B_CLOSEAPP, 0xb03a3a); r -= 16; }
    if (!P_IsMobile() && !P_Fullscreen()) { UIIconButton(c, r - 14, 1, r, 13, 4, B_MINI, 0x45526a); r -= 16; }
    UIIconButton(c, r - 14, 1, r, 13, 0, B_MENU, 0x45526a); r -= 16;
    if (!P_IsMobile() || P_IsWeb()) { UIIconButton(c, r - 14, 1, r, 13, P_Fullscreen() && !P_IsWeb() ? 2 : 1, B_FULL, 0x45526a); r -= 16; }
    if (g_scene == SC_PLAY) { UIIconButton(c, r - 14, 1, r, 13, 5, B_PAUSE, 0x3a7bd5); r -= 16; }
    if (shopBtn) { int w = TW(F_SMALL, L"商店") + 10; UIButton(c, r - w, 1, r, 13, L"商店", B_SHOP, 0xe08a1e); r -= w + 2; }
}
static void BottomMsg(Canvas& c, const std::wstring& msg, u32 col, int cx) {
    int tw = TW(F_SMALL, msg) + 10;
    int l = std::max(2, cx - tw / 2), r = std::min(LW - 2, l + tw);
    Panel(c, l, LH - 15, r, LH - 3);
    Txt((float)l, (float)LH - 15, (float)r, (float)LH - 3, msg, col, F_SMALL);
}
static void Tooltip(Canvas& c) {
    if (g_scene != SC_PLAY || g_ov != OV_NONE || g_drag != DR_NONE) return;
    int i = HitTrash(g_mx, g_my);
    if (i < 0) return;
    const TrashDef& d = TD[g_trash[i].type];
    bool golden = Now() < g_goldenUntil && g_mode == GM_CASUAL;
    std::wstring s = std::wstring(d.name) + WF(L"  $%d", d.value * (golden ? 2 : 1));
    int w = TW(F_SMALL, s) + 8;
    int x = std::min((int)g_mx + 6, LW - w - 2), y = std::max(16, (int)g_my - 14);
    Panel(c, x, y, x + w, y + 11, 0.75f);
    Txt((float)x, (float)y, (float)x + w, (float)y + 11, s, d.rare ? 0xffe25a : 0xffffff, F_SMALL);
}

static void RenderLoading(Canvas& c, u32 now) {
    float e = std::min(1.f, (now - g_loadT0) / (float)LOAD_MS);
    float p = e < 0.85f ? e / 0.85f : 1.f; p = 1 - (1 - p) * (1 - p);
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) {
        float t = y / (float)LH, q = floorf(t * 8 + BAYER[(x & 1) + (y & 1) * 2]) / 8.f;
        c.p[y * LW + x] = Mix(0x0d1b2a, 0x1f4e79, q);
    }
    for (int i = 0; i < 40; i++) {
        int x = (i * 73) % LW, y = (i * 37) % 60;
        if (((now / 250) + i) % 5) PSet(c, x, y, 0xcfe8ff);
    }
    float t = now / 1000.f;
    for (int x = 0; x < LW; x++) {
        int y0 = 122 + (int)lroundf(2 * sinf(t * 2 + x * 0.08f));
        for (int y = y0; y < LH; y++) PSet(c, x, y, y == y0 ? 0xbfeaf7 : Mix(0x2d78c4, 0x0d3b66, (y - y0) / 20.f));
    }
    // 瓶子裝水動畫
    const Spr& s = TD[0].spr;
    int k = 4, bx = LW / 2 - s.w * k / 2, by = 46;
    int level = (int)((1 - p) * s.h * k);
    for (int y = 0; y < s.h * k; y++) for (int x = 0; x < s.w * k; x++) {
        u32 v = SprPx(s, false, false, x / k, y / k);
        if (!v) continue;
        v &= 0xFFFFFF;
        if (y < level) { u32 gr = ((v >> 16 & 255) + (v >> 8 & 255) + (v & 255)) / 3; v = Mix(v, gr * 0x010101, 0.7f); v = Mix(v, 0x0d1b2a, 0.35f); }
        else if (v == 0xbfeaf7 || v == 0xffffff) v = (y - level < 2) ? 0xe6fbff : 0x4fb3e8;
        PSet(c, bx + x, by + y, v);
    }
    int px0 = 64, px1 = 192, py = 108;
    FillR(c, px0, py, px1, py + 6, 0x0b1220);
    int fw = (int)((px1 - px0) * p);
    for (int x = px0; x < px0 + fw; x++) for (int y = py; y < py + 6; y++)
        PSet(c, x, y, (((x - (int)(t * 20)) / 3 + y) % 4 < 2) ? 0x4fc3f7 : 0x2a9fd6);
    Frame(c, px0 - 1, py - 1, px1 + 1, py + 7, 0xffd23a);
    Txt(0, 10, LW, 32, L"海灘撿瓶子", 0xffe25a, F_HUGE);
    Txt(0, 31, LW, 42, L"BEACH CLEANUP", 0xa0e8ff, F_SMALL);
    const wchar_t* steps[] = { L"鋪沙灘中", L"倒海水中", L"撒垃圾中", L"叫醒螃蟹中", L"準備好了！" };
    int si = std::min(4, (int)(p * 5));
    std::wstring dots(1 + (now / 300) % 3, L'.');
    Txt(0, 115, LW, 125, WF(L"%d%%  ", (int)(p * 100)) + steps[si] + (si < 4 ? dots : L""), 0xffffff, F_SMALL);
    const wchar_t* tips[] = { L"小提示：垃圾 2 分鐘沒撿會流進海裡扣錢！", L"小提示：海鷗飛過時點牠，會送你錢", L"小提示：袋子不用裝滿也能丟，但滿袋多 20%", P_IsMobile() ? L"小提示：每天都有 3 個每日任務" : L"小提示：F11 全螢幕，Ctrl+滾輪 縮放" };
    Txt(0, 130, LW, 141, tips[(now / 1300) % 4], 0xcfe8ff, F_SMALL);
}

static void ModeCard(Canvas& c, int x0, int y0, int x1, int y1, int id, const wchar_t* name, const wchar_t* d1, const wchar_t* d2,
                     const std::wstring& best, u32 accent, int icon) {
    bool hov = Hover(x0, y0, x1, y1);
    bool prs = hov && g_pressBtn == id;
    int d = prs ? 1 : 0;
    FillR(c, x0, y0 + d, x1, y1 + d, hov ? Mix(0x1c2541, accent, 0.25f) : 0x1c2541);
    Frame(c, x0, y0 + d, x1, y1 + d, 0x0b0f1c);
    Frame(c, x0 + 1, y0 + 1 + d, x1 - 1, y1 - 1 + d, hov ? 0xffe14d : accent);
    FillR(c, x0 + 2, y0 + 2 + d, x1 - 2, y0 + 5 + d, accent);
    int cx = (x0 + x1) / 2;
    if (icon == 0) DrawSpr(c, TD[0].spr, cx - 6, y0 + 8 + d, false, false, 2);
    else if (icon == 1) { // 時鐘
        Disc(c, cx, y0 + 21 + d, 9, 0xffffff); Disc(c, cx, y0 + 21 + d, 7.5f, 0xfff4dc);
        for (int k = 0; k < 6; k++) PSet(c, cx, y0 + 21 + d - k, 0x222222);
        for (int k = 0; k < 4; k++) PSet(c, cx + k, y0 + 21 + d, 0xd62828);
    } else DrawSpr(c, TD[T_TIRE].spr, cx - 10, y0 + 11 + d, false, false, 2);
    Txt((float)x0, (float)y0 + 33 + d, (float)x1, (float)y0 + 45 + d, name, 0xffffff, F_HUD);
    Txt((float)x0, (float)y0 + 45 + d, (float)x1, (float)y0 + 53 + d, d1, 0xcfe8ff, F_SMALL);
    Txt((float)x0, (float)y0 + 53 + d, (float)x1, (float)y0 + 61 + d, d2, 0xcfe8ff, F_SMALL);
    Txt((float)x0, (float)y0 + 62 + d, (float)x1, (float)y0 + 71 + d, best, 0xffe25a, F_SMALL);
    g_btns.push_back({ x0, y0, x1, y1, id });
}
static void RenderTitle(Canvas& c, float t, int frame) {
    DrawWorld(c, t, frame, true);
    DrawTrashLayer(c, frame);
    BlendR(c, 0, 0, LW, LH, 0x07101c, 0.45f);
    TopBar(c, true);
    Txt(0, 15, LW, 36, L"海灘撿瓶子", 0xffe25a, F_HUGE);
    Txt(0, 34, LW, 44, P_IsDemo() ? L"網頁試玩版：每次 10 分鐘，完整版請到官網下載" : L"把沙灘撿乾淨，順便賺點零用錢！", P_IsDemo() ? 0xffe25a : 0xffffff, F_SMALL);
    int cw = 74, gap = 7, x = (LW - cw * 3 - gap * 2) / 2, y0 = 47, y1 = 120;
    ModeCard(c, x, y0, x + cw, y1, B_M_CASUAL, L"休閒模式", L"裝袋換錢", L"別讓垃圾漂回海", WF(L"沙灘上 %d 個", (int)g_trash.size()), 0x2e9e4f, 0);
    x += cw + gap;
    ModeCard(c, x, y0, x + cw, y1, B_M_TA, L"限時挑戰", L"60 秒狂撿", L"連擊越高分越多", WF(L"最高 %d 分", S.bestTA), 0xe08a1e, 1);
    x += cw + gap;
    ModeCard(c, x, y0, x + cw, y1, B_M_SURV, L"生存模式", L"垃圾越來越快", L"滿 50 個就輸", P_IsDemo() ? std::wstring(L"完整版限定") : WF(L"最久 %d 秒", S.bestSurvSec), P_IsDemo() ? 0x6f7b88 : 0xd64545, 2);
    int bw = 44, bx = (LW - bw * 5 - 16) / 2;
    EnsureQuests();
    int qleft = 3 - (int)(((S.qDone >> 0) & 1) + ((S.qDone >> 1) & 1) + ((S.qDone >> 2) & 1));
    UIButton(c, bx, 125, bx + bw, 139, L"商店", B_SHOP, 0xe08a1e); bx += bw + 4;
    UIButton(c, bx, 125, bx + bw, 139, qleft ? WF(L"任務 %d", qleft) : std::wstring(L"任務"), B_QUESTS, 0x2e9e4f); bx += bw + 4;
    UIButton(c, bx, 125, bx + bw, 139, WF(L"圖鑑 %d/%d", BookCount(), NT), B_BOOK, 0x1e9aa8); bx += bw + 4;
    UIButton(c, bx, 125, bx + bw, 139, L"成就", B_STATS, 0x7a5cd6); bx += bw + 4;
    UIButton(c, bx, 125, bx + bw, 139, L"說明", B_HELP, 0x3a7bd5);
}
static void RenderPlay(Canvas& c, float t, int frame) {
    u32 now = Now();
    DrawWorld(c, t, frame, true);
    bool storm = now < g_stormUntil && g_mode == GM_CASUAL;
    if (storm) BlendR(c, 0, 0, LW, LH, 0x1a2438, 0.3f);
    DrawTrashLayer(c, frame);
    if (storm) for (int i = 0; i < 80; i++) {
        int x = (i * 37 + frame * 2) % (LW + 30) - 15, y = (i * 53 + frame * 7) % LH;
        for (int k = 0; k < 4; k++) Blend(c, x - k, y + k * 2, 0xbfd8ff, 0.55f);
    }
    std::wstring msg; u32 msgCol = 0xffffff;
    if (g_mode == GM_CASUAL) {
        bool fs = P_Fullscreen();
        if (fs) DrawBin(c, BIN_X0, BIN_X1, BIN_BOTTOM, g_drag == DR_BAG_GAME && OverGameBin(g_mx, g_my));
        bool full = S.hasBag && S.bagCount >= S.capacity;
        if (S.hasBag && g_drag != DR_BAG_DESK && g_drag != DR_BAG_GAME) {
            float fill = (float)S.bagCount / S.capacity;
            int wob = 0;
            if (full) { u32 ph = (now / 100) % 25; if (ph < 4) wob = (ph & 1) ? 1 : -1; }
            if (now - g_bagShakeT < 160) wob = ((now / 40) & 1) ? 1 : -1;
            for (int x = BAG_CX - 12; x <= BAG_CX + 12; x++) Blend(c, x, BAG_BOTTOM, 0x6b4a1e, 0.35f);
            DrawBag(c, BAG_CX, BAG_BOTTOM, fill, full, false, wob, &g_bagTop);
        } else if (!S.hasBag) {
            int x0 = BAG_CX - 13, x1 = BAG_CX + 13, y0 = BAG_BOTTOM - 26, y1 = BAG_BOTTOM;
            for (int x = x0; x < x1; x++) if (((x + frame / 4) / 2) % 2 == 0) { Blend(c, x, y0, 0xffffff, 0.8f); Blend(c, x, y1 - 1, 0xffffff, 0.8f); }
            for (int y = y0; y < y1; y++) if (((y + frame / 4) / 2) % 2 == 0) { Blend(c, x0, y, 0xffffff, 0.8f); Blend(c, x1 - 1, y, 0xffffff, 0.8f); }
            g_bagTop = y0;
        }
        for (size_t i = 0; i < g_flies.size();) {
            Fly& f = g_flies[i];
            float u = (now - f.t0) / 350.f;
            if (u >= 1.f) { g_flies.erase(g_flies.begin() + i); g_bagShakeT = now; continue; }
            float e = u * u * (3 - 2 * u), tx = BAG_CX, ty = (float)g_bagTop + 3;
            float x = f.sx + (tx - f.sx) * e, y = f.sy + (ty - f.sy) * e - sinf(u * 3.14159f) * 24;
            const Spr& s = TD[f.type].spr;
            DrawSpr(c, s, (int)(x - SprW(s, f.lying) / 2.f), (int)(y - SprH(s, f.lying) / 2.f), f.lying, f.flip);
            i++;
        }
        DrawFX(c);
        if (g_drag == DR_BAG_GAME) DrawBag(c, (int)g_dragX, (int)g_dragY + 12, (float)S.bagCount / S.capacity, true, OverGameBin(g_mx, g_my), 0);
        TopBar(c, true);
        // 沙灘數量
        std::wstring bc = WF(L"沙灘 %d/%d", (int)g_trash.size(), BEACH_MAX);
        int bw = TW(F_SMALL, bc) + 8;
        Panel(c, 2, 16, 2 + bw, 26);
        Txt(2, 16, 2.f + bw, 26, bc, (int)g_trash.size() >= BEACH_MAX ? 0xff8080 : 0xffffff, F_SMALL);
        int by = 16;
        auto banner = [&](const std::wstring& gs, u32 c1, u32 c2) {
            int gw = TW(F_SMALL, gs) + 10, gx = (LW - gw) / 2;
            FillR(c, gx, by, gx + gw, by + 11, ((now / 250) & 1) ? c1 : c2);
            Frame(c, gx, by, gx + gw, by + 11, 0x0e1620);
            Txt((float)gx, (float)by, (float)gx + gw, (float)by + 11, gs, 0xffffff, F_SMALL);
            by += 12;
        };
        if (now < g_goldenUntil) banner(WF(L"黃金時刻 x2　%d 秒", (int)((g_goldenUntil - now) / 1000) + 1), 0xb8860b, 0xd4a017);
        if (now < g_stormUntil) banner(WF(L"暴風雨 漂流 x2　%d 秒", (int)((g_stormUntil - now) / 1000) + 1), 0x34507a, 0x4a6a9a);
        if (g_combo >= 3 && now - g_lastPickT < 1300) {
            Txt(0, (float)by + 1, LW, (float)by + 14, WF(L"%d 連擊！", g_combo), ((now / 120) & 1) ? 0xffe25a : 0xff9a1f, F_BIG);
        }
        // 袋子資訊
        std::wstring cnt = S.hasBag ? WF(L"%d/%d  $%d", S.bagCount, S.capacity, S.bagValue) : std::wstring(P_IsMobile() ? L"沒有袋子" : L"Alt+T+C 取袋");
        if (g_drag != DR_BAG_DESK && g_drag != DR_BAG_GAME) {
            int cw = TW(F_SMALL, cnt) + 6, cl = std::min(BAG_CX - cw / 2, LW - 2 - cw), ct = g_bagTop - 12;
            Panel(c, cl, ct, cl + cw, ct + 10);
            u32 cc = full ? (((now / 300) & 1) ? 0xff5a5a : 0xffe25a) : (S.hasBag ? 0xffffff : 0xb4e6ff);
            Txt((float)cl, (float)ct, (float)cl + cw, (float)ct + 10, cnt, cc, F_SMALL);
        }
        if (!S.hasBag && P_IsMobile()) UIButton(c, BAG_CX - 17, BAG_BOTTOM - 20, BAG_CX + 17, BAG_BOTTOM - 5, L"拿袋子", B_GETBAG, 0x2e9e4f);
        if (now < g_toastUntil) msg = g_toast;
        else if (full) { msg = fs ? L"裝滿了！把袋子拖進綠色回收桶" : L"裝滿了！把袋子拖到桌面的資源回收筒"; msgCol = ((now / 400) & 1) ? 0xffe25a : 0xffffff; }
        if (!msg.empty()) BottomMsg(c, msg, msgCol, 100);
    } else {
        DrawFX(c);
        Panel(c, 0, 0, LW, 15, 0.55f);
        std::wstring sc = WF(L"分數 %d", g_score);
        Txt(4, 0, 100, 15, sc, 0xffe25a, F_HUD, 1);
        std::wstring mid;
        u32 midCol = 0xffffff;
        if (g_mode == GM_TA) {
            int left = (int)((TA_MS - std::min(g_runT, TA_MS) + 999) / 1000);
            mid = WF(L"%d 秒", left); if (left <= 10) midCol = ((now / 250) & 1) ? 0xff5a5a : 0xffffff;
        } else mid = WF(L"%d 秒", (int)(g_runT / 1000));
        Txt(0, -1, LW, 16, mid, midCol, F_BIG);
        int r = LW - 2;
        if (P_CanExit()) { UIIconButton(c, r - 14, 1, r, 14, 3, B_CLOSEAPP, 0xb03a3a); r -= 16; }
        if (!P_IsMobile() || P_IsWeb()) { UIIconButton(c, r - 14, 1, r, 14, P_Fullscreen() && !P_IsWeb() ? 2 : 1, B_FULL, 0x45526a); r -= 16; }
        int pw = TW(F_SMALL, L"暫停") + 10;
        UIButton(c, r - pw, 1, r, 14, L"暫停", B_PAUSE, 0x3a7bd5);
        if (g_mode == GM_SURV) {   // 危險條
            int n = (int)g_trash.size(); float f = n / (float)BEACH_MAX;
            FillR(c, 60, 17, 196, 22, 0x0b1220);
            u32 col = f < 0.6f ? 0x4fc46d : (f < 0.85f ? 0xffb020 : (((now / 200) & 1) ? 0xff3030 : 0xff8080));
            FillR(c, 60, 17, 60 + (int)(136 * f), 22, col);
            Frame(c, 59, 16, 197, 23, 0x0e1620);
            Txt(0, 22, LW, 31, WF(L"沙灘垃圾 %d/50", n), 0xffffff, F_SMALL);
        }
        if (g_combo >= 3 && now - g_lastPickT < 1300) Txt(0, 30, LW, 43, WF(L"%d 連擊！ x%.1f", g_combo, 1.f + g_combo / 10.f), 0xffe25a, F_HUD);
        if (now < g_toastUntil) BottomMsg(c, g_toast, 0xffffff, LW / 2);
    }
    Tooltip(c);
}
static void RenderResult(Canvas& c, float t, int frame) {
    DrawWorld(c, t, frame, true);
    DrawTrashLayer(c, frame);
    BlendR(c, 0, 0, LW, LH, 0x07101c, 0.5f);
    int x0 = 58, x1 = 198, y0 = 20, y1 = 126;
    WoodPanel(c, x0, y0, x1, y1);
    std::wstring title = g_mode == GM_TA ? L"時間到！" : L"沙灘被淹沒了！";
    Txt((float)x0, (float)y0 + 5, (float)x1, (float)y0 + 22, title, 0xffe25a, F_BIG);
    std::vector<std::wstring> lines;
    if (g_mode == GM_TA) { lines.push_back(WF(L"分數：%d", g_score)); lines.push_back(WF(L"撿了 %d 個", g_runPicked)); lines.push_back(WF(L"最高紀錄：%d", S.bestTA)); }
    else { lines.push_back(WF(L"撐了 %d 秒", (int)(g_runT / 1000))); lines.push_back(WF(L"撿了 %d 個", g_runPicked)); lines.push_back(WF(L"最久紀錄：%d 秒", S.bestSurvSec)); }
    int y = y0 + 26;
    for (auto& l : lines) { Txt((float)x0, (float)y, (float)x1, (float)y + 11, l, 0xffffff, F_HUD); y += 12; }
    if (g_newBest) Txt((float)x0, (float)y, (float)x1, (float)y + 10, L"★ 新紀錄！", ((Now() / 300) & 1) ? 0xffe25a : 0xff9a1f, F_SMALL);
    DrawSpr(c, SP_COIN, x0 + 40, y + 12);
    Txt((float)x0 + 50, (float)y + 10, (float)x1 - 20, (float)y + 22, WF(L"獎勵 +$%d", g_runReward), 0xffe25a, F_HUD, 1);
    int bw = 58;
    UIButton(c, x0 + 8, y1 - 19, x0 + 8 + bw, y1 - 6, L"再玩一次", B_AGAIN, 0x2e9e4f);
    UIButton(c, x1 - 8 - bw, y1 - 19, x1 - 8, y1 - 6, L"回首頁", B_TITLE, 0x3a7bd5);
}
static void OverlayFrame(Canvas& c, int x0, int y0, int x1, int y1, const std::wstring& title) {
    g_btns.clear(); g_texts.clear();   // 視窗打開時只顯示、只能按裡面的東西
    BlendR(c, 0, 0, LW, LH, 0x05080f, 0.55f);
    WoodPanel(c, x0, y0, x1, y1);
    Txt((float)x0, (float)y0 + 3, (float)x1, (float)y0 + 17, title, 0xffe25a, F_BIG);
    UIIconButton(c, x1 - 17, y0 + 4, x1 - 5, y0 + 16, 3, B_CLOSE, 0xb03a3a);
}
static void RenderShop(Canvas& c) {
    int x0 = 14, x1 = LW - 14, y0 = 3, y1 = LH - 3;
    OverlayFrame(c, x0, y0, x1, y1, L"商店");
    DrawSpr(c, SP_COIN, x0 + 8, y0 + 7);
    Txt((float)x0 + 18, (float)y0 + 3, (float)x0 + 80, (float)y0 + 17, WF(L"$ %d", S.money), 0xffe25a, F_HUD, 1);
    int y = y0 + 20;
    for (int i = 0; i < NSHOP; i++) {
        int rh = 19;
        FillR(c, x0 + 5, y, x1 - 5, y + rh - 2, (i & 1) ? 0x232d4d : 0x283458);
        Frame(c, x0 + 5, y, x1 - 5, y + rh - 2, 0x0b0f1c);
        // 小圖示
        int ix = x0 + 9, iy = y + 1;
        if (i == 0) DrawBag(c, ix + 7, iy + 16, 0.15f, false, false, 0);
        else if (i == 1) { FillR(c, ix + 6, iy + 1, ix + 8, iy + 13, 0x9aa4ad); FillR(c, ix + 3, iy + 12, ix + 11, iy + 14, 0x9aa4ad); PSet(c, ix + 3, iy + 15, 0x9aa4ad); PSet(c, ix + 10, iy + 15, 0x9aa4ad); }
        else if (i == 2) DrawSpr(c, SP_COIN, ix + 3, iy + 4);
        else if (i == 3) DrawSpr(c, SP_STAR, ix + 4, iy + 5, false, false, 1);
        else if (i == 4) { for (int k = 0; k < 11; k++) PSet(c, ix + 2 + k, iy + 2 + k, 0x8b5a2b); FillR(c, ix + 9, iy + 11, ix + 15, iy + 16, 0xf2c230); }
        else { for (int a = 0; a < 15; a++) for (int b = 0; b < 15; b++) if (((a % 4 == 0) || (b % 4 == 0))) PSet(c, ix + a, iy + 1 + b, 0x2e8b7a); FillR(c, ix + 12, iy + 1, ix + 15, iy + 4, 0xff7a1a); }
        int lv = ShopLv(i);
        std::wstring nm = std::wstring(SHOP[i].name) + (SHOP[i].maxLv < 999 ? WF(L"  Lv.%d/%d", lv, SHOP[i].maxLv) : WF(L"  已買 %d 次", lv));
        Txt((float)x0 + 27, (float)y + 1, (float)x1 - 60, (float)y + 10, nm, 0xffffff, F_SMALL, 1);
        Txt((float)x0 + 27, (float)y + 9, (float)x1 - 60, (float)y + 18, ShopDesc(i), 0xb8c8e8, F_SMALL, 1);
        bool maxed = lv >= SHOP[i].maxLv;
        int p = ShopPrice(i);
        if (ShopLocked(i)) UIButton(c, x1 - 55, y + 2, x1 - 9, y + 15, L"完整版", B_BUY0 + i, 0x7a5cd6, true);
        else UIButton(c, x1 - 55, y + 2, x1 - 9, y + 15, maxed ? std::wstring(L"已滿級") : WF(L"$%d", p), B_BUY0 + i, 0x2e9e4f, !maxed && S.money >= p);
        y += rh;
    }
}
static void RenderStats(Canvas& c) {
    int x0 = 10, x1 = LW - 10, y0 = 6, y1 = LH - 6;
    OverlayFrame(c, x0, y0, x1, y1, L"成就／統計");
    std::vector<std::wstring> st = {
        WF(L"等級 Lv.%d（%d/%d）", S.level, S.xp, XpNeed(S.level)), WF(L"累計撿垃圾：%d", S.picked), WF(L"丟掉袋數：%d", S.discards),
        WF(L"累計收入：$%d", S.earned), WF(L"漂流瓶：%d", S.msgBottles), WF(L"最高連擊：%d", S.bestCombo),
        WF(L"海鷗禮物：%d", S.gulls), WF(L"限時最高：%d 分", S.bestTA), WF(L"生存最久：%d 秒", S.bestSurvSec),
        WF(L"連續登入：%d 天", S.streak), WF(L"流進海裡：%d 個", S.lost), WF(L"最久零流失：%d 秒", S.bestNoLoss) };
    int y = y0 + 19;
    for (auto& s : st) { Txt((float)x0 + 8, (float)y, (float)x0 + 100, (float)y + 9, s, 0xffffff, F_SMALL, 1); y += 9; }
    int ax = x0 + 104;
    FillR(c, ax - 3, y0 + 20, ax - 2, y1 - 6, 0x3a4a72);
    y = y0 + 17;
    for (int i = 0; i < NACH; i++) {
        bool got = S.ach & (1u << i);
        DrawSpr(c, SP_STAR, ax, y + 1, false, false, 1, 0x555c6a, got ? 0.f : 0.85f);
        Txt((float)ax + 7, (float)y, (float)x1 - 6, (float)y + 9,
            std::wstring(ACH[i].name) + L"：" + ACH[i].desc + WF(L"（$%d）", ACH[i].reward), got ? 0xffe25a : 0x8a96b0, F_SMALL, 1);
        y += 8;
    }
}
static void RenderHelp(Canvas& c) {
    int x0 = 10, x1 = LW - 10, y0 = 6, y1 = LH - 6;
    OverlayFrame(c, x0, y0, x1, y1, L"玩法說明");
    const wchar_t* LM[] = {
        L"・每 3 秒沖上一個垃圾（最多 50 個），慢慢漂向海；2 分鐘沒撿就流進海扣 $1",
        L"・點右下角「拿袋子」（永遠只有一個），點垃圾裝進袋子",
        L"・把袋子拖到綠色回收桶丟掉換錢，不用裝滿也能丟",
        L"・裝滿再丟多 20%；連擊、漂流瓶、黃金時刻都有獎勵",
        L"・海鷗飛過點牠有禮物；螃蟹不是垃圾，點到會扣錢",
        L"・每日任務：每天 3 個，完成自動領錢",
        L"・圖鑑：收集 12 種垃圾；設定裡可以換沙灘主題",
        L"・商店：擴充袋子、自動夾子、價值、幸運星、大掃把、攔截網",
        L"・返回鍵：關閉視窗／暫停；在首頁按返回鍵離開",
        L"・電腦版（exe）和手機版功能一樣",
    };
    const wchar_t* L_[] = {
        L"・每 3 秒沖上一個垃圾（最多 50 個），慢慢漂向海；2 分鐘沒撿就流進海扣 $1",
        L"・Alt+T+C 拿垃圾袋（永遠只有一個），點垃圾裝進袋子",
        L"・袋子拖到桌面「資源回收筒」丟掉換錢，不用裝滿也能丟",
        L"・全螢幕時改用遊戲裡的綠色回收桶；裝滿再丟多 20%",
        L"・連擊、漂流瓶、黃金時刻、海鷗有獎勵；暴風雨時漂得更快",
        L"・螃蟹不是垃圾！點到會扣錢",
        L"・商店：擴充袋子、自動夾子、價值、幸運星、大掃把、攔截網",
        L"・Alt+S+P 隱身　Alt+S+T 恢復",
        L"・F11 全螢幕　Ctrl+滾輪 縮放　Esc 返回／暫停",
        L"・每日任務、圖鑑、沙灘主題（設定裡），右鍵開選單",
    };
    int y = y0 + 21;
    for (auto s : (P_IsMobile() ? LM : L_)) { Txt((float)x0 + 8, (float)y, (float)x1 - 6, (float)y + 11, s, 0xffffff, F_SMALL, 1); y += 11; }
}
static void RenderPause(Canvas& c) {
    int x0 = 78, x1 = 178, y0 = 40, y1 = 104;
    OverlayFrame(c, x0, y0, x1, y1, L"暫停");
    UIButton(c, x0 + 12, y0 + 22, x1 - 12, y0 + 36, L"繼續", B_RESUME, 0x2e9e4f, true, F_HUD);
    UIButton(c, x0 + 12, y0 + 40, x1 - 12, y0 + 54, g_mode == GM_CASUAL ? L"回首頁" : L"放棄回首頁", B_QUITRUN, 0xb03a3a, true, F_HUD);
}

static void RenderQuests(Canvas& c) {
    int x0 = 30, x1 = LW - 30, y0 = 14, y1 = LH - 12;
    OverlayFrame(c, x0, y0, x1, y1, L"每日任務");
    EnsureQuests();
    int y = y0 + 22;
    for (int i = 0; i < 3; i++) {
        int q = S.qType[i]; bool done = S.qDone & (1u << i);
        FillR(c, x0 + 6, y, x1 - 6, y + 26, done ? 0x1f4a33 : 0x283458);
        Frame(c, x0 + 6, y, x1 - 6, y + 26, 0x0b0f1c);
        Txt((float)x0 + 11, (float)y + 2, (float)x1 - 60, (float)y + 12, QText(q), done ? 0x9fffb0 : 0xffffff, F_HUD, 1);
        int bx0 = x0 + 11, bx1 = x1 - 66, by = y + 16;
        FillR(c, bx0, by, bx1, by + 5, 0x0b1220);
        int fw = (int)((bx1 - bx0) * std::min(1.f, S.qProg[i] / (float)QD[q].target));
        FillR(c, bx0, by, bx0 + fw, by + 5, done ? 0x4fc46d : 0x4fc3f7);
        Frame(c, bx0 - 1, by - 1, bx1 + 1, by + 6, 0x0e1620);
        Txt((float)bx1 + 2, (float)by - 3, (float)bx1 + 30, (float)by + 8, WF(L"%d/%d", S.qProg[i], QD[q].target), 0xcfe8ff, F_SMALL, 1);
        DrawSpr(c, SP_COIN, x1 - 34, y + 9);
        Txt((float)x1 - 25, (float)y, (float)x1 - 8, (float)y + 26, done ? std::wstring(L"完成") : WF(L"%d", QD[q].reward), done ? 0x9fffb0 : 0xffe25a, F_SMALL, 1);
        y += 29;
    }
    Txt((float)x0, (float)y1 - 16, (float)x1, (float)y1 - 5, WF(L"每天 0 點換新任務　連續登入 %d 天", S.streak), 0xb8c8e8, F_SMALL);
}
static void RenderBook(Canvas& c) {
    int x0 = 8, x1 = LW - 8, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, WF(L"垃圾圖鑑 %d/%d", BookCount(), NT));
    int cw = 38, ch = 56, gx = (LW - cw * 6) / 2, gy = y0 + 20;
    for (int i = 0; i < NT; i++) {
        int cx0 = gx + (i % 6) * cw, cy0 = gy + (i / 6) * ch;
        bool got = S.found[i] > 0;
        FillR(c, cx0 + 1, cy0, cx0 + cw - 1, cy0 + ch - 2, TD[i].rare ? 0x3a2f1a : 0x283458);
        Frame(c, cx0 + 1, cy0, cx0 + cw - 1, cy0 + ch - 2, TD[i].rare ? 0xb8860b : 0x0b0f1c);
        const Spr& s = TD[i].spr;
        int k = (s.w <= 9 && s.h <= 14) ? 2 : 1;
        if (s.h * k > 30) k = 1;
        int sx = cx0 + cw / 2 - s.w * k / 2, sy = cy0 + 4 + (30 - s.h * k) / 2;
        DrawSpr(c, s, sx, sy, false, false, k, 0x111827, got ? 0.f : 0.92f);
        Txt((float)cx0, (float)cy0 + 34, (float)cx0 + cw, (float)cy0 + 43, got ? TD[i].name : L"？？？", got ? 0xffffff : 0x8a96b0, F_SMALL);
        Txt((float)cx0, (float)cy0 + 43, (float)cx0 + cw, (float)cy0 + 52, got ? WF(L"$%d・x%d", TD[i].value, S.found[i]) : std::wstring(L"未發現"), got ? 0xffe25a : 0x6f7b95, F_SMALL);
    }
}
static void RenderSettings(Canvas& c) {
    int x0 = 24, x1 = LW - 24, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"設定");
    int y = y0 + 20, bl = x1 - 58;
    auto row = [&](const std::wstring& label, const std::wstring& val, int id, u32 col) {
        FillR(c, x0 + 6, y, x1 - 6, y + 16, 0x283458); Frame(c, x0 + 6, y, x1 - 6, y + 16, 0x0b0f1c);
        Txt((float)x0 + 11, (float)y, (float)bl - 4, (float)y + 16, label, 0xffffff, F_SMALL, 1);
        UIButton(c, bl, y + 2, x1 - 10, y + 14, val, id, col);
        y += 18;
    };
    (void)row;
    int col = 0, hw = (x1 - x0 - 15) / 2;
    auto tog = [&](const std::wstring& label, bool on, int id) {
        int cx0 = x0 + 6 + col * (hw + 3), cx1 = cx0 + hw;
        FillR(c, cx0, y, cx1, y + 16, 0x283458); Frame(c, cx0, y, cx1, y + 16, 0x0b0f1c);
        Txt((float)cx0 + 5, (float)y, (float)cx1 - 28, (float)y + 16, label, 0xffffff, F_SMALL, 1);
        UIButton(c, cx1 - 26, y + 2, cx1 - 3, y + 14, on ? L"開" : L"關", id, on ? 0x2e9e4f : 0x6f7b88);
        if (++col == 2) { col = 0; y += 18; }
    };
    tog(L"音效", !S.mute, B_SND);
    tog(L"背景音樂", !S.musicOff, B_MUSIC);
    tog(L"直接進休閒模式", S.autoCasual, B_AUTOC);
    tog(L"主題跟著時間", S.themeAuto, B_THAUTO);
    if (!P_IsMobile()) tog(L"全螢幕 F11", P_Fullscreen(), B_FSROW);
    if (col) { col = 0; y += 18; }
    // 主題
    FillR(c, x0 + 6, y, x1 - 6, y + 34, 0x283458); Frame(c, x0 + 6, y, x1 - 6, y + 34, 0x0b0f1c);
    Txt((float)x0 + 11, (float)y, (float)x1 - 10, (float)y + 13, WF(L"沙灘主題（目前：") + THEMES[S.theme].name + L"）", 0xffffff, F_SMALL, 1);
    int tw = (x1 - x0 - 24) / 3;
    for (int t = 0; t < 3; t++) {
        bool own = S.themesOwned & (1u << t);
        std::wstring lab = std::wstring(THEMES[t].name) + (S.theme == t ? L"・使用中" : own ? L"" : WF(L" $%d", THEMES[t].price));
        u32 col = S.theme == t ? 0xe08a1e : (own ? 0x3a7bd5 : 0x7a5cd6);
        UIButton(c, x0 + 11 + t * (tw + 2), y + 15, x0 + 11 + t * (tw + 2) + tw, y + 30, lab, B_TH0 + t, col, own || S.money >= THEMES[t].price);
    }
    y += 37;
    int bw2 = (x1 - x0 - 15) / 2;
    UIButton(c, x0 + 6, y, x0 + 6 + bw2, y + 14, P_IsDemo() ? std::wstring(L"雲端同步（完整版）") : S.syncCode.empty() ? std::wstring(L"雲端同步（未設定）") : std::wstring(L"雲端同步（已連結）"), B_SYNC, P_IsDemo() ? 0x7a5cd6 : 0x1e9aa8);
    if (P_IsDemo()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"下載完整版", B_DL, 0xe08a1e);
    if (!P_IsMobile()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"更多選項（視窗、開機）", B_MORE, 0x45526a);
    else if (P_CanExit()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"離開遊戲", B_EXIT, 0xb03a3a);
}
static void RenderSync(Canvas& c) {
    int x0 = 20, x1 = LW - 20, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"雲端同步");
    if (g_syncEntering) {
        Txt((float)x0, (float)y0 + 18, (float)x1, (float)y0 + 27, L"輸入另一台裝置上的 12 位同步碼（會改用雲端上的進度）", 0xb8c8e8, F_SMALL);
        std::string e = g_syncEntry; while (e.size() < 12) e += '_';
        FillR(c, x0 + 40, y0 + 29, x1 - 40, y0 + 43, 0x0b1220); Frame(c, x0 + 40, y0 + 29, x1 - 40, y0 + 43, 0xffd23a);
        Txt((float)x0, (float)y0 + 29, (float)x1, (float)y0 + 43, CodeW(e), 0xffe25a, F_BIG);
        int kw = 30, kh = 15, kx = (LW - kw * 3 - 8) / 2, ky = y0 + 47;
        const int ids[12] = { B_KEY1, B_KEY2, B_KEY3, B_KEY4, B_KEY5, B_KEY6, B_KEY7, B_KEY8, B_KEY9, B_KEYDEL, B_KEY0, B_SYNC_OK };
        const wchar_t* lab[12] = { L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"刪除", L"0", L"確定" };
        for (int i = 0; i < 12; i++) {
            int bx = kx + (i % 3) * (kw + 4), by = ky + (i / 3) * (kh + 3);
            u32 col = i == 9 ? 0xb03a3a : (i == 11 ? 0x2e9e4f : 0x3a7bd5);
            UIButton(c, bx, by, bx + kw, by + kh, lab[i], ids[i], col, i != 11 || g_syncEntry.size() == 12, F_HUD);
        }
        UIButton(c, x0 + 8, y1 - 18, x0 + 52, y1 - 5, L"返回", B_SYNC_BACK, 0x45526a);
        if (g_syncBusy) Txt((float)x1 - 70, (float)y1 - 18, (float)x1 - 8, (float)y1 - 5, L"連線中…", 0xffffff, F_SMALL);
        return;
    }
    Txt((float)x0, (float)y0 + 19, (float)x1, (float)y0 + 28, L"電腦版、手機版、網頁版用同一個同步碼，就會共用進度", 0xb8c8e8, F_SMALL);
    if (S.syncCode.empty()) {
        Txt((float)x0, (float)y0 + 36, (float)x1, (float)y0 + 50, L"這台裝置還沒有設定同步", 0xffffff, F_HUD);
        UIButton(c, x0 + 20, y0 + 58, x1 - 20, y0 + 74, L"建立同步碼（第一台裝置按這個）", B_SYNC_NEW, 0x2e9e4f, !g_syncBusy, F_SMALL);
        UIButton(c, x0 + 20, y0 + 80, x1 - 20, y0 + 96, L"輸入同步碼（其他裝置按這個）", B_SYNC_ENTER, 0x3a7bd5, !g_syncBusy, F_SMALL);
        if (g_syncBusy) Txt((float)x0, (float)y0 + 100, (float)x1, (float)y0 + 110, L"連線中…", 0xffffff, F_SMALL);
    } else {
        Txt((float)x0, (float)y0 + 30, (float)x1, (float)y0 + 39, L"你的同步碼", 0xb8c8e8, F_SMALL);
        FillR(c, x0 + 30, y0 + 40, x1 - 30, y0 + 58, 0x0b1220); Frame(c, x0 + 30, y0 + 40, x1 - 30, y0 + 58, 0xffd23a);
        Txt((float)x0, (float)y0 + 40, (float)x1, (float)y0 + 58, CodeW(S.syncCode), 0xffe25a, F_BIG);
        std::wstring st = g_syncStatus.empty() ? std::wstring(L"等待同步…") : g_syncStatus;
        if (g_syncOkAt && st == L"已同步") st = WF(L"已同步（%d 秒前）", (int)((Now() - g_syncOkAt) / 1000));
        Txt((float)x0, (float)y0 + 61, (float)x1, (float)y0 + 71, st, 0x9fffb0, F_SMALL);
        UIButton(c, x0 + 20, y0 + 76, x1 - 20, y0 + 91, L"立即同步", B_SYNC_NOW, 0x2e9e4f, !g_syncBusy, F_SMALL);
        UIButton(c, x0 + 20, y0 + 95, x1 - 20, y0 + 110, L"解除這台裝置的同步", B_SYNC_OFF, 0xb03a3a, true, F_SMALL);
        Txt((float)x0, (float)y0 + 113, (float)x1, (float)y0 + 124, L"不要把同步碼給別人，拿到的人可以改你的進度", 0x8a96b0, F_SMALL);
    }
}
static void RenderDemoEnd(Canvas& c) {
    g_btns.clear(); g_texts.clear();
    BlendR(c, 0, 0, LW, LH, 0x05080f, 0.6f);
    int x0 = 40, x1 = LW - 40, y0 = 22, y1 = LH - 18;
    WoodPanel(c, x0, y0, x1, y1);
    Txt((float)x0, (float)y0 + 6, (float)x1, (float)y0 + 22, L"試玩時間到！", 0xffe25a, F_BIG);
    Txt((float)x0, (float)y0 + 26, (float)x1, (float)y0 + 36, L"喜歡的話，下載完整版繼續玩：", 0xffffff, F_SMALL);
    Txt((float)x0, (float)y0 + 37, (float)x1, (float)y0 + 47, L"不限時間、生存模式、全部升級和主題、雲端同步", 0xb8c8e8, F_SMALL);
    DrawSpr(c, TD[0].spr, LW / 2 - 30, y0 + 51); DrawSpr(c, SP_CRAB[0], LW / 2 - 6, y0 + 57); DrawSpr(c, SP_COIN, LW / 2 + 18, y0 + 56);
    UIButton(c, x0 + 14, y1 - 22, LW / 2 - 4, y1 - 8, L"下載完整版", B_DL, 0xe08a1e, true, F_HUD);
    UIButton(c, LW / 2 + 4, y1 - 22, x1 - 14, y1 - 8, L"回首頁", B_TITLE, 0x45526a, true, F_HUD);
}
// 手機版沒有獨立的彈出視窗，在遊戲畫面上方顯示
static std::vector<std::wstring> g_cpopQ; static std::wstring g_cpop; static u32 g_cpopT0 = 0; static bool g_cpopOn = false;
static void CorePopup(const std::wstring& s) { g_cpopQ.push_back(s); }
static void RenderCorePopup(Canvas& c) {
    u32 now = Now();
    if (!g_cpopOn && !g_cpopQ.empty()) { g_cpop = g_cpopQ.front(); g_cpopQ.erase(g_cpopQ.begin()); g_cpopT0 = now; g_cpopOn = true; }
    if (!g_cpopOn) return;
    u32 e = now - g_cpopT0;
    if (e > 2300) { g_cpopOn = false; return; }
    int w = TW(F_HUD, g_cpop) + 30, h = 20;
    int x0 = (LW - w) / 2, slide = e < 150 ? (int)((150 - e) / 10) : (e > 2050 ? (int)((e - 2050) / 12) : 0);
    int y0 = (g_ov != OV_NONE ? 2 : 34) - slide;
    for (size_t i = 0; i < g_texts.size();) {   // 蓋掉下面的字
        TextCmd& t = g_texts[i];
        if (t.x1 > x0 && t.x0 < x0 + w && t.y1 > y0 && t.y0 < y0 + h) g_texts.erase(g_texts.begin() + i); else i++;
    }
    WoodPanel(c, x0, y0, x0 + w, y0 + h);
    DrawSpr(c, SP_COIN, x0 + 7, y0 + 6);
    Txt((float)x0 + 18, (float)y0, (float)x0 + w - 4, (float)y0 + h, g_cpop, 0xffffff, F_HUD);
}

static void Game_Render(Canvas& c) {
    g_texts.clear(); g_btns.clear();
    u32 now = Now();
    float t = (now - g_t0) / 1000.f;
    int frame = (int)(t * 25);
    switch (g_scene) {
    case SC_LOADING: RenderLoading(c, now); break;
    case SC_TITLE: RenderTitle(c, t, frame); DrawFX(c); break;
    case SC_PLAY: RenderPlay(c, t, frame); break;
    case SC_RESULT: RenderResult(c, t, frame); break;
    }
    switch (g_ov) {
    case OV_SHOP: RenderShop(c); break;
    case OV_STATS: RenderStats(c); break;
    case OV_HELP: RenderHelp(c); break;
    case OV_PAUSE: RenderPause(c); break;
    case OV_QUESTS: RenderQuests(c); break;
    case OV_BOOK: RenderBook(c); break;
    case OV_SETTINGS: RenderSettings(c); break;
    case OV_SYNC: RenderSync(c); break;
    case OV_DEMOEND: RenderDemoEnd(c); break;
    default: break;
    }
    if (P_IsMobile()) RenderCorePopup(c);
    Frame(c, 0, 0, LW, LH, 0x13202e);
}
