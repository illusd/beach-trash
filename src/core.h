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
#include "room.h"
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
static const int MORE_MAX = 10000;   // 兌換碼 MORE：垃圾超多模式（輸入 LESS 恢復）
static const u32 MORE_SPAWN_MS = 1;
static const u32 CASUAL_SPAWN_MS = 1500, CASUAL_FAST_MS = 600, CASUAL_FAST_BELOW = 15, CASUAL_MIN_ON_ENTER = 12;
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
static const char* S_TURTLE_A[] = { "..hhh..", "..hhh..", "f.SSS.f", ".SsSsS.", ".SSsSS.", ".SsSsS.", "f.SSS.f", "...t..." };
static const char* S_TURTLE_B[] = { "..hhh..", "..hhh..", ".fSSSf.", ".SsSsS.", ".SSsSS.", ".SsSsS.", ".fSSSf.", "...t..." };
static const char* S_DOLPHIN[] = { "......d.....", "...dddd....d", ".dddbbbdd.dd", "ddWdbbbbddd.", ".llllllll...", "...l........" };
static const char* S_BARREL[] = { ".ooooooo.", "oBBBBBBBo", "obbbbbbbo", "oBBBBBBBo", "oBBYYYBBo", "oBBYBBBBo", "oBBYYBBBo", "oBBBBBBBo", "obbbbbbbo", "oBBBBBBBo", ".ooooooo." };
static const char* S_GIFT[] = { "..Y...Y..", "...YYY...", "oRRRYRRRo", "oRRRYRRRo", "oYYYYYYYo", "oRRRYRRRo", "oRRRYRRRo", "oRRRYRRRo", "ooooooooo" };
// 打掃阿姨（12x16，兩張走路圖）
static const char* S_AUNTIE_A[] = { "....hh......", "...hHhh.....", "..hhhhhh....", "..hsssss....", "..hskssk....", "...ssmss....", "....ss......", "..rraaarr..b", ".rraaAaarr.b", ".s.aaAaa.ssb", "...aaAaa...b", "...aaaaa...b", "...pp.pp...b", "...pp.pp..yy", "...ff.ff.yyy", ".........YyY" };
static const char* S_AUNTIE_B[] = { "....hh......", "...hHhh.....", "..hhhhhh....", "..hsssss....", "..hskssk....", "...ssmss....", "....ss......", "..rraaarr...", ".rraaAaarr..", ".s.aaAaa.s..", "...aaAaa..sb", "...aaaaa..b.", "...pp..pp.b.", "..pp...ppb..", "..ff....yyy.", "........YyY." };
static const char* S_CHEST[] = { ".oooooooo.", "oBBBBBBBBo", "oBbBBBBbBo", "oooooYoooo", "oBBBBYBBBo", "oBbBBBBbBo", "oBBBBBBBBo", "oooooooooo" };

struct TrashDef { Spr spr; int value, weight, xp; bool rot; const wchar_t* name; bool rare; };
static const int NT = 12;
static TrashDef TD[NT];
static Spr SP_COIN, SP_CRAB[2], SP_GULL[2], SP_STAR, SP_TURTLE[2], SP_CHEST, SP_DOLPHIN, SP_BARREL, SP_GIFT, SP_AUNTIE[2];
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
    SPRI(SP_TURTLE[0], S_TURTLE_A, {'h',0x8fd48a},{'f',0x8fd48a},{'t',0x8fd48a},{'S',0x3f8f4a},{'s',0x26602f});
    SPRI(SP_TURTLE[1], S_TURTLE_B, {'h',0x8fd48a},{'f',0x8fd48a},{'t',0x8fd48a},{'S',0x3f8f4a},{'s',0x26602f});
    SPRI(SP_DOLPHIN, S_DOLPHIN, {'d',0x55606e},{'b',0x8a97a6},{'l',0xeef3f7},{'W',0x0b0f1c});
    SPRI(SP_BARREL, S_BARREL, {'o',0x0e1a2e},{'B',0x2f5fa8},{'b',0x1f4078},{'Y',0xffd23a});
    SPRI(SP_GIFT, S_GIFT, {'o',0x5a0f0f},{'R',0xd62828},{'Y',0xffd23a});
    SPRI(SP_CHEST, S_CHEST, {'o',0x4a2a10},{'B',0xa0612b},{'b',0xc98a4a},{'Y',0xffd23a});
    SPRI(SP_AUNTIE[0], S_AUNTIE_A, {'h',0x5a3d2b},{'H',0x8a6450},{'s',0xf0c09a},{'k',0x221a14},{'m',0xc0604a},{'r',0xd8506e},{'a',0xf6f2e8},{'A',0xd2cbbb},{'p',0x3c4f7a},{'f',0x2a2420},{'b',0x9a6a35},{'y',0xe8c35a},{'Y',0xb8902a});
    SPRI(SP_AUNTIE[1], S_AUNTIE_B, {'h',0x5a3d2b},{'H',0x8a6450},{'s',0xf0c09a},{'k',0x221a14},{'m',0xc0604a},{'r',0xd8506e},{'a',0xf6f2e8},{'A',0xd2cbbb},{'p',0x3c4f7a},{'f',0x2a2420},{'b',0x9a6a35},{'y',0xe8c35a},{'Y',0xb8902a});
}

// ================================================================ 垃圾袋 / 回收桶
struct BagSkin { const wchar_t* name; int price; u32 outline, body, shade, hi, rim; };
static const BagSkin SKINS[5] = {
    { L"黑色", 0,     0x0b0d10, 0x262b33, 0x1a1e24, 0x46505c, 0x59636f },
    { L"海洋藍", 80,  0x0b1a33, 0x2a5fb0, 0x1f4688, 0x5c8fe0, 0x7aa6ee },
    { L"森林綠", 80,  0x0b2410, 0x2f8a3e, 0x23682f, 0x5cc46c, 0x7ad38a },
    { L"櫻花粉", 120, 0x3a0f22, 0xe07aa8, 0xb8577f, 0xffb3d1, 0xffc7dd },
    { L"黃金", 300,   0x3a2800, 0xd4a017, 0xa87c0a, 0xffe066, 0xfff0a0 },
};
static int g_bagSkin = 0;
static bool g_xmas = false;   // 12 月：聖誕節活動
static void DrawBag(Canvas& c, int cx, int bottom, float fill, bool tied, bool glow, int wob, int* outTop = nullptr) {
    const BagSkin& K = SKINS[g_bagSkin];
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
        if (m[gy][gx] == 2) col = edge ? K.outline : K.rim;
        else if (edge) col = K.outline;
        else {
            float rx = (gx + 0.5f - xc) / a, ry = (gy + 0.5f - yc) / b;
            col = K.body;
            if (rx > 0.35f) col = K.shade;
            if (rx < -0.25f && rx > -0.62f && ry < 0.3f && ry > -0.75f && ((gx + gy) % 3 != 0)) col = K.hi;
            if (gy % 5 == 0 && fabsf(rx) < 0.5f && ((gx + gy / 5) % 4 == 0)) col = K.shade;
        }
        PSet(c, ox + gx, oy + gy, col);
    }
    if (!tied && fill > 0.04f) {
        const u32 caps[3] = { 0x1e5bd6, 0x2fb84a, 0xd62828 };
        const int off[3][2] = { {-4, -3}, {0, -4}, {3, -3} };
        int n = fill > 0.5f ? 3 : (fill > 0.2f ? 2 : 1);
        for (int i = 0; i < n; i++) FillR(c, ox + ix + off[i][0], oy + top + off[i][1], ox + ix + off[i][0] + 2, oy + top - 1, caps[i]);
    }
    if (g_xmas) {   // 聖誕帽
        int hx = ox + ix, hy = oy + top - (tied ? 5 : 1);
        for (int k = 0; k < 7; k++) { int l = hx - 4 + k, r = hx + 4 - k / 3; if (k == 6) r = l + 1; FillR(c, l, hy - 2 - k, r + 1, hy - 1 - k, k == 0 ? 0xa01818 : 0xd62828); }
        FillR(c, hx - 5, hy - 2, hx + 6, hy, 0xffffff); for (int x = hx - 5; x < hx + 6; x++) PSet(c, x, hy - 1, 0xdfe7ee);
        FillR(c, hx + 2, hy - 10, hx + 4, hy - 8, 0xffffff);
    }
    if (outTop) *outTop = oy + top - (tied ? 6 : 1) - (g_xmas ? 9 : 0);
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
    unsigned rankOk = 0, rankKey = 0, rankIdLast = 0, rankOld = 0;
    int dolphins = 0, stars = 0, barrels = 0, gifts = 0, globalPend = 0; unsigned facts = 0;
    int more = 0, moreN = 0, wheelDay = 0, turtles = 0, chests = 0, bestSort = 0, fevers = 0, nickA = -1, nickB = -1, bagSkin = 0; unsigned skinsOwned = 1;
    std::string acct, nickName; long long auntieUntil = 0;   // 帳號名稱、自己取的名字（UTF-8）、打掃阿姨做到幾點（秒）
} S;

enum Scene { SC_LOADING, SC_TITLE, SC_PLAY, SC_RESULT, SC_ROOM };
enum GMode { GM_CASUAL, GM_TA, GM_SURV, GM_SORT };
enum Overlay { OV_NONE, OV_SHOP, OV_STATS, OV_HELP, OV_PAUSE, OV_QUESTS, OV_BOOK, OV_SETTINGS, OV_SYNC, OV_DEMOEND, OV_WHEEL, OV_RANK, OV_NICK, OV_ROOM };
enum DragM { DR_NONE, DR_BAGPRESS, DR_BAG_DESK, DR_BAG_GAME };
static u32 DriftMs() { return DRIFT_BASE_MS + 20000u * (u32)S.upNet; }
enum {
    B_SHOP = 1, B_FULL, B_MENU, B_HOME, B_PAUSE, B_M_CASUAL, B_M_TA, B_M_SURV, B_STATS, B_HELP, B_CLOSE,
    B_BUY0, B_BUY1, B_BUY2, B_BUY3, B_BUY4, B_BUY5, B_RESUME, B_QUITRUN, B_AGAIN, B_TITLE,
    B_QUESTS, B_BOOK, B_SND, B_MUSIC, B_THAUTO, B_AUTOC, B_TH0, B_TH1, B_TH2, B_MORE, B_EXIT, B_GETBAG, B_FSROW, B_CLOSEAPP, B_MINI, B_SYNC, B_SYNC_NEW, B_SYNC_ENTER, B_SYNC_NOW, B_SYNC_OFF, B_SYNC_OK, B_SYNC_BACK,
    B_M_SORT, B_WHEEL, B_SPIN, B_RANK, B_RB0, B_RB1, B_RB2, B_NICK, B_TAB0, B_TAB1, B_STAB0, B_STAB1, B_STAB2, B_BTAB0, B_BTAB1, B_FPREV, B_FNEXT,
    B_SKIN0, B_SKIN1, B_SKIN2, B_SKIN3, B_SKIN4,
    B_NA0, B_NA1, B_NA2, B_NA3, B_NA4, B_NA5, B_NA6, B_NA7, B_NB0, B_NB1, B_NB2, B_NB3, B_NB4, B_NB5, B_NB6, B_NB7, B_NRAND, B_NOK,
    B_DL, B_KEY0, B_KEY1, B_KEY2, B_KEY3, B_KEY4, B_KEY5, B_KEY6, B_KEY7, B_KEY8, B_KEY9, B_KEYDEL,
    B_ACC_LOGIN, B_ACC_REG, B_ACC_OUT, B_ACC_PIN, B_ACC_REDEEM, B_FORM_OK, B_FORM_BACK, B_FORM_TAB, B_FORM_SHIFT, B_FORM_DEL, B_FORM_F0, B_FORM_F1,
    B_NCUSTOM, B_TAB2, B_AUNTIE,
    B_CODE, B_ROOM, B_ROOM_OPEN, B_ROOM_OPENPRIV, B_ROOM_CODE, B_ROOM_BACK, B_ROOM_REFRESH, B_ROOM_RETURN, B_ROOM_CLOSE, B_ROOM_LEAVE, B_ROOM_YES, B_ROOM_NO, B_RKDEL, B_RKGO,
    B_RK0 = 300, B_RJ0 = 320,   // 房號鍵盤 0～9、公開房間列表的加入
    B_CH0 = 400   // 螢幕鍵盤的字：B_CH0 + 列*10 + 第幾個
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
// 狂熱時間 / 海龜 / 寶藏 / 轉盤 / 分類 / 排行榜
static u32 g_feverUntil = 0;
struct Turtle { bool on = false; float x = 0, y = 0, stuckMs = 0; };
static Turtle g_turtle;
struct Treasure { bool on = false; int x = 0, y = 0, hits = 0; u32 until = 0; };
static Treasure g_treasure;
enum { SPC_DOLPHIN, SPC_STAR, SPC_BARREL, SPC_GIFT };
struct Special { int kind; float x, y; int dir, hits; u32 t0, until; };
static std::vector<Special> g_specials; static u32 g_nextSpecial = 0;
static bool SpecialPos(const Special& p, u32 now, float& x, float& y) {
    float e = (float)(now - p.t0);
    if (p.kind == SPC_DOLPHIN) {
        float u = fmodf(e, 1600.f) / 1600.f;
        x = p.x + p.dir * e / 1000.f * 16.f; y = 58.f - sinf(3.14159f * u) * 15.f;
        return u > 0.12f && u < 0.88f;
    }
    if (p.kind == SPC_STAR) { x = p.x - e * 0.05f; y = p.y + e * 0.02f; return true; }
    x = p.x; y = p.y; return true;
}
static bool HasSpecial(int k) { for (auto& p : g_specials) if (p.kind == k) return true; return false; }
static bool g_wheelSpinning = false; static u32 g_wheelT0 = 0; static float g_wheelFrom = 0, g_wheelTo = 0, g_wheelAngle = 0; static int g_wheelPrize = -1;
static int g_pickA = 0, g_pickB = 0;
static int g_shopTab = 0, g_statTab = 0, g_rankBoard = 0, g_bookTab = 0, g_factPage = 0;
static bool g_holding = false, g_holdSel = false; static Trash g_held; static float g_heldX = 0, g_heldY = 0;
static int g_sortRight = 0, g_sortWrong = 0;
static const int CAT[12] = { 0, 1, 1, 0, 2, 0, 0, 3, 3, 3, 3, 1 };   // 0 塑膠 1 玻璃 2 金屬 3 一般
static const wchar_t* CAT_NAME[4] = { L"塑膠", L"玻璃", L"金屬", L"一般" };
static const u32 CAT_COL[4] = { 0x3a7bd5, 0x2e9e4f, 0x7d8a96, 0xe08a1e };
static int SortBinAt(float x, float y) { if (y < 110 || y >= 142) return -1; for (int i = 0; i < 4; i++) { int bx = 14 + i * 58; if (x >= bx && x < bx + 50) return i; } return -1; }
static float FeverMult() { return Now() < g_feverUntil ? 2.f : 1.f; }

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
// 垃圾超多模式只在悠閒沙灘（各種挑戰還是 50 個）
static bool MoreOn() { return S.more && (g_mode == GM_CASUAL || g_scene != SC_PLAY); }
static int BeachMax() { return MoreOn() ? MORE_MAX : BEACH_MAX; }
static bool SpawnTrash(bool shore);
static void SpawnTrashN(int n) { for (int i = 0; i < n; i++) SpawnTrash(true); }
static bool SpawnTrash(bool shore = false) {
    if ((int)g_trash.size() >= BeachMax()) return false;
    Trash t; t.type = PickType();
    t.lying = TD[t.type].rot && (rand() % 100) < 60;
    t.flip = rand() & 1;
    int w = SprW(TD[t.type].spr, t.lying), h = SprH(TD[t.type].spr, t.lying);
    int maxX = (g_mode == GM_CASUAL || g_scene != SC_PLAY) ? CASUAL_MAX_X : LW - 4;
    t.x = 3 + rand() % std::max(1, maxX - w - 3);
    int ymin = 96, ymax = LH - 4 - h;
    if (g_scene == SC_PLAY && g_mode == GM_SURV) ymin = 68;
    if (g_scene == SC_PLAY && g_mode == GM_SORT) { ymin = 68; ymax = 104 - h; }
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
    kv("rankOk", S.rankOk); kv("rankKey", S.rankKey); kv("rankIdLast", S.rankIdLast); kv("rankOld", S.rankOld);
    kv("dolphins", S.dolphins); kv("stars", S.stars); kv("barrels", S.barrels); kv("gifts", S.gifts); kv("globalPend", S.globalPend); kv("facts", S.facts);
    kv("wheelDay", S.wheelDay); kv("turtles", S.turtles); kv("chests", S.chests); kv("bestSort", S.bestSort); kv("fevers", S.fevers); kv("more", S.more); kv("moreN", S.moreN);
    kv("nickA", S.nickA); kv("nickB", S.nickB); kv("bagSkin", S.bagSkin); kv("skinsOwned", S.skinsOwned);
    s += "sync=" + S.syncCode + "\n";
    s += "acct=" + S.acct + "\n"; s += "nick=" + S.nickName + "\n"; kv("auntie", S.auntieUntil);
    for (int i = 0; i < 3; i++) { snprintf(b, sizeof(b), "q%d=%d,%d\n", i, S.qType[i], S.qProg[i]); s += b; }
    s += "found="; for (int i = 0; i < NT; i++) { snprintf(b, sizeof(b), "%d,", S.found[i]); s += b; } s += "\n";
    s += "trash=";
    const std::vector<Trash>& L = (g_scene == SC_PLAY && g_mode != GM_CASUAL) || g_scene == SC_RESULT ? g_casualBackup : g_trash;
    int saved = 0;   // 垃圾超多模式只存 50 個（存檔和雲端同步才不會太大），其他的幾秒就會再沖上來
    for (auto& t : L) { if (++saved > BEACH_MAX) break; snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d,%u;", t.type, t.x, t.y, t.lying ? 1 : 0, t.flip ? 1 : 0, t.y0, t.age); s += b; }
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
        if (k == "acct") { std::string a; for (const char* p = v; *p && a.size() < 16; p++) if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_') a += *p; S.acct = a; continue; }
        if (k == "nick") { S.nickName = v; if (S.nickName.size() > 40) S.nickName.clear(); continue; }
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
        LD("rankOk", rankOk); LD("rankKey", rankKey); LD("rankIdLast", rankIdLast); LD("rankOld", rankOld);
        LD("dolphins", dolphins); LD("stars", stars); LD("barrels", barrels); LD("gifts", gifts); LD("globalPend", globalPend); LD("facts", facts);
        LD("wheelDay", wheelDay); LD("turtles", turtles); LD("chests", chests); LD("bestSort", bestSort); LD("fevers", fevers); LD("more", more); LD("moreN", moreN);
        LD("nickA", nickA); LD("nickB", nickB); LD("bagSkin", bagSkin); LD("skinsOwned", skinsOwned); LD("auntie", auntieUntil);
#undef LD
    }
    S.capacity = std::max(BASE_CAP, S.capacity); S.level = std::max(1, S.level);
    S.sizeLevel = std::min(3, std::max(0, S.sizeLevel)); S.zmode = std::min(2, std::max(0, S.zmode));
    S.bagCount = std::min(std::max(0, S.bagCount), S.capacity);
    S.themesOwned |= 1; S.theme = std::min(2, std::max(0, S.theme)); if (!(S.themesOwned & (1u << S.theme))) S.theme = 0;
    for (int i = 0; i < 3; i++) S.qType[i] = std::min(11, std::max(0, S.qType[i]));
    S.facts &= (1u << 20) - 1; S.globalPend = std::max(0, std::min(100000, S.globalPend));
    S.skinsOwned |= 1; S.bagSkin = std::min(4, std::max(0, S.bagSkin)); if (!(S.skinsOwned & (1u << S.bagSkin))) S.bagSkin = 0; g_bagSkin = S.bagSkin;
    return true;
}

// ================================================================ 成就 / 等級 / 每日
static int FactCount();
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
    { L"海龜守護者", L"救 5 隻小海龜", 100 },
    { L"尋寶高手", L"挖到 5 個寶箱", 100 },
    { L"分類達人", L"分類挑戰 40 分", 100 },
    { L"狂熱！", L"觸發 10 次狂熱時間", 80 },
    { L"海豚之友", L"點到 5 隻跳出水面的海豚", 80 },
    { L"許願星", L"夜晚點到 3 顆流星", 80 },
    { L"大力士", L"拖走 3 個油桶", 100 },
    { L"聖誕快樂", L"打開 10 個聖誕禮物", 100 },
    { L"海洋博士", L"集滿 20 則海洋知識", 200 },
};
static const int NACH = sizeof(ACH) / sizeof(ACH[0]);
static int BookCount() { int n = 0; for (int i = 0; i < NT; i++) n += S.found[i] > 0; return n; }
static void CheckAch() {
    bool cond[NACH] = { S.picked >= 1, S.picked >= 100, S.picked >= 1000, S.discards >= 1, S.discards >= 20,
        S.earned >= 500, S.earned >= 5000, S.bestCombo >= 20, S.bestTA >= 80, S.bestSurvSec >= 90, S.msgBottles >= 5, S.gulls >= 10, BookCount() == NT, S.bestNoLoss >= 180,
        S.turtles >= 5, S.chests >= 5, S.bestSort >= 40, S.fevers >= 10,
        S.dolphins >= 5, S.stars >= 3, S.barrels >= 3, S.gifts >= 10, FactCount() >= 20 };
    for (int i = 0; i < NACH; i++) if (cond[i] && !(S.ach & (1u << i))) {
        S.ach |= 1u << i;
        S.money += ACH[i].reward; S.earned += ACH[i].reward;
        P_Popup(WF(L"★ 成就解鎖：") + ACH[i].name + WF(L"　+$%d", ACH[i].reward));
        g_dirty = true;
    }
}
static int XpNeed(int lv) { return 10 + 8 * lv; }
static const wchar_t* TitleFor(int lv) {
    return lv >= 21 ? L"海灘守護神" : lv >= 16 ? L"海灘英雄" : lv >= 12 ? L"海洋守護者" : lv >= 8 ? L"海岸巡守員"
         : lv >= 5 ? L"淨灘達人" : lv >= 3 ? L"沙灘小幫手" : L"新手淨灘員";
}
static void AddXp(int n) {
    S.xp += n;
    while (S.xp >= XpNeed(S.level)) {
        S.xp -= XpNeed(S.level); S.level++;
        int r = S.level * 10; S.money += r; S.earned += r;
        bool nt = wcscmp(TitleFor(S.level), TitleFor(S.level - 1)) != 0;
        P_Popup(WF(L"升級！Lv.%d　獎勵 $%d", S.level, r) + (nt ? std::wstring(L"　新稱號：") + TitleFor(S.level) : std::wstring()));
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
enum { Q_PICK, Q_BAG, Q_COMBO, Q_TA, Q_SURV, Q_GULL, Q_RARE, Q_EARN, Q_SAVE, Q_SORT, Q_TURTLE, Q_EVENT, NQ };
struct QDef { const wchar_t* fmt; int target, reward; bool best; };
static const QDef QD[NQ] = {
    { L"撿 %d 個垃圾", 60, 50, false }, { L"丟掉 %d 袋垃圾", 2, 60, false }, { L"連擊達到 %d", 12, 50, true },
    { L"限時挑戰拿到 %d 分", 40, 70, true }, { L"生存模式撐過 %d 秒", 45, 70, true }, { L"點到 %d 隻海鷗", 1, 40, false },
    { L"撿到 %d 個稀有垃圾", 1, 60, false }, { L"賺到 $%d", 150, 50, false },
    { L"連續 %d 秒沒垃圾流進海", 90, 60, true },
    { L"分類挑戰拿到 %d 分", 30, 70, true }, { L"救 %d 隻小海龜", 1, 60, false },
    { L"參加 %d 次沙灘活動（海豚、油桶等）", 2, 60, false },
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
enum { REQ_PULL = 1, REQ_PUSH, REQ_CREATE, REQ_LINK, REQ_FLUSH, REQ_RANKGET = 20, REQ_RANKPUT = 21 };   // 21～23：三個榜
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
    S.syncCode = keep.syncCode; S.devId = keep.devId; S.syncSeen = keep.syncSeen; S.acct = keep.acct;
    S.rankIdLast = keep.rankIdLast; S.rankOld = keep.rankOld;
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
static const wchar_t* NICK_A[8] = { L"勇敢的", L"快樂的", L"閃亮的", L"認真的", L"酷酷的", L"可愛的", L"厲害的", L"愛海的" };
static const wchar_t* NICK_B[8] = { L"海龜", L"螃蟹", L"海鷗", L"海豚", L"寄居蟹", L"小魚", L"海星", L"鯨魚" };
static unsigned RankId() {
    if (S.syncCode.empty()) return S.devId;
    unsigned h = 2166136261u; for (unsigned char ch : S.syncCode) { h ^= ch; h *= 16777619u; }
    return h ? h : 1;
}
static std::wstring FromUtf8(const std::string& s);
static std::wstring Nick() {
    if (S.nickA < 0 || S.nickA > 7 || S.nickB < 0 || S.nickB > 7) { S.nickA = (int)(S.devId % 8); S.nickB = (int)((S.devId / 8) % 8); }
    if (!S.nickName.empty()) return FromUtf8(S.nickName) + WF(L"#%d", (int)(RankId() % 1000));
    return std::wstring(NICK_A[S.nickA]) + NICK_B[S.nickB] + WF(L"#%d", (int)(RankId() % 1000));
}
static std::string Utf8(const std::wstring& w) {
    std::string o;
    for (wchar_t wc : w) { unsigned c = (unsigned)wc;
        if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); } }
    return o;
}
static std::wstring FromUtf8(const std::string& s) {
    std::wstring o; size_t i = 0;
    while (i < s.size()) { unsigned char c = s[i];
        if (c < 0x80) { o += (wchar_t)c; i++; }
        else if ((c >> 5) == 6 && i + 1 < s.size()) { o += (wchar_t)(((c & 31) << 6) | (s[i + 1] & 63)); i += 2; }
        else if ((c >> 4) == 14 && i + 2 < s.size()) { o += (wchar_t)(((c & 15) << 12) | ((s[i + 1] & 63) << 6) | (s[i + 2] & 63)); i += 3; }
        else i++; }
    return o;
}
struct RankRow { int rank; std::wstring name; int score; bool me; };
static std::vector<RankRow> g_rankRows; static std::wstring g_rankStatus; static int g_myRank = 0, g_myRankScore = 0;
static const char* RANK_KEY[3] = { "ta", "surv", "sort" };
static void RankFetch() {
    g_rankRows.clear(); g_rankStatus = L"載入中…"; g_myRank = 0;
    char p[96]; snprintf(p, sizeof(p), "/api/rank?board=%s&dev=%u", RANK_KEY[g_rankBoard], RankId());
    P_Http(REQ_RANKGET, "GET", p, "", false);
}
static int RankBest(int b) { return b == 0 ? S.bestTA : b == 1 ? S.bestSurvSec : S.bestSort; }
static unsigned RankKeyNow() {
    unsigned h = 2166136261u; for (unsigned char ch : S.nickName) { h ^= ch; h *= 16777619u; }
    return RankId() * 131u + (unsigned)(S.nickA * 8 + S.nickB) + 1u + h * 7u;
}
static bool g_rankInflight[3]; static unsigned g_rankSentKey[3]; static u32 g_rankNextTry = 0;
static bool g_rankNotify = false; static int g_rankNotifyKind = 0;   // 1 = 打完一場  2 = 換名字
static void RankTick() {
    u32 now = Now();
    if (now < g_rankNextTry) return;
    g_rankNextTry = now + 2000;
    Nick();   // 確定名字已經決定好（新存檔第一次會在這裡抽）
    unsigned id = RankId();
    if (S.rankIdLast != id) {   // 第一次、連上或取消同步：換了身分，舊的那筆要刪掉
        unsigned prev = S.rankIdLast ? S.rankIdLast : S.devId;   // 剛升級：以前都是用裝置 ID 上榜
        if (prev != id) S.rankOld = prev;
        S.rankIdLast = id; S.rankOk = 0; g_dirty = true;
    }
    unsigned key = RankKeyNow();
    if (S.rankKey != key) { S.rankKey = key; S.rankOk = 0; g_dirty = true; }
    for (int b = 0; b < 3; b++) {
        int best = RankBest(b);
        if (best <= 0 || g_rankInflight[b]) continue;
        if (((S.rankOk >> b) & 1) && !S.rankOld) continue;
        char p[64]; snprintf(p, sizeof(p), "/api/rank?board=%s", RANK_KEY[b]);
        char h[64]; snprintf(h, sizeof(h), "%u\n", id);
        std::string body = std::string(h) + Utf8(Nick()) + "\n" + std::to_string(best);
        if (S.rankOld) body += "\n" + std::to_string(S.rankOld);
        g_rankInflight[b] = true; g_rankSentKey[b] = key;
        P_Http(REQ_RANKPUT + b, "POST", p, body, false);
    }
}
static void RankChanged(int kind) { g_rankNotify = true; g_rankNotifyKind = kind; g_rankNextTry = 0; }
static void RankDone(int req, int status, const std::string& body) {
    if (req >= REQ_RANKPUT && req < REQ_RANKPUT + 3) {
        int b = req - REQ_RANKPUT;
        g_rankInflight[b] = false;
        if (status == 200) {
            if (g_rankSentKey[b] == S.rankKey) { S.rankOk |= 1u << b; S.rankOld = 0; g_dirty = true; }
            int r = atoi(body.c_str());
            if (g_rankNotify) {
                g_rankNotify = false;
                if (g_rankNotifyKind == 2) Toast(std::wstring(L"名字已更新：") + Nick(), 3000);
                else if (r > 0) Toast(std::wstring(L"成績已上傳：") + (b == 0 ? L"限時榜" : b == 1 ? L"生存榜" : L"分類榜") + WF(L"第 %d 名", r), 3000);
            }
            if (g_ov == OV_RANK && b == g_rankBoard) RankFetch();
        } else {
            g_rankNextTry = Now() + 60000;   // 一分鐘後自動再試
            if (g_rankNotify) {
                g_rankNotify = false;
                Toast(status <= 0 ? std::wstring(L"排行榜連不上，1 分鐘後自動重試") : WF(L"排行榜上傳失敗（%d），1 分鐘後自動重試", status), 3500);
            }
        }
        return;
    }
    if (status != 200) { g_rankStatus = status <= 0 ? L"連不上伺服器" : WF(L"載入失敗（%d）", status); return; }
    g_rankRows.clear(); g_rankStatus = L"";
    size_t pos = 0;
    while (pos < body.size()) {
        size_t e = body.find('\n', pos); if (e == std::string::npos) e = body.size();
        std::string line = body.substr(pos, e - pos); pos = e + 1;
        size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t1 == std::string::npos || t2 == std::string::npos) continue;
        if (line.compare(0, 2, "me") == 0) { g_myRank = atoi(line.c_str() + t1 + 1); g_myRankScore = atoi(line.c_str() + t2 + 1); continue; }
        size_t t3 = line.find('\t', t2 + 1);
        RankRow r{ atoi(line.c_str()), FromUtf8(line.substr(t1 + 1, t2 - t1 - 1)), atoi(line.c_str() + t2 + 1), t3 != std::string::npos && line[t3 + 1] == '1' };
        g_rankRows.push_back(r);
    }
    if (g_rankRows.empty()) g_rankStatus = L"還沒有人上榜，快去拿第一名！";
}
enum { REQ_GLOBGET = 30, REQ_GLOBPUT };
static long long g_globalTotal = -1; static int g_globalSending = 0; static u32 g_nextGlobal = 0;
static void GlobalTick() {
    u32 now = Now();
    if (now < g_nextGlobal || g_globalSending) return;
    g_nextGlobal = now + 60000;
    if (S.globalPend > 0) { g_globalSending = std::min(500, S.globalPend); P_Http(REQ_GLOBPUT, "POST", "/api/global", std::to_string(g_globalSending), false); }
    else P_Http(REQ_GLOBGET, "GET", "/api/global", "", false);
}
static void GlobalDone(int req, int status, const std::string& body) {
    if (status == 200) { long long v = atoll(body.c_str()); if (v >= 0) g_globalTotal = v; if (req == REQ_GLOBPUT) S.globalPend = std::max(0, S.globalPend - g_globalSending); }
    g_globalSending = 0;
}
static std::wstring Commas(long long v) {
    std::wstring d = WF(L"%lld", v), o; int n = (int)d.size();
    for (int i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) o += L','; o += d[i]; }
    return o;
}
static long long NextGoal(long long v) {
    for (long long p = 1000; ; p *= 10) for (int m : { 1, 2, 5 }) if (p * m > v) return p * m;
}
// ================================================================ 帳號（帳號密碼登入，進度存在雲端；底下還是用 12 位數的雲端存檔編號）
enum { REQ_ACC_REG = 6, REQ_ACC_LOGIN, REQ_ACC_PIN, REQ_ACC_REDEEM, REQ_CODE };
enum Form { FORM_NONE, FORM_LOGIN, FORM_REG, FORM_NAME, FORM_CODE };
static Form g_form = FORM_NONE;
static std::wstring g_fv[2]; static int g_ff = 0; static bool g_fShift = false;
static std::string g_pendingAcct, g_pin; static bool g_linkAcct = false; static u32 g_pinUntil = 0;
static const char* KB_ROWS[4] = { "1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm" };
static void FormOpen(Form f) {
    g_form = f; g_fv[0].clear(); g_fv[1].clear(); g_ff = 0; g_fShift = false;
    if (f == FORM_NAME) g_fv[0] = FromUtf8(S.nickName);
}
static int FormMax(int f) { return g_form == FORM_NAME ? 8 : g_form == FORM_CODE ? 20 : f == 0 ? 16 : 32; }
static bool OneField() { return g_form == FORM_NAME || g_form == FORM_CODE; }
static bool BadName(const std::wstring& n) {
    static const wchar_t* BAD[] = { L"fuck", L"shit", L"bitch", L"dick", L"cunt", L"nigg", L"porn", L"sex", L"幹你", L"操你", L"靠北", L"靠杯", L"雞掰", L"機掰", L"屌", L"白癡", L"白痴", L"智障", L"去死", L"婊", L"屄", L"他媽", L"你媽", L"垃圾人" };
    std::wstring l = n; for (auto& ch : l) if (ch >= L'A' && ch <= L'Z') ch += 32;
    for (auto w : BAD) if (l.find(w) != std::wstring::npos) return true;
    return false;
}
static void FormSubmit();
static void FormType(unsigned ch) {
    if (g_form == FORM_NONE) return;
    if (ch == 8) { if (!g_fv[g_ff].empty()) g_fv[g_ff].pop_back(); return; }
    if (ch == 9) { if (!OneField()) g_ff ^= 1; return; }
    if (ch == 13) { if (!OneField() && g_ff == 0) g_ff = 1; else FormSubmit(); return; }
    if (g_form == FORM_CODE && ch >= 'a' && ch <= 'z') ch -= 32;   // 兌換碼一律大寫
    else if (g_form != FORM_NAME && g_ff == 0 && ch >= 'A' && ch <= 'Z') ch += 32;   // 帳號一律小寫
    bool ok;
    if (g_form == FORM_CODE) ok = (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    else if (g_form == FORM_NAME) ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || (ch >= 0x4E00 && ch <= 0x9FFF);
    else if (g_ff == 0) ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
    else ok = ch >= 0x21 && ch <= 0x7E;
    if (!ok || (int)g_fv[g_ff].size() >= FormMax(g_ff)) return;
    g_fv[g_ff] += (wchar_t)ch;
}
static std::string RedeemWho() { return S.syncCode.empty() ? "d" + std::to_string(RankId()) : "a" + S.syncCode; }
static void FormSubmit() {
    if (g_form == FORM_CODE) {
        if (g_syncBusy) return;
        std::string code = Utf8(g_fv[0]);
        if (code.size() < 3) { Toast(L"請輸入兌換碼"); P_Beep(2); return; }
        if (code == "MORE" || code == "LESS") {   // 垃圾超多模式開關（不用連網）
            bool on = code == "MORE";
            if (on == (S.more != 0)) { Toast(on ? L"已經是垃圾超多模式了（輸入 LESS 恢復）" : L"現在就是一般模式"); g_form = FORM_NONE; g_ov = OV_NONE; return; }
            S.more = on ? 1 : 0;
            if (!on) {   // 恢復一般：沙灘留 50 個
                if ((int)g_trash.size() > BEACH_MAX) g_trash.resize(BEACH_MAX);
                if ((int)g_casualBackup.size() > BEACH_MAX) g_casualBackup.resize(BEACH_MAX);
            }
            g_form = FORM_NONE; g_ov = OV_NONE; SaveNow(); P_Beep(1);
            P_Popup(on ? L"垃圾超多模式開啟！沙灘最多 10000 個、每 0.001 秒沖上一個、螃蟹變多；每 10 件垃圾 2 元，流走不扣錢。輸入 LESS 恢復"
                       : L"已恢復一般模式：沙灘最多 50 個、垃圾原本的價錢");
            return;
        }
        g_syncBusy = true;
        P_Http(REQ_CODE, "POST", "/api/redeem", code + "\n" + RedeemWho(), false);
        return;
    }
    if (g_form == FORM_NAME) {
        std::wstring n = g_fv[0];
        if (!n.empty() && BadName(n)) { Toast(L"這個名字不能用，換一個吧"); P_Beep(2); return; }
        S.nickName = Utf8(n); g_form = FORM_NONE; SaveNow();
        if (S.bestTA > 0 || S.bestSurvSec > 0 || S.bestSort > 0) RankChanged(2);
        else Toast(std::wstring(L"新名字：") + Nick() + L"（打完一場就會上榜）", 3000);
        g_ov = OV_RANK; RankFetch();
        return;
    }
    if (g_syncBusy) return;
    std::string user = Utf8(g_fv[0]), pass = Utf8(g_fv[1]);
    if (user.size() < 3) { Toast(L"帳號至少要 3 個字（英文小寫、數字、_）"); P_Beep(2); g_ff = 0; return; }
    if (pass.size() < 6) { Toast(L"密碼至少要 6 個字"); P_Beep(2); g_ff = 1; return; }
    g_pendingAcct = user; g_syncBusy = true;
    if (g_form == FORM_REG) P_Http(REQ_ACC_REG, "POST", "/api/account?a=register", user + "\n" + pass + "\n" + S.syncCode, false);
    else P_Http(REQ_ACC_LOGIN, "POST", "/api/account?a=login", user + "\n" + pass, false);
}
static void SpawnTrashN(int n);
static void Logout() {
    if (g_syncDirty || g_syncDirtyFlag) SendPush(false);   // 最後的進度先送上去
    SaveData keep = S;
    S = SaveData();
    S.winx = keep.winx; S.winy = keep.winy; S.sizeLevel = keep.sizeLevel; S.zmode = keep.zmode;
    S.mute = keep.mute; S.musicOff = keep.musicOff; S.autoCasual = keep.autoCasual; S.devId = keep.devId;
    g_trash.clear(); g_casualBackup.clear(); g_bagSkin = 0;
    SpawnTrashN(8);
    if (!g_customBg) GenBeach(0);
    g_pin.clear(); g_syncStatus = L""; g_form = FORM_NONE;
    SaveNow();
    Toast(L"已登出，進度還保存在帳號裡", 3000);
}
static void AccountDone(int req, int status, const std::string& body) {
    g_syncBusy = false;
    if (status <= 0) { Toast(L"連不上伺服器，請檢查網路"); P_Beep(2); return; }
    if (status == 503) { Toast(L"伺服器還沒設定好帳號功能"); return; }
    std::string b = body; while (!b.empty() && (b.back() == '\n' || b.back() == '\r')) b.pop_back();
    switch (req) {
    case REQ_ACC_REG:
        if (status == 200 && b.size() == 12) {
            S.acct = g_pendingAcct;
            if (b != S.syncCode) { S.syncCode = b; S.syncSeen = 0; }
            g_form = FORM_NONE; SaveNow(); g_syncDirty = true; SendPush(false);
            Toast(L"註冊成功！進度已經存到帳號 " + FromUtf8(S.acct), 3500); P_Beep(1);
        } else if (status == 409) { Toast(L"這個帳號已經有人用了，換一個吧"); P_Beep(2); }
        else if (status == 400) { Toast(L"帳號或密碼的格式不對"); P_Beep(2); }
        else Toast(WF(L"註冊失敗（%d）", status));
        break;
    case REQ_ACC_LOGIN:
        if (status == 200 && b.size() == 12) {
            g_pendingCode = b; g_linkAcct = true; g_syncBusy = true;
            P_Http(REQ_LINK, "GET", "/api/sync?code=" + b, "", false);
        } else if (status == 429) { Toast(L"密碼錯太多次，請 5 分鐘後再試"); P_Beep(2); }
        else if (status == 401) { Toast(L"帳號或密碼錯誤"); P_Beep(2); }
        else Toast(WF(L"登入失敗（%d）", status));
        break;
    case REQ_ACC_PIN:
        if (status == 200 && b.size() == 8) { g_pin = b; g_pinUntil = Now() + 600000; P_Beep(0); }
        else Toast(WF(L"拿連結碼失敗（%d）", status));
        break;
    case REQ_CODE: {
        if (status == 200) {
            int money = atoi(b.c_str()); size_t t = b.find('\t'); int xp = t == std::string::npos ? 0 : atoi(b.c_str() + t + 1);
            size_t t2 = t == std::string::npos ? t : b.find('\t', t + 1);
            std::wstring note = t2 == std::string::npos ? std::wstring() : FromUtf8(b.substr(t2 + 1));
            S.money += money; if (xp > 0) AddXp(xp);
            g_form = FORM_NONE; g_ov = OV_NONE; g_dirty = true; g_syncDirty = true; SaveNow();
            std::wstring msg = L"兌換成功！";
            if (money) msg += WF(L" +$%d", money);
            if (xp) msg += WF(L" +%d 經驗", xp);
            if (!note.empty()) msg += L"　" + note;
            P_Popup(msg); Toast(msg, 4000); P_Beep(1);
        } else if (status == 404) { Toast(L"沒有這個兌換碼，檢查一下有沒有打錯"); P_Beep(2); }
        else if (status == 409) { Toast(L"你已經兌換過這個兌換碼了"); P_Beep(2); }
        else if (status == 410) { Toast(L"這個兌換碼已經過期或被兌換完了"); P_Beep(2); }
        else if (status == 429) { Toast(L"試太多次了，請等一下再試"); P_Beep(2); }
        else Toast(WF(L"兌換失敗（%d）", status));
        break;
    }
    case REQ_ACC_REDEEM: {
        size_t nl = b.find('\n');
        if (status == 200 && nl != std::string::npos && b.size() - nl - 1 == 12) {
            g_pendingAcct = b.substr(0, nl); g_pendingCode = b.substr(nl + 1); g_linkAcct = true; g_syncBusy = true;
            P_Http(REQ_LINK, "GET", "/api/sync?code=" + g_pendingCode, "", false);
        } else if (status == 404) { Toast(L"連結碼不對或已經過期，請重新拿一個"); P_Beep(2); }
        else Toast(WF(L"連結失敗（%d）", status));
        break;
    }
    }
}
static void AccountPin() {
    if (g_syncBusy || S.syncCode.empty()) return;
    g_syncBusy = true;
    P_Http(REQ_ACC_PIN, "POST", "/api/account?a=pin", S.syncCode, false);
}

static void Game_HttpDone(int req, int status, const std::string& body) {
    if (req >= REQ_GLOBGET) { GlobalDone(req, status, body); return; }
    if (req >= REQ_RANKGET) { RankDone(req, status, body); return; }
    if (req >= REQ_ACC_REG && req <= REQ_CODE) { AccountDone(req, status, body); return; }
    g_syncBusy = false;
    u32 now = Now();
    if (status <= 0) { g_syncStatus = L"連不上伺服器，稍後會再試"; g_nextSync = now + 60000; if (req == REQ_LINK || req == REQ_CREATE) Toast(L"連不上伺服器，請檢查網路"); g_linkAcct = false; return; }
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
            S.syncCode = g_pendingCode; S.syncSeen = upd;
            if (g_linkAcct) S.acct = g_pendingAcct;
            P_SaveFile(Serialize());
            g_syncEntering = false; g_syncOkAt = now; g_syncStatus = L"已同步"; g_nextSync = now + 30000;
            Toast(g_linkAcct ? L"登入成功！已載入帳號 " + FromUtf8(S.acct) + L" 的進度" : std::wstring(L"連結成功！已載入雲端上的進度"), 3500); P_Beep(1);
            if (g_linkAcct) g_form = FORM_NONE;
            g_linkAcct = false;
        } else if (status == 404 && g_linkAcct) {   // 帳號還沒有雲端進度：用這台裝置的
            S.syncCode = g_pendingCode; S.syncSeen = 0; S.acct = g_pendingAcct; g_linkAcct = false; g_form = FORM_NONE;
            SaveNow(); g_syncDirty = true; SendPush(false);
            Toast(L"登入成功！帳號 " + FromUtf8(S.acct) + L" 改用這台裝置的進度", 3500); P_Beep(1);
        } else if (status == 404) { Toast(L"找不到這個同步碼，請再確認"); P_Beep(2); }
        else Toast(WF(L"連結失敗（%d）", status));
        g_linkAcct = false;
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

// ================================================================ 打掃阿姨（掛機用：每 1.5 分鐘 $5000，自動撿休閒模式沙灘上的垃圾）
static const int AUNTIE_PRICE = 5000, AUNTIE_SEC = 90, AUNTIE_MAX_SEC = 3600;
struct Auntie { float x = 0, y = 0; bool on = false, flip = false, moving = false; u32 busyUntil = 0; } g_aunt;
static double g_auntAcc = 0;
static bool AuntieOn() { return (long long)time(nullptr) < S.auntieUntil; }
static void AuntieHire();
static std::wstring MinSec(int t) { return WF(L"%d:", t / 60) + (t % 60 < 10 ? L"0" : L"") + WF(L"%d", t % 60); }
static int AuntieLeft() { long long l = S.auntieUntil - (long long)time(nullptr); return l > 0 ? (int)l : 0; }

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
static const wchar_t* FACTS[20] = {
    L"寶特瓶在海裡估計要好幾百年才會分解。", L"海龜常把塑膠袋誤認成水母吃下去。", L"海洋產生了地球上大約一半的氧氣。",
    L"鋁罐可以一再回收，品質幾乎不會變差。", L"玻璃瓶也可以一直回收再利用。", L"海裡的塑膠會碎成很小的「塑膠微粒」。",
    L"被丟掉的漁網叫「幽靈漁網」，會一直纏住海洋生物。", L"太平洋上有一大片漂浮垃圾聚集區，叫「太平洋垃圾帶」。",
    L"寄居蟹找不到殼時，有時會躲進瓶蓋或垃圾裡。", L"海鳥會誤吃塑膠碎片，還會餵給小鳥。", L"地球表面大約 71% 被海洋覆蓋。",
    L"藍鯨是地球上已知最大的動物。", L"珊瑚其實是動物，不是植物。", L"海星可以長回斷掉的手臂。",
    L"自備水壺和購物袋，就能少用很多一次性塑膠。", L"菸蒂是淨灘時最常撿到的垃圾之一。", L"海洋的平均深度大約 3,700 公尺。",
    L"海豚睡覺時，一次只讓半邊大腦休息。", L"紅樹林和海草床能吸收並儲存大量的碳。", L"撿起一個垃圾，就少一個漂進大海。",
};
static int FactCount() { int n = 0; for (int i = 0; i < 20; i++) n += (S.facts >> i) & 1; return n; }
static void GetBag() {
    if (S.hasBag) { Toast(L"永遠只能有一個袋子喔！"); return; }
    S.hasBag = true; S.bagCount = 0; S.bagValue = 0; g_dirty = true; g_bagShakeT = Now();
    Toast(L"拿到新的垃圾袋！點垃圾把它裝進去");
}
static void Discard() {
    if (!S.hasBag || S.bagCount == 0) { Toast(L"袋子是空的，先撿點垃圾吧"); return; }
    bool full = S.bagCount >= S.capacity;
    float mult = (1.f + 0.1f * S.upValue + (S.bagSkin == 4 ? 0.05f : 0.f)) * (full ? 1.2f : 1.f);
    int reward = MoreOn() ? S.bagValue : std::max(1, (int)lroundf(S.bagValue * mult));   // 超多模式：10 件 2 元，不加成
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
    bool fever = now < g_feverUntil;
    int val = d.value * ((golden ? 2 : 1) + (fever ? 1 : 0));
    if (g_mode == GM_CASUAL && MoreOn()) {   // 垃圾超多模式：每 10 件 2 元（每 5 件 1 元），沒有連擊、漂流瓶獎金、任務
        S.moreN++;
        S.bagCount++; S.bagValue += (S.moreN % 5 == 0) ? 1 : 0;
        if (g_flies.size() < 40) g_flies.push_back({ t.type, t.lying, t.flip, cx, cy, now });
        if (!byAuto && g_parts.size() < 400) Burst(cx, cy, 0xffffff, 3);
        if (!byAuto && (S.moreN & 3) == 0) P_Beep(3);
        if (S.found[t.type] == 0) Float(cx, cy - 14, std::wstring(L"圖鑑新增：") + d.name, 0x9fffb0, F_SMALL);
        S.found[t.type]++;
        S.picked++;
        if (S.moreN % 10 == 0) { S.globalPend++; AddXp(1); }
        if (S.bagCount >= S.capacity && !byAuto) Toast(L"裝滿了！拖到資源回收筒丟掉（現在丟也可以）", 3000);
        g_dirty = true;
        return;
    }
    if (!byAuto) {
        g_combo = (now - g_lastPickT <= 1200) ? g_combo + 1 : 1;
        g_lastPickT = now;
        if (g_combo > S.bestCombo) S.bestCombo = g_combo;
        QuestEvent(Q_COMBO, g_combo);
        if (g_combo % 15 == 0) {
            g_feverUntil = now + 8000; S.fevers++;
            Toast(L"狂熱時間！8 秒內價值 x2", 2500); P_Beep(1);
        }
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
        int fi = rand() % 20;
        if (FactCount() < 20) { int k = rand() % (20 - FactCount()); for (int i = 0; i < 20; i++) if (!((S.facts >> i) & 1) && k-- == 0) { fi = i; break; } }
        bool isNew = !((S.facts >> fi) & 1); S.facts |= 1u << fi;
        P_Popup(std::wstring(isNew ? L"漂流瓶裡的新知識：" : L"漂流瓶：") + FACTS[fi] + WF(L" +$%d", bonus));
    }
    Burst(cx, cy, golden ? 0xffe14d : 0xffffff, byAuto ? 4 : 7);
    if (!byAuto && t.type != T_MSG) P_Beep(3);
    if (S.found[t.type] == 0) Float(cx, cy - 14, std::wstring(L"圖鑑新增：") + d.name, 0x9fffb0, F_SMALL);
    S.found[t.type]++;
    QuestEvent(Q_PICK, 1);
    if (d.rare) QuestEvent(Q_RARE, 1);
    S.picked++; S.globalPend++;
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
    g_holding = false; g_holdSel = false; g_sortRight = g_sortWrong = 0; g_feverUntil = 0;
    int init = m == GM_TA ? 25 : (m == GM_SORT ? 8 : 10);
    for (int i = 0; i < init; i++) SpawnTrash();
    Toast(m == GM_TA ? L"限時 60 秒！盡量撿，連擊有加分" : m == GM_SORT ? L"把垃圾拖進正確的回收桶（也可以先點垃圾再點桶子）" : L"別讓沙灘被淹沒！垃圾到 50 個就輸了", 3500);
}
static void LeaveRunToTitle() {
    g_holding = false; g_holdSel = false;
    if (g_mode != GM_CASUAL) { g_trash = g_casualBackup; g_crabs.clear(); g_gulls.clear(); }
    g_mode = GM_CASUAL; g_scene = SC_TITLE; g_ov = OV_NONE; g_paused = false;
}
static void EndRun(bool lost) {
    g_lost = lost;
    g_newBest = false;
    g_holding = false; g_holdSel = false;
    if (g_mode == GM_TA) {
        if (g_score > S.bestTA) { S.bestTA = g_score; g_newBest = true; }
        g_runReward = g_score / 3;
        QuestEvent(Q_TA, g_score);
        if (g_newBest) S.rankOk &= ~1u;
        RankChanged(1);
    } else if (g_mode == GM_SORT) {
        if (g_score > S.bestSort) { S.bestSort = g_score; g_newBest = true; }
        g_runReward = g_score / 3;
        QuestEvent(Q_SORT, g_score);
        if (g_newBest) S.rankOk &= ~4u;
        RankChanged(1);
    } else {
        int sec = (int)(g_runT / 1000);
        if (sec > S.bestSurvSec) { S.bestSurvSec = sec; g_newBest = true; }
        if (g_runPicked > S.bestSurvItems) S.bestSurvItems = g_runPicked;
        g_runReward = g_runPicked / 3 + sec / 5;
        QuestEvent(Q_SURV, sec);
        if (g_newBest) S.rankOk &= ~2u;
        RankChanged(1);
    }
    S.money += g_runReward; S.earned += g_runReward;
    QuestEvent(Q_EARN, g_runReward);
    g_scene = SC_RESULT; g_ov = OV_NONE;
    P_Beep(lost ? 2 : 0);
    CheckAch();
    SaveNow();
}
static void SortThrow(int bin) {
    Trash t = g_held; g_holding = false; g_holdSel = false;
    u32 now = Now();
    int bx = 14 + bin * 58 + 25;
    if (CAT[t.type] == bin) {
        g_combo = (now - g_lastPickT <= 2000) ? g_combo + 1 : 1; g_lastPickT = now;
        if (g_combo > S.bestCombo) S.bestCombo = g_combo;
        if (g_combo % 15 == 0) { g_feverUntil = now + 8000; S.fevers++; Toast(L"狂熱時間！8 秒內分數 x2", 2500); P_Beep(1); }
        int pts = (int)lroundf((2 + g_combo / 5) * FeverMult());
        g_score += pts; g_sortRight++; g_runPicked++;
        Float((float)bx, 106, WF(L"+%d 正確", pts), 0x9fffb0, F_SMALL);
        Burst((float)bx, 112, 0xffffff, 8); P_Beep(3);
        S.found[t.type]++; S.picked++; S.globalPend++; QuestEvent(Q_PICK, 1); AddXp(1);
    } else {
        g_score = std::max(0, g_score - 2); g_combo = 0; g_sortWrong++;
        Float((float)bx, 106, std::wstring(L"錯了！") + TD[t.type].name + L"是" + CAT_NAME[CAT[t.type]], 0xff7070, F_SMALL);
        P_Beep(2);
    }
    g_dirty = true;
}
static void PutBackHeld() { if (g_holding) { InsertTrash(g_held); g_holding = false; g_holdSel = false; } }
static void StartCasual() {
    if (g_mode != GM_CASUAL) { g_trash = g_casualBackup; g_mode = GM_CASUAL; }
    g_scene = SC_PLAY; g_ov = OV_NONE;
    while ((int)g_trash.size() < (int)CASUAL_MIN_ON_ENTER && SpawnTrash()) {}   // 一進沙灘就有東西撿
    if (!S.hasBag) Toast(BagKey() + L"拿垃圾袋，開始清沙灘！", 4000);
}
struct WheelPrize { const wchar_t* label; int money, xp, weight; u32 col; };
static const WheelPrize WHEEL[8] = {
    { L"$10", 10, 0, 20, 0x3a7bd5 }, { L"$20", 20, 0, 18, 0x2e9e4f }, { L"$30", 30, 0, 14, 0xe08a1e }, { L"$50", 50, 0, 10, 0x7a5cd6 },
    { L"$100", 100, 0, 5, 0xd64545 }, { L"$15", 15, 0, 18, 0x1e9aa8 }, { L"經驗+30", 0, 30, 12, 0x45526a }, { L"$200", 200, 0, 3, 0xd4a017 } };
static bool WheelReady() { return S.wheelDay != DayNum(time(nullptr)); }
static void WheelSpin() {
    if (g_wheelSpinning || !WheelReady()) return;
    int tot = 0; for (auto& w : WHEEL) tot += w.weight;
    int r = rand() % tot, i = 0;
    for (; i < 8; i++) { if (r < WHEEL[i].weight) break; r -= WHEEL[i].weight; }
    g_wheelPrize = i;
    float target = -(i * 45.f + 22.5f);
    g_wheelFrom = fmodf(g_wheelAngle, 360.f);
    float base = g_wheelFrom - 1440.f, d = fmodf(base - target, 360.f); if (d < 0) d += 360.f;
    g_wheelTo = base - d;   // 至少轉 4 圈，停在獎項上
    g_wheelSpinning = true; g_wheelT0 = Now();
    S.wheelDay = DayNum(time(nullptr)); SaveNow();
    P_Beep(3);
}
static void WheelUpdate() {
    if (!g_wheelSpinning) return;
    float u = std::min(1.f, (Now() - g_wheelT0) / 3500.f);
    float e = 1 - (1 - u) * (1 - u) * (1 - u);
    g_wheelAngle = g_wheelFrom + (g_wheelTo - g_wheelFrom) * e;
    if (u >= 1.f) {
        g_wheelSpinning = false;
        const WheelPrize& p = WHEEL[g_wheelPrize];
        if (p.money) { S.money += p.money; S.earned += p.money; QuestEvent(Q_EARN, p.money); }
        if (p.xp) AddXp(p.xp);
        P_Popup(std::wstring(L"轉盤獎勵：") + p.label + L"！");
        P_Beep(0); SaveNow(); CheckAch();
    }
}
static void FinishLoading() {
    g_scene = S.autoCasual ? SC_PLAY : SC_TITLE;
    if (g_scene == SC_PLAY) StartCasual();
    DailyBonus();
    EnsureQuests();
    g_nextEvent = Now() + 30000 + rand() % 30000;
    g_nextSpecial = Now() + 15000 + rand() % 20000;
}
#include "room_game.h"
static void OnButton(int id) {
    if (RoomOnButton(id)) return;
    switch (id) {
    case B_SHOP: g_ov = OV_SHOP; if (g_mode != GM_CASUAL && g_scene == SC_PLAY) g_paused = true; break;
    case B_STATS: g_ov = OV_STATS; break;
    case B_HELP: g_ov = OV_HELP; break;
    case B_CLOSE: if (g_ov == OV_WHEEL && g_wheelSpinning) break; g_form = FORM_NONE; if (g_ov == OV_NICK) { g_ov = OV_RANK; break; } g_ov = OV_NONE; g_paused = false; break;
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
    case B_SYNC: if (P_IsDemo()) { g_ov = OV_NONE; DemoLocked(L"雲端同步"); break; } g_ov = OV_SYNC; g_syncEntering = false; g_syncEntry.clear(); g_form = FORM_NONE; break;
    case B_ACC_LOGIN: FormOpen(FORM_LOGIN); break;
    case B_ACC_REG: FormOpen(FORM_REG); break;
    case B_ACC_OUT: Logout(); break;
    case B_ACC_PIN: AccountPin(); break;
    case B_FORM_OK: FormSubmit(); break;
    case B_FORM_BACK: if (g_form == FORM_CODE) g_ov = OV_SETTINGS; g_form = FORM_NONE; break;
    case B_CODE: g_ov = OV_SYNC; FormOpen(FORM_CODE); break;
    case B_FORM_TAB: g_ff ^= 1; break;
    case B_FORM_F0: case B_FORM_F1: g_ff = id - B_FORM_F0; break;
    case B_FORM_SHIFT: g_fShift = !g_fShift; break;
    case B_FORM_DEL: FormType(8); break;
    case B_NCUSTOM: FormOpen(FORM_NAME); break;
    case B_TAB2: g_shopTab = 2; break;
    case B_AUNTIE: AuntieHire(); break;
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
    case B_M_SORT: StartRun(GM_SORT); if (DemoOver()) g_ov = OV_DEMOEND; break;
    case B_WHEEL: g_ov = OV_WHEEL; break;
    case B_SPIN: WheelSpin(); break;
    case B_RANK: g_ov = OV_RANK; RankFetch(); break;
    case B_RB0: case B_RB1: case B_RB2: g_rankBoard = id - B_RB0; RankFetch(); break;
    case B_NICK: Nick(); g_pickA = S.nickA; g_pickB = S.nickB; g_ov = OV_NICK; break;
    case B_NA0: case B_NA1: case B_NA2: case B_NA3: case B_NA4: case B_NA5: case B_NA6: case B_NA7: g_pickA = id - B_NA0; P_Beep(3); break;
    case B_NB0: case B_NB1: case B_NB2: case B_NB3: case B_NB4: case B_NB5: case B_NB6: case B_NB7: g_pickB = id - B_NB0; P_Beep(3); break;
    case B_NRAND: g_pickA = rand() % 8; g_pickB = rand() % 8; P_Beep(3); break;
    case B_NOK:
        if (g_pickA != S.nickA || g_pickB != S.nickB || !S.nickName.empty()) {
            S.nickA = g_pickA; S.nickB = g_pickB; S.nickName.clear(); SaveNow();
            bool any = S.bestTA > 0 || S.bestSurvSec > 0 || S.bestSort > 0;
            if (any) RankChanged(2); else Toast(std::wstring(L"新名字：") + Nick() + L"（打完一場就會上榜）", 3000);
        }
        g_ov = OV_RANK; RankFetch(); break;
    case B_TAB0: case B_TAB1: g_shopTab = id - B_TAB0; break;
    case B_STAB0: case B_STAB1: case B_STAB2: g_statTab = id - B_STAB0; break;
    case B_BTAB0: case B_BTAB1: g_bookTab = id - B_BTAB0; break;
    case B_FPREV: g_factPage = 0; break;
    case B_FNEXT: g_factPage = 1; break;
    case B_SKIN0: case B_SKIN1: case B_SKIN2: case B_SKIN3: case B_SKIN4: {
        int k = id - B_SKIN0;
        if (P_IsDemo() && k > 0) { g_ov = OV_NONE; DemoLocked(L"袋子外觀"); break; }
        if (!(S.skinsOwned & (1u << k))) {
            if (S.money < SKINS[k].price) { P_Beep(2); break; }
            S.money -= SKINS[k].price; S.skinsOwned |= 1u << k; P_Beep(0);
        }
        S.bagSkin = k; g_bagSkin = k; SaveNow(); break;
    }
    case B_AGAIN: if (P_IsDemo() && g_mode == GM_SURV) break; PutBackHeld(); StartRun(g_mode); if (DemoOver()) g_ov = OV_DEMOEND; break;
    case B_DL: P_OpenUrl("/download"); break;
    case B_TITLE: LeaveRunToTitle(); break;
    default:
        if (id >= B_BUY0 && id <= B_BUY5) Buy(id - B_BUY0);
        else if (id >= B_KEY0 && id <= B_KEY9 && g_syncEntry.size() < 12) g_syncEntry += (char)('0' + id - B_KEY0);
        else if (id >= B_CH0 && id < B_CH0 + 40) {
            int r = (id - B_CH0) / 10, i = (id - B_CH0) % 10;
            if (i < (int)strlen(KB_ROWS[r])) { char ch = KB_ROWS[r][i]; if (g_fShift && ch >= 'a' && ch <= 'z') ch -= 32; FormType((unsigned char)ch); }
        }
        break;
    }
}

// ================================================================ 打掃阿姨的動作
static void AuntieHire() {
    if (P_IsDemo()) { DemoLocked(L"打掃阿姨"); return; }
    long long now = (long long)time(nullptr), base = std::max(now, S.auntieUntil);
    if (base + AUNTIE_SEC - now > AUNTIE_MAX_SEC) { Toast(L"最多一次先請 1 小時"); P_Beep(2); return; }
    if (S.money < AUNTIE_PRICE) { Toast(WF(L"錢不夠！需要 $%d", AUNTIE_PRICE)); P_Beep(2); return; }
    S.money -= AUNTIE_PRICE; S.auntieUntil = base + AUNTIE_SEC;
    P_Beep(1); SaveNow();
    Toast(L"打掃阿姨上工了！她會在休閒模式的沙灘幫你撿垃圾", 3500);
}
static void AuntiePick(const Trash& t) {
    const TrashDef& d = TD[t.type];
    int w = SprW(d.spr, t.lying), h = SprH(d.spr, t.lying);
    float cx = t.x + w / 2.f, cy = t.y + h / 2.f;
    g_auntAcc += d.value * (Now() < g_goldenUntil ? 2 : 1) * (1.0 + 0.1 * S.upValue);
    int r = (int)g_auntAcc; g_auntAcc -= r;
    if (r > 0) { S.money += r; S.earned += r; QuestEvent(Q_EARN, r); Float(cx, cy - 10, WF(L"+$%d", r), 0xffe25a, F_SMALL); }
    if (t.type == T_MSG) S.msgBottles++;
    Burst(cx, cy, 0xffffff, 4);
    S.found[t.type]++; S.picked++; S.globalPend++;
    QuestEvent(Q_PICK, 1); if (d.rare) QuestEvent(Q_RARE, 1);
    AddXp(d.xp); g_dirty = true; CheckAch();
}
static void AuntieUpdate(float fdt) {
    if (!g_aunt.on) { g_aunt.on = true; g_aunt.x = (float)CASUAL_MAX_X - 12; g_aunt.y = 132; }
    g_aunt.moving = false;
    if (Now() < g_aunt.busyUntil) return;
    int best = -1; float bd = 1e9f, tx = 0, ty = 0;
    for (int i = 0; i < (int)g_trash.size(); i++) {   // 走去最近的垃圾
        const Trash& t = g_trash[i];
        float cx = t.x + SprW(TD[t.type].spr, t.lying) / 2.f, cy = (float)t.y + SprH(TD[t.type].spr, t.lying);
        float dd = (cx - g_aunt.x) * (cx - g_aunt.x) + (cy - g_aunt.y) * (cy - g_aunt.y);
        if (dd < bd) { bd = dd; best = i; tx = cx; ty = cy; }
    }
    if (best < 0) return;
    float dx = tx - g_aunt.x, dy = ty - g_aunt.y, dist = sqrtf(dx * dx + dy * dy), step = 40.f * fdt;
    if (dist <= step + 2) {
        Trash t = g_trash[best]; g_trash.erase(g_trash.begin() + best);
        AuntiePick(t); g_aunt.busyUntil = Now() + 400;
        return;
    }
    g_aunt.x += dx / dist * step; g_aunt.y += dy / dist * step; g_aunt.flip = dx < 0; g_aunt.moving = true;
}

// ================================================================ 輸入
// 回傳 1 = 點到空白背景（平台可以拖移視窗）
static int Game_MouseDown(float lx, float ly) {
    g_mx = lx; g_my = ly; g_downX = lx; g_downY = ly;
    if (g_scene == SC_LOADING) return 0;
    int b = HitBtn(lx, ly);
    if (b >= 0) { g_pressBtn = b; return 0; }
    if (g_ov != OV_NONE) return 0;
    if (g_scene == SC_ROOM) { RoomClick(lx, ly); return 0; }
    if (g_scene != SC_PLAY) return 1;
    u32 now = Now();
    if (g_mode == GM_CASUAL && S.hasBag) {
        if (lx >= BAG_CX - 15 && lx < BAG_CX + 15 && ly >= g_bagTop - 2 && ly < BAG_BOTTOM + 2) { g_drag = DR_BAGPRESS; return 0; }
    }
    if (g_paused) return 0;
    if (g_mode == GM_SORT) {
        int bin = SortBinAt(lx, ly);
        if (g_holdSel) {
            if (bin >= 0) { SortThrow(bin); return 0; }
            PutBackHeld();
        }
        if (bin >= 0) { Toast(L"先點一個垃圾，再點桶子（或直接拖過去）"); return 0; }
        int i = HitTrash(lx, ly);
        if (i >= 0) { g_held = g_trash[i]; g_trash.erase(g_trash.begin() + i); g_holding = true; g_holdSel = false; g_heldX = lx; g_heldY = ly; }
        return 0;
    }
    if (g_mode == GM_CASUAL) {
        for (size_t i = 0; i < g_specials.size(); i++) {
            Special& p = g_specials[i]; float px, py;
            if (!SpecialPos(p, now, px, py)) continue;
            float cx = p.kind == SPC_BARREL ? px + 4 : p.kind == SPC_GIFT ? px + 4 : p.kind == SPC_DOLPHIN ? px + 6 : px, cy = p.kind == SPC_DOLPHIN ? py + 3 : py + (p.kind == SPC_STAR ? 0 : 5);
            float rr = p.kind == SPC_STAR ? 11 : p.kind == SPC_DOLPHIN ? 10 : 8;
            if (fabsf(lx - cx) > rr || fabsf(ly - cy) > rr) continue;
            int reward = 0; std::wstring msg;
            if (p.kind == SPC_BARREL) {
                p.hits++; P_Beep(3);
                for (int k = 0; k < 4; k++) g_parts.push_back({ cx, cy + 4, (float)(rand() % 30 - 15), (float)(-10 - rand() % 15), 0xc9a465, now, 400 });
                if (p.hits < 8) { Float(cx, cy - 10, WF(L"拖！%d/8", p.hits), 0xffffff, F_SMALL); return 0; }
                reward = 40; S.barrels++; msg = L"把油桶拖走了！";
            } else if (p.kind == SPC_DOLPHIN) { reward = 15; S.dolphins++; msg = L"海豚跟你打招呼！"; }
            else if (p.kind == SPC_STAR) { reward = 20; S.stars++; msg = L"許了一個願望！"; }
            else { reward = 10 + rand() % 21; S.gifts++; msg = L"打開聖誕禮物！"; }
            S.money += reward; S.earned += reward; QuestEvent(Q_EARN, reward); QuestEvent(Q_EVENT, 1); AddXp(3);
            for (int k = 0; k < 12; k++) g_parts.push_back({ cx, cy, (float)(rand() % 60 - 30), (float)(-25 - rand() % 30), (k & 1) ? 0xffd23au : 0xffffffu, now, 800 });
            Float(cx, cy - 10, msg + WF(L" +$%d", reward), 0xffe25a, F_HUD);
            P_Beep(0); g_specials.erase(g_specials.begin() + i); CheckAch(); g_dirty = true;
            return 0;
        }
    }
    if (g_mode == GM_CASUAL && g_treasure.on && fabsf(lx - g_treasure.x) < 8 && fabsf(ly - g_treasure.y) < 8) {
        g_treasure.hits++;
        for (int k = 0; k < 6; k++) g_parts.push_back({ (float)g_treasure.x, (float)g_treasure.y, (float)(rand() % 40 - 20), (float)(-20 - rand() % 25), 0xc9a465, now, 500 });
        P_Beep(3);
        if (g_treasure.hits >= 5) {
            g_treasure.on = false;
            int r = 30 + rand() % 71; S.money += r; S.earned += r; S.chests++; QuestEvent(Q_EVENT, 1);
            QuestEvent(Q_EARN, r);
            for (int k = 0; k < 14; k++) g_parts.push_back({ (float)g_treasure.x, (float)g_treasure.y - 4, (float)(rand() % 60 - 30), (float)(-30 - rand() % 30), 0xffd23a, now, 900 });
            Float((float)g_treasure.x, (float)g_treasure.y - 10, WF(L"寶箱 +$%d", r), 0xffe25a, F_HUD);
            P_Popup(WF(L"挖到寶箱！+$%d", r)); P_Beep(0); CheckAch(); g_dirty = true;
        } else Float((float)g_treasure.x, (float)g_treasure.y - 8, WF(L"挖！%d/5", g_treasure.hits), 0xffffff, F_SMALL);
        return 0;
    }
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
    RoomMouseMove(lx, ly);
    if (g_drag == DR_BAGPRESS && fabsf(lx - g_downX) + fabsf(ly - g_downY) > 3) {
        if (S.bagCount == 0) { Toast(L"袋子是空的，先撿點垃圾吧"); g_drag = DR_NONE; return; }
        if (P_Fullscreen()) { g_drag = DR_BAG_GAME; }
        else { g_drag = DR_BAG_DESK; P_BeginGhost(); }
    }
    if (g_drag == DR_BAG_DESK) P_MoveGhost();
    if (g_drag == DR_BAG_GAME) { g_dragX = lx; g_dragY = ly; }
    if (g_holding && !g_holdSel) { g_heldX = lx; g_heldY = ly; }
}
static bool OverGameBin(float lx, float ly) { return lx >= BIN_X0 - 4 && lx < BIN_X1 + 4 && ly >= BIN_BOTTOM - 26 && ly < BIN_BOTTOM + 3; }
static void Game_MouseUp(float lx, float ly) {
    if (g_pressBtn >= 0) { int id = g_pressBtn; g_pressBtn = -1; if (HitBtn(lx, ly) == id) OnButton(id); return; }
    if (g_holding && !g_holdSel) {
        int bin = SortBinAt(lx, ly);
        if (bin >= 0) SortThrow(bin);
        else if (fabsf(lx - g_downX) + fabsf(ly - g_downY) < 4) g_holdSel = true;   // 點一下：選起來，再點桶子
        else PutBackHeld();
        return;
    }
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
static void Game_CancelDrag() { g_drag = DR_NONE; g_pressBtn = -1; if (g_holding && !g_holdSel) PutBackHeld(); }
static bool Game_WantsHand(float lx, float ly) {
    if (g_drag == DR_BAG_DESK || g_drag == DR_BAG_GAME) return true;
    if (HitBtn(lx, ly) >= 0) return true;
    if (g_scene != SC_PLAY || g_ov != OV_NONE) return false;
    if (g_mode == GM_CASUAL && S.hasBag && lx >= BAG_CX - 15 && lx < BAG_CX + 15 && ly >= g_bagTop - 2 && ly < BAG_BOTTOM + 2) return true;
    if (g_mode == GM_SORT && (g_holding || SortBinAt(lx, ly) >= 0)) return true;
    if (g_mode == GM_CASUAL && g_treasure.on && fabsf(lx - g_treasure.x) < 8 && fabsf(ly - g_treasure.y) < 8) return true;
    if (g_mode == GM_CASUAL) for (auto& p : g_specials) { float px, py; if (SpecialPos(p, Now(), px, py) && fabsf(lx - px - 4) < 10 && fabsf(ly - py - 4) < 10) return true; }
    return HitTrash(lx, ly) >= 0;
}
// 打字（電腦鍵盤、輸入法）：只有在登入／註冊／取名字的畫面才有用
static void Game_Char(unsigned ch) { if (g_form != FORM_NONE) FormType(ch); else if (P_IsWeb()) RoomKey((int)ch); }
static void Game_Key(int key) {   // 27 = Esc, 'P' = pause, 數字/Backspace/Enter 用在同步碼
    if (g_ov == OV_DEMOEND) return;
    if (g_form == FORM_NONE && (!P_IsWeb() || key == 8 || key == 13 || key == 27) && RoomKey(key)) return;
    if (g_form != FORM_NONE) {
        if (key == 27) { g_form = FORM_NONE; return; }
        if (key == 8 || key == 9 || key == 13) { FormType((unsigned)key); return; }
        if (key >= '0' && key <= '9') { FormType((unsigned)key); return; }
        return;
    }
    if (g_ov == OV_SYNC && g_syncEntering) {
        if (key >= '0' && key <= '9') { if (g_syncEntry.size() < 12) g_syncEntry += (char)key; return; }
        if (key == 8) { if (!g_syncEntry.empty()) g_syncEntry.pop_back(); return; }
        if (key == 13) { SyncLink(); return; }
    }
    if (key == 27) {
        if (g_ov == OV_WHEEL && g_wheelSpinning) return;
        if (g_ov == OV_NICK) { g_ov = OV_RANK; return; }
        if (g_ov != OV_NONE && g_ov != OV_PAUSE) { g_ov = OV_NONE; return; }
        if (g_scene == SC_PLAY && g_mode != GM_CASUAL) { g_ov = g_ov == OV_PAUSE ? OV_NONE : OV_PAUSE; return; }
        if (P_Fullscreen()) { P_ToggleFullscreen(); return; }
        if (g_scene == SC_PLAY || g_scene == SC_RESULT) LeaveRunToTitle();
    }
    if (key == 'P' && g_scene == SC_PLAY && (g_ov == OV_NONE || g_ov == OV_PAUSE)) g_ov = g_ov == OV_PAUSE ? OV_NONE : OV_PAUSE;
}

// ================================================================ 漂流 / 主題
static void LoseToSea(const Trash& t) {
    if (MoreOn()) return;   // 垃圾超多模式：流走不扣錢（不然一下就破產了）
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
    GlobalTick();
    if (g_scene != SC_LOADING) RankTick();
    RoomUpdate();
    WheelUpdate();
    { static u32 lastX = 0; if (lastX == 0 || now - lastX > 5000) { lastX = now ? now : 1; g_xmas = LocalTm(time(nullptr))->tm_mon == 11; } }
    if (g_scene == SC_LOADING) { if (now - g_loadT0 >= LOAD_MS) FinishLoading(); return; }

    if (now - g_lastThemeCheck > 30000 || g_lastThemeCheck == 0) { g_lastThemeCheck = now; AutoTheme(); }
    g_musicTrack = (g_scene == SC_PLAY || g_scene == SC_RESULT) && g_mode != GM_CASUAL ? 1 : (g_xmas ? 3 : g_themeIdx == 2 ? 2 : 0);
    if (P_IsDemo() && g_scene == SC_PLAY && g_ov == OV_NONE && g_visible && !g_paused) {
        g_demoPlayMs += std::min<u32>(dt, 1000);
        if (DemoOver()) { g_ov = OV_DEMOEND; SaveNow(); }
    }
    bool frozen = false;
    bool auntOn = AuntieOn();
    { static bool wasOn = false; if (wasOn && !auntOn) { g_aunt.on = false; P_Popup(L"打掃阿姨下班了！想再請她，到商店的「阿姨」"); } wasOn = auntOn; }
    bool casualSim = g_mode == GM_CASUAL && ((g_scene == SC_PLAY && g_ov == OV_NONE && g_visible) || (auntOn && (g_scene == SC_PLAY || g_scene == SC_TITLE)));
    if (casualSim) {
        u32 d = std::min<u32>(dt, 1000);
        g_casualAcc += d;
        for (;;) {   // 沙灘垃圾少的時候沖得更快；超多模式每 0.001 秒一個
            u32 iv = MoreOn() ? MORE_SPAWN_MS : (int)g_trash.size() < (int)CASUAL_FAST_BELOW ? CASUAL_FAST_MS : CASUAL_SPAWN_MS;
            if (g_casualAcc < iv) break;
            g_casualAcc -= iv;
            if (!SpawnTrash()) { if (MoreOn()) g_casualAcc = 0; if (MoreOn()) break; }
        }
        // 超多模式：螃蟹變多
        if (MoreOn() && g_scene == SC_PLAY && g_ov == OV_NONE && now >= g_nextCrabT && g_crabs.size() < 14) {
            g_crabs.push_back({ 20.f + rand() % 150, 90.f + rand() % 40, (rand() & 1) ? 1 : -1, now, false });
            g_nextCrabT = now + 2500 + rand() % 3500;
        }
        if (auntOn) AuntieUpdate(d / 1000.f);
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
            int r = rand() % 100, crabW = std::max(8, 22 - S.upLuck * 3);
            if (r < 24) g_gulls.push_back({ (rand() & 1) ? -12.f : (float)LW, 14.f + rand() % 16, 0, now });
            else if (r < 24 + crabW) g_crabs.push_back({ 20.f + rand() % 150, 90.f + rand() % 40, (rand() & 1) ? 1 : -1, now, false });
            else if (r >= 78 && r < 89 && !g_turtle.on) {
                g_turtle.on = true; g_turtle.x = 20.f + rand() % (CASUAL_MAX_X - 40); g_turtle.y = LH - 12.f; g_turtle.stuckMs = 0;
                Toast(L"小海龜要回家了！幫牠把路上的垃圾撿掉", 3500); P_Beep(1);
            } else if (r >= 89 && !g_treasure.on) {
                g_treasure.on = true; g_treasure.x = 20 + rand() % (CASUAL_MAX_X - 40); g_treasure.y = 96 + rand() % 34; g_treasure.hits = 0; g_treasure.until = now + 40000;
                Toast(L"沙灘上出現寶藏記號！點 5 下挖挖看", 3500); P_Beep(1);
            } else if (r < 60) {
                g_tideUntil = now + 1800; int n = 0;
                for (int k = 0; k < 6; k++) n += SpawnTrash(true) ? 1 : 0;
                Toast(n ? WF(L"漲潮了！海浪沖上 %d 個垃圾", n) : WF(L"漲潮了！沙灘已經滿滿都是垃圾…"));
            } else if (r < 70) { g_goldenUntil = now + 20000; Toast(L"黃金時刻！20 秒內垃圾價值 x2", 3000); P_Beep(1); }
            else { g_stormUntil = now + 20000; Toast(L"暴風雨來了！垃圾漂得兩倍快", 3000); P_Beep(2); }
            for (auto& g : g_gulls) if (g.dir == 0) g.dir = g.x < 0 ? 1 : -1;
            g_nextEvent = now + 35000 + rand() % 55000;
        }
        // 小海龜
        if (g_turtle.on && casualSim) {
            Turtle& tu = g_turtle;
            bool stuck = false;
            for (auto& t : g_trash) {
                int w = SprW(TD[t.type].spr, t.lying), h = SprH(TD[t.type].spr, t.lying);
                if (t.x < tu.x + 8 && t.x + w > tu.x - 1 && t.y < tu.y + 2 && t.y + h > tu.y - 5) { stuck = true; break; }
            }
            if (stuck) {
                tu.stuckMs += fdt * 1000;
                if (tu.stuckMs > 12000) { tu.on = false; Toast(L"小海龜被垃圾擋住，只好躲回沙堆裡了…", 3000); P_Beep(2); }
            } else {
                tu.stuckMs = 0;   // 路通了：重新計時，提示也消失
                tu.y -= 5.f * fdt;
                if (tu.y <= SEA_Y + 2) {
                    tu.on = false; S.turtles++; S.money += 25; S.earned += 25;
                    QuestEvent(Q_TURTLE, 1); QuestEvent(Q_EVENT, 1); QuestEvent(Q_EARN, 25);
                    for (int k = 0; k < 10; k++) g_parts.push_back({ tu.x + 3, tu.y, (float)(rand() % 30 - 15), (float)(-15 - rand() % 25), (k & 1) ? 0xffffffu : 0x7fd6eau, now, 600 });
                    P_Popup(L"小海龜平安回到海裡！+$25"); P_Beep(0); CheckAch(); g_dirty = true;
                }
            }
        }
        if (g_treasure.on && now > g_treasure.until) { g_treasure.on = false; Toast(L"寶藏記號被海浪蓋掉了"); }
        if (now >= g_nextSpecial) {
            int cand[4], n = 0;
            if (!HasSpecial(SPC_DOLPHIN)) cand[n++] = SPC_DOLPHIN;
            if (!HasSpecial(SPC_BARREL)) cand[n++] = SPC_BARREL;
            if (g_themeIdx == 2 && !HasSpecial(SPC_STAR)) cand[n++] = SPC_STAR;
            if (g_xmas && !HasSpecial(SPC_GIFT)) { cand[n++] = SPC_GIFT; cand[n++] = SPC_GIFT; }
            if (n > 0) {
                Special p{}; p.kind = cand[rand() % n]; p.t0 = now; p.dir = (rand() & 1) ? 1 : -1;
                if (p.kind == SPC_DOLPHIN) { p.x = p.dir > 0 ? 20.f + rand() % 60 : 120.f + rand() % 60; p.until = now + 4700; Toast(L"海豚跳出水面了！快點牠"); }
                else if (p.kind == SPC_STAR) { p.x = 120.f + rand() % 120; p.y = 4.f + rand() % 14; p.until = now + 3200; Toast(L"流星！快點它許願"); }
                else if (p.kind == SPC_BARREL) { p.x = 20.f + rand() % (CASUAL_MAX_X - 45); p.y = 92.f + rand() % 34; p.until = now + 45000; Toast(L"油桶被沖上岸了！點 8 下把它拖走", 3000); }
                else { p.x = 20.f + rand() % (CASUAL_MAX_X - 40); p.y = 94.f + rand() % 34; p.until = now + 40000; Toast(L"海浪沖來一個聖誕禮物！點開看看", 3000); }
                g_specials.push_back(p); P_Beep(1);
            }
            g_nextSpecial = now + 25000 + rand() % 30000;
        }
        for (size_t i = 0; i < g_specials.size();) { if (now > g_specials[i].until) g_specials.erase(g_specials.begin() + i); else i++; }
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
            u32 iv = g_mode == GM_TA ? 500 : g_mode == GM_SORT ? 900 : (u32)std::max(320.f, 1600.f - g_runT / 1000.f * 13.f);
            while (g_runSpawnAcc >= iv) { g_runSpawnAcc -= iv; if (g_mode == GM_SURV && (int)g_trash.size() >= BEACH_MAX) break; if (g_mode == GM_SORT && g_trash.size() >= 14) continue; SpawnTrash(); }
            if (g_mode == GM_SORT) { g_nextCrabT = g_runT + 99999; g_nextGullT = g_runT + 99999; }
            if (g_runT >= g_nextCrabT) { g_crabs.push_back({ 20.f + rand() % 200, 90.f + rand() % 40, (rand() & 1) ? 1 : -1, now, false }); g_nextCrabT = g_runT + 7000 + rand() % 6000; }
            if (g_runT >= g_nextGullT) { bool l = rand() & 1; g_gulls.push_back({ l ? -12.f : (float)LW, 14.f + rand() % 16, l ? 1 : -1, now }); g_nextGullT = g_runT + 9000 + rand() % 7000; }
            if (g_mode == GM_TA) DriftTrash(std::min<u32>(dt, 200));
            if ((g_mode == GM_TA || g_mode == GM_SORT) && g_runT >= TA_MS) EndRun(false);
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
    if (g_xmas) for (int k = 0; k < 46; k++) {
        int sx = (k * 71 + 13) % LW, sy = 68 + (k * 37) % 72, w = 2 + k % 3;
        for (int d = 0; d < w; d++) Blend(c, sx + d, sy, 0xffffff, 0.55f);
        Blend(c, sx + 1, sy - 1, 0xffffff, 0.35f);
    }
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
    if (g_scene == SC_PLAY && g_mode == GM_CASUAL) for (auto& p : g_specials) {
        float fx, fy; if (!SpecialPos(p, now, fx, fy)) continue;
        int x = (int)fx, y = (int)fy;
        if (p.kind == SPC_DOLPHIN) {
            DrawSpr(c, SP_DOLPHIN, x, y, false, p.dir < 0);
            float u = fmodf((float)(now - p.t0), 1600.f) / 1600.f;
            if (u < 0.2f || u > 0.8f) for (int k = -3; k <= 3; k++) PSet(c, x + 6 + k * 2, 59 - (k & 1), 0xffffff);
        } else if (p.kind == SPC_STAR) {
            for (int k = 1; k < 16; k++) Blend(c, x + k, y - k * 2 / 5, 0xfff3b0, 1.f - k / 16.f);
            FillR(c, x - 1, y - 1, x + 2, y + 2, 0xfff6c8); PSet(c, x, y - 2, 0xffffff); PSet(c, x, y + 2, 0xffffff); PSet(c, x - 2, y, 0xffffff); PSet(c, x + 2, y, 0xffffff);
        } else {
            const Spr& sp = p.kind == SPC_BARREL ? SP_BARREL : SP_GIFT;
            int sh = p.kind == SPC_BARREL && (now - p.t0) % 600 < 80 && p.hits ? ((now / 40) & 1 ? 1 : -1) : 0;
            for (int k = 0; k < sp.w; k++) Blend(c, x + k, y + sp.h, 0x6b4a1e, 0.35f);
            DrawSpr(c, sp, x + sh, y);
            if (p.kind == SPC_BARREL && p.hits) for (int k = 0; k < 8; k++) PSet(c, x - 3 + k * 2, y - 3, k < p.hits ? 0xffd23a : 0x45526a);
            if (((frame / 5) & 7) == 0) { PSet(c, x + sp.w, y - 1, 0xffffff); PSet(c, x + sp.w - 1, y - 2, 0xffffff); }
        }
    }
    if (g_treasure.on && g_scene == SC_PLAY && g_mode == GM_CASUAL) {
        int x = g_treasure.x, y = g_treasure.y, k = std::min(4, g_treasure.hits);
        for (int d = -k; d <= k; d++) for (int e = 0; e <= k / 2; e++) Blend(c, x + d, y + 3 + e, 0x8a6a3a, 0.5f);
        u32 xc = ((Now() / 300) & 1) ? 0xd62828 : 0xff5a5a;
        for (int d = -2; d <= 2; d++) { PSet(c, x + d, y + d, xc); PSet(c, x + d, y - d, xc); PSet(c, x + d + 1, y + d, xc); PSet(c, x + d + 1, y - d, xc); }
        if (((frame / 5) & 3) == 0) { PSet(c, x + 4, y - 5, 0xffffff); PSet(c, x + 3, y - 4, 0xffffff); PSet(c, x + 5, y - 4, 0xffffff); }
    }
    if (g_turtle.on && g_scene == SC_PLAY && g_mode == GM_CASUAL) {
        int tx = (int)g_turtle.x, ty = (int)g_turtle.y - 4;
        DrawSpr(c, SP_TURTLE[(frame / 6) & 1], tx, ty);
        if (g_turtle.stuckMs > 0) { u32 bc = ((Now() / 250) & 1) ? 0xff5a5a : 0xffffff; FillR(c, tx + 8, ty - 6, tx + 9, ty - 2, bc); PSet(c, tx + 8, ty - 1, bc); }
    }
    for (auto& cr : g_crabs) {
        for (int x = 1; x < 11; x++) Blend(c, (int)cr.x + x, (int)cr.y + 7, 0x6b4a1e, 0.3f);
        DrawSpr(c, SP_CRAB[(frame / (cr.flee ? 2 : 5)) & 1], (int)cr.x, (int)cr.y);
    }
    if (g_aunt.on && AuntieOn() && g_mode == GM_CASUAL && (g_scene == SC_PLAY || g_scene == SC_TITLE)) {
        int ax = (int)g_aunt.x, ay = (int)g_aunt.y;
        for (int x = -4; x <= 4; x++) Blend(c, ax + x, ay, 0x6b4a1e, 0.35f);
        int fr = Now() < g_aunt.busyUntil ? 1 : (g_aunt.moving ? (int)((Now() / 160) & 1) : 0);
        DrawSpr(c, SP_AUNTIE[fr], ax - 6, ay - 16, false, g_aunt.flip);
    }
}
static void DrawSnow(Canvas& c) {
    if (!g_xmas) return;
    float t = Now() / 1000.f;
    for (int k = 0; k < 60; k++) {
        float sp = 8.f + (k % 4) * 4.f;
        int y = (int)fmodf(k * 29.f + t * sp, (float)LH + 4) - 2;
        int x = (int)fmodf(k * 53.f + sinf(t * 0.8f + k) * 4.f + t * 3.f, (float)LW);
        PSet(c, x, y, 0xffffff); if (k % 3 == 0) { Blend(c, x + 1, y, 0xffffff, 0.6f); Blend(c, x, y + 1, 0xffffff, 0.6f); }
    }
}
static void DrawFX(Canvas& c) {
    DrawSnow(c);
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
    if (!P_IsDemo()) Txt((float)bx + bw + 5, 0, (float)bx + bw + 50, 14, TitleFor(S.level), 0xffd23a, F_SMALL, 1);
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
    std::wstring s = g_mode == GM_SORT ? std::wstring(d.name) : std::wstring(d.name) + WF(L"  $%d", d.value * (golden ? 2 : 1));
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
    else if (icon == 3) { for (int i = 0; i < 3; i++) { u32 bc = CAT_COL[i]; FillR(c, cx - 13 + i * 9, y0 + 14 + d, cx - 6 + i * 9, y0 + 28 + d, bc); FillR(c, cx - 14 + i * 9, y0 + 12 + d, cx - 5 + i * 9, y0 + 14 + d, Mix(bc, 0, 0.3f)); } }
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
    DrawSnow(c);
    BlendR(c, 0, 0, LW, LH, 0x07101c, 0.45f);
    TopBar(c, true);
    Txt(0, 15, LW, 36, L"海灘撿瓶子", 0xffe25a, F_HUGE);
    if (P_IsDemo()) Txt(0, 34, LW, 44, L"網頁試玩版：每次 10 分鐘，完整版請到官網下載", 0xffe25a, F_SMALL);
    else if (g_globalTotal >= 0) {
        long long v = g_globalTotal + S.globalPend, goal = NextGoal(v);
        std::wstring gt = std::wstring(L"全球玩家一起撿了 ") + Commas(v) + L" 個垃圾　目標 " + Commas(goal);
        Txt(0, 33, LW, 42, gt, 0xcfe8ff, F_SMALL);
        int bw2 = 120, bx2 = (LW - bw2) / 2; long long prev = 0; for (long long p = 1000; p < goal; p *= 10) for (int m : { 1, 2, 5 }) if (p * m < goal) prev = p * m;
        int fw = (int)(bw2 * (double)(v - prev) / std::max<long long>(1, goal - prev));
        FillR(c, bx2, 42, bx2 + bw2, 45, 0x0b1220); FillR(c, bx2, 42, bx2 + std::max(0, std::min(bw2, fw)), 45, 0x2e9e4f); Frame(c, bx2 - 1, 41, bx2 + bw2 + 1, 46, 0x0e1620);
    } else Txt(0, 34, LW, 44, g_xmas ? L"聖誕快樂！沙灘下雪了，還會沖上聖誕禮物" : L"把沙灘撿乾淨，順便賺點零用錢！", 0xffffff, F_SMALL);
    int cw = 58, gap = 4, x = (LW - cw * 4 - gap * 3) / 2, y0 = 47, y1 = 120;
    ModeCard(c, x, y0, x + cw, y1, B_M_CASUAL, L"休閒模式", L"裝袋換錢", L"別讓垃圾漂回海", WF(L"沙灘上 %d 個", (int)g_trash.size()), 0x2e9e4f, 0);
    x += cw + gap;
    ModeCard(c, x, y0, x + cw, y1, B_M_TA, L"限時挑戰", L"60 秒狂撿", L"連擊越高越多", WF(L"最高 %d 分", S.bestTA), 0xe08a1e, 1);
    x += cw + gap;
    ModeCard(c, x, y0, x + cw, y1, B_M_SORT, L"分類挑戰", L"丟進對的桶子", L"分錯會扣分", WF(L"最高 %d 分", S.bestSort), 0x1e9aa8, 3);
    x += cw + gap;
    ModeCard(c, x, y0, x + cw, y1, B_M_SURV, L"生存模式", L"垃圾越來越快", L"滿 50 個就輸", P_IsDemo() ? std::wstring(L"完整版限定") : WF(L"最久 %d 秒", S.bestSurvSec), P_IsDemo() ? 0x6f7b88 : 0xd64545, 2);
    if (WheelReady()) {
        u32 wc = ((Now() / 400) & 1) ? 0xd4a017 : 0xe08a1e;
        UIButton(c, 3, 16, 58, 28, L"今日轉盤！", B_WHEEL, wc);
    }
    if (!P_IsDemo()) UIButton(c, LW - 58, 16, LW - 3, 28, InRoom() ? std::wstring(L"回到房間") : std::wstring(L"多人房間"), InRoom() ? B_ROOM_RETURN : B_ROOM, InRoom() && ((Now() / 500) & 1) ? 0x9a6ce0 : 0x7a5cd6);
    int bw = 38, bx = (LW - bw * 6 - 15) / 2;
    EnsureQuests();
    int qleft = 3 - (int)(((S.qDone >> 0) & 1) + ((S.qDone >> 1) & 1) + ((S.qDone >> 2) & 1));
    UIButton(c, bx, 125, bx + bw, 139, L"商店", B_SHOP, 0xe08a1e); bx += bw + 3;
    UIButton(c, bx, 125, bx + bw, 139, qleft ? WF(L"任務 %d", qleft) : std::wstring(L"任務"), B_QUESTS, 0x2e9e4f); bx += bw + 3;
    UIButton(c, bx, 125, bx + bw, 139, WF(L"圖鑑%d", BookCount()), B_BOOK, 0x1e9aa8); bx += bw + 3;
    UIButton(c, bx, 125, bx + bw, 139, L"成就", B_STATS, 0x7a5cd6); bx += bw + 3;
    UIButton(c, bx, 125, bx + bw, 139, L"排行", B_RANK, 0xd64545); bx += bw + 3;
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
        std::wstring bc = WF(L"沙灘 %d/%d", (int)g_trash.size(), BeachMax());
        int bw = TW(F_SMALL, bc) + 8;
        Panel(c, 2, 16, 2 + bw, 26);
        Txt(2, 16, 2.f + bw, 26, bc, (int)g_trash.size() >= BeachMax() ? 0xff8080 : 0xffffff, F_SMALL);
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
        if (now < g_feverUntil) banner(WF(L"狂熱時間 x2　%d 秒", (int)((g_feverUntil - now) / 1000) + 1), 0xb03a3a, 0xe0603a);
        if (AuntieOn()) { int l = AuntieLeft(); banner(L"打掃阿姨工作中　" + MinSec(l), 0x7a3f8a, 0x9a55aa); }
        if (g_turtle.on) banner(g_turtle.stuckMs > 0 ? WF(L"小海龜被擋住了！%d 秒", (int)(12 - g_turtle.stuckMs / 1000)) : std::wstring(L"小海龜回家中"), 0x2e7d32, 0x3f9f45);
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
        if (g_mode == GM_SORT) {
            int hb = g_holding ? SortBinAt(g_mx, g_my) : -1;
            for (int i = 0; i < 4; i++) {
                int bx = 14 + i * 58, w = 50, top = 112;
                u32 col = CAT_COL[i];
                if (hb == i) Frame(c, bx - 2, top - 2, bx + w + 2, 143, 0xffe14d);
                FillR(c, bx, top + 4, bx + w, 142, col);
                for (int x = bx; x < bx + w; x++) { PSet(c, x, top + 5, Mix(col, 0xffffff, 0.35f)); PSet(c, x, 141, Mix(col, 0, 0.4f)); }
                FillR(c, bx - 2, top, bx + w + 2, top + 5, Mix(col, 0, 0.25f));
                Frame(c, bx - 2, top, bx + w + 2, top + 5, 0x0e1620); Frame(c, bx, top + 4, bx + w, 143, 0x0e1620);
                Txt((float)bx, (float)top + 6, (float)bx + w, (float)top + 20, CAT_NAME[i], 0xffffff, F_HUD);
                const int ex[4] = { 0, 1, 4, 7 };
                DrawSpr(c, TD[ex[i]].spr, bx + w / 2 - SprW(TD[ex[i]].spr, true) / 2, top + 21, true);
            }
            if (g_holding) {
                const Spr& sp = TD[g_held.type].spr;
                int w = SprW(sp, g_held.lying), h = SprH(sp, g_held.lying);
                if (g_holdSel) {
                    Frame(c, g_held.x - 2, g_held.y - 2, g_held.x + w + 2, g_held.y + h + 2, ((Now() / 200) & 1) ? 0xffe14d : 0xffffff);
                    DrawSpr(c, sp, g_held.x, g_held.y, g_held.lying, g_held.flip);
                } else DrawSpr(c, sp, (int)g_heldX - w / 2, (int)g_heldY - h / 2, g_held.lying, g_held.flip, 1);
            }
        }
        DrawFX(c);
        if (now < g_feverUntil) { u32 fc = ((now / 150) & 1) ? 0xff5a3a : 0xffd23a; Frame(c, 0, 0, LW, LH, fc); Frame(c, 1, 1, LW - 1, LH - 1, fc); }
        Panel(c, 0, 0, LW, 15, 0.55f);
        std::wstring sc = WF(L"分數 %d", g_score);
        Txt(4, 0, 100, 15, sc, 0xffe25a, F_HUD, 1);
        std::wstring mid;
        u32 midCol = 0xffffff;
        if (g_mode == GM_TA || g_mode == GM_SORT) {   // 限時、分類都是倒數 60 秒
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
        if (now < g_feverUntil) Txt(0, 15, LW, 27, WF(L"狂熱時間 x2　%d 秒", (int)((g_feverUntil - now) / 1000) + 1), ((now / 200) & 1) ? 0xff7a3a : 0xffe25a, F_HUD);
        if (g_combo >= 3 && now - g_lastPickT < 1300) Txt(0, 30, LW, 43, g_mode == GM_SORT ? WF(L"%d 連續正確！", g_combo) : WF(L"%d 連擊！ x%.1f", g_combo, 1.f + g_combo / 10.f), 0xffe25a, F_HUD);
        if (g_mode == GM_SORT) Txt(160, 0, 205, 15, WF(L"對 %d／錯 %d", g_sortRight, g_sortWrong), 0xcfe8ff, F_SMALL, 1);
        if (now < g_toastUntil) {
            if (g_mode == GM_SORT) { int tw = TW(F_SMALL, g_toast) + 10, l = std::max(2, LW / 2 - tw / 2); Panel(c, l, 96, l + tw, 108); Txt((float)l, 96, (float)l + tw, 108, g_toast, 0xffffff, F_SMALL); }
            else BottomMsg(c, g_toast, 0xffffff, LW / 2);
        }
    }
    Tooltip(c);
}
static void RenderResult(Canvas& c, float t, int frame) {
    DrawWorld(c, t, frame, true);
    DrawTrashLayer(c, frame);
    BlendR(c, 0, 0, LW, LH, 0x07101c, 0.5f);
    int x0 = 58, x1 = 198, y0 = 20, y1 = 126;
    WoodPanel(c, x0, y0, x1, y1);
    std::wstring title = g_mode == GM_SURV ? L"沙灘被淹沒了！" : L"時間到！";
    Txt((float)x0, (float)y0 + 5, (float)x1, (float)y0 + 22, title, 0xffe25a, F_BIG);
    std::vector<std::wstring> lines;
    if (g_mode == GM_TA) { lines.push_back(WF(L"分數：%d", g_score)); lines.push_back(WF(L"撿了 %d 個", g_runPicked)); lines.push_back(WF(L"最高紀錄：%d", S.bestTA)); }
    else if (g_mode == GM_SORT) { lines.push_back(WF(L"分數：%d", g_score)); lines.push_back(WF(L"分對 %d 個，分錯 %d 個", g_sortRight, g_sortWrong)); lines.push_back(WF(L"最高紀錄：%d", S.bestSort)); }
    else { lines.push_back(WF(L"撐了 %d 秒", (int)(g_runT / 1000))); lines.push_back(WF(L"撿了 %d 個", g_runPicked)); lines.push_back(WF(L"最久紀錄：%d 秒", S.bestSurvSec)); }
    int y = y0 + 26;
    for (auto& l : lines) { Txt((float)x0, (float)y, (float)x1, (float)y + 11, l, 0xffffff, F_HUD); y += 12; }
    if (g_newBest) Txt((float)x0, (float)y, (float)x1, (float)y + 10, L"★ 新紀錄！", ((Now() / 300) & 1) ? 0xffe25a : 0xff9a1f, F_SMALL);
    DrawSpr(c, SP_COIN, x0 + 40, y + 12);
    Txt((float)x0 + 50, (float)y + 10, (float)x1 - 20, (float)y + 22, WF(L"獎勵 +$%d", g_runReward), 0xffe25a, F_HUD, 1);
    int bw = 44;
    UIButton(c, x0 + 8, y1 - 19, x0 + 8 + bw, y1 - 6, L"再玩一次", B_AGAIN, 0x2e9e4f);
    UIButton(c, x1 - 8 - bw, y1 - 19, x1 - 8, y1 - 6, L"回首頁", B_TITLE, 0x3a7bd5);
    UIButton(c, (x0 + x1) / 2 - 16, y1 - 19, (x0 + x1) / 2 + 16, y1 - 6, L"排行", B_RANK, 0x7a5cd6);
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
    OverlayFrame(c, x0, y0, x1, y1, L"");   // 標題放左邊，中間留給分頁按鈕
    Txt((float)x0 + 8, (float)y0 + 3, (float)x0 + 42, (float)y0 + 17, L"商店", 0xffe25a, F_BIG, 1);
    DrawSpr(c, SP_COIN, x0 + 45, y0 + 7);
    Txt((float)x0 + 55, (float)y0 + 3, (float)x1 - 130, (float)y0 + 17, WF(L"$ %d", S.money), 0xffe25a, F_HUD, 1);
    UIButton(c, x1 - 128, y0 + 4, x1 - 94, y0 + 16, L"升級", B_TAB0, g_shopTab == 0 ? 0xe08a1e : 0x45526a);
    UIButton(c, x1 - 92, y0 + 4, x1 - 58, y0 + 16, L"外觀", B_TAB1, g_shopTab == 1 ? 0xe08a1e : 0x45526a);
    UIButton(c, x1 - 56, y0 + 4, x1 - 22, y0 + 16, L"阿姨", B_TAB2, g_shopTab == 2 ? 0xe08a1e : 0x45526a);
    if (g_shopTab == 2) {
        int bx0 = x0 + 8, by0 = y0 + 22, bx1 = x0 + 66, by1 = y0 + 94;
        FillR(c, bx0, by0, bx1, by1, 0x283458); Frame(c, bx0, by0, bx1, by1, AuntieOn() ? 0xffd23a : 0x0b0f1c);
        DrawSpr(c, SP_AUNTIE[AuntieOn() ? (int)((Now() / 300) & 1) : 0], (bx0 + bx1) / 2 - 18, by0 + 6, false, false, 3);
        Txt((float)bx0, (float)by1 - 14, (float)bx1, (float)by1 - 3, L"打掃阿姨", 0xffffff, F_SMALL);
        int tx = x0 + 74, tr = x1 - 8, y = y0 + 22;
        Txt((float)tx, (float)y, (float)tr, (float)y + 12, WF(L"每 1.5 分鐘 $%d", AUNTIE_PRICE), 0xffe25a, F_HUD, 1); y += 15;
        const wchar_t* lines[5] = { L"掛機（AFK）時幫你自動撿沙灘上的垃圾", L"撿到的垃圾直接換成錢，不用垃圾袋", L"價值提升和黃金時刻也有加成",
                                    L"只在休閒模式的沙灘工作", L"可以連續請，最多先請 1 小時" };
        for (int i = 0; i < 5; i++) { Txt((float)tx, (float)y, (float)tr, (float)y + 10, lines[i], 0xcfe8ff, F_SMALL, 1); y += 10; }
        int left = AuntieLeft();
        Txt((float)tx, (float)y + 2, (float)tr, (float)y + 13, left > 0 ? L"工作中，還剩 " + MinSec(left) : std::wstring(L"目前沒有請阿姨"), left > 0 ? 0x9fffb0 : 0x8a96b0, F_SMALL, 1);
        UIButton(c, tx, y + 16, tr, y + 32, left > 0 ? WF(L"再多請 1.5 分鐘　$%d", AUNTIE_PRICE) : WF(L"請阿姨 1.5 分鐘　$%d", AUNTIE_PRICE), B_AUNTIE, 0x2e9e4f,
                 S.money >= AUNTIE_PRICE && left + AUNTIE_SEC <= AUNTIE_MAX_SEC, F_SMALL);
        return;
    }
    if (g_shopTab == 1) {
        int y = y0 + 21;
        Txt((float)x0 + 8, (float)y, (float)x1 - 8, (float)y + 10, L"袋子顏色（黃金袋子：丟袋收入 +5%）", 0xffffff, F_SMALL, 1);
        y += 11;
        int cw = (x1 - x0 - 12) / 5;
        for (int k = 0; k < 5; k++) {
            int cx0 = x0 + 6 + k * cw, cx1 = cx0 + cw - 2;
            FillR(c, cx0, y, cx1, y + 50, S.bagSkin == k ? 0x3a4a72 : 0x283458); Frame(c, cx0, y, cx1, y + 50, S.bagSkin == k ? 0xffd23a : 0x0b0f1c);
            int old = g_bagSkin; bool oldX = g_xmas; g_bagSkin = k; g_xmas = false; DrawBag(c, (cx0 + cx1) / 2, y + 24, 0.55f, true, false, 0); g_bagSkin = old; g_xmas = oldX;   // 預覽不戴聖誕帽，免得蓋到上面的字
            Txt((float)cx0, (float)y + 24, (float)cx1, (float)y + 33, SKINS[k].name, 0xffffff, F_SMALL);
            bool own = S.skinsOwned & (1u << k);
            std::wstring lab = S.bagSkin == k ? std::wstring(L"使用中") : own ? std::wstring(L"使用") : P_IsDemo() && k ? std::wstring(L"完整版") : WF(L"$%d", SKINS[k].price);
            UIButton(c, cx0 + 3, y + 35, cx1 - 3, y + 47, lab, B_SKIN0 + k, S.bagSkin == k ? 0xe08a1e : own ? 0x3a7bd5 : 0x2e9e4f, S.bagSkin != k && (own || S.money >= SKINS[k].price || P_IsDemo()));
        }
        y += 56;
        Txt((float)x0 + 8, (float)y, (float)x1 - 8, (float)y + 10, WF(L"沙灘主題（目前：") + THEMES[S.theme].name + L"）", 0xffffff, F_SMALL, 1);
        y += 12;
        int tw = (x1 - x0 - 16) / 3;
        for (int t = 0; t < 3; t++) {
            bool own = S.themesOwned & (1u << t);
            std::wstring lab = std::wstring(THEMES[t].name) + (S.theme == t ? L"・使用中" : own ? L"" : P_IsDemo() && t ? L"・完整版" : WF(L" $%d", THEMES[t].price));
            u32 col = S.theme == t ? 0xe08a1e : (own ? 0x3a7bd5 : 0x7a5cd6);
            UIButton(c, x0 + 8 + t * (tw + 2), y, x0 + 8 + t * (tw + 2) + tw, y + 15, lab, B_TH0 + t, col, own || S.money >= THEMES[t].price || P_IsDemo());
        }
        return;
    }
    int y = y0 + 20;
    for (int i = 0; i < NSHOP; i++) {
        int rh = 19;
        FillR(c, x0 + 5, y, x1 - 5, y + rh - 2, (i & 1) ? 0x232d4d : 0x283458);
        Frame(c, x0 + 5, y, x1 - 5, y + rh - 2, 0x0b0f1c);
        // 小圖示
        int ix = x0 + 9, iy = y + 1;
        if (i == 0) { bool oldX = g_xmas; g_xmas = false; DrawBag(c, ix + 7, iy + 16, 0.15f, false, false, 0); g_xmas = oldX; }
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
    int x0 = 8, x1 = LW - 8, y0 = 2, y1 = LH - 2;
    int got = 0; for (int i = 0; i < NACH; i++) got += (S.ach >> i) & 1;
    OverlayFrame(c, x0, y0, x1, y1, L"");
    const wchar_t* tn[3] = { L"統計", L"成就 1", L"成就 2" };
    for (int i = 0; i < 3; i++) UIButton(c, LW / 2 - 56 + i * 38, y0 + 4, LW / 2 - 20 + i * 38, y0 + 16, tn[i], B_STAB0 + i, g_statTab == i ? 0xe08a1e : 0x45526a);
    Txt((float)x0 + 8, (float)y0 + 4, (float)x0 + 70, (float)y0 + 16, WF(L"成就 %d/%d", got, NACH), 0xffe25a, F_SMALL, 1);
    if (g_statTab == 0) {
        std::vector<std::wstring> st = {
            WF(L"等級 Lv.%d（%d/%d）", S.level, S.xp, XpNeed(S.level)), std::wstring(L"稱號：") + TitleFor(S.level), WF(L"累計撿垃圾：%d", S.picked),
            WF(L"丟掉袋數：%d", S.discards), WF(L"累計收入：$%d", S.earned), WF(L"最高連擊：%d", S.bestCombo),
            WF(L"漂流瓶：%d", S.msgBottles), WF(L"海洋知識：%d/20", FactCount()), WF(L"海鷗禮物：%d", S.gulls),
            WF(L"連續登入：%d 天", S.streak), WF(L"流進海裡：%d 個", S.lost), WF(L"最久零流失：%d 秒", S.bestNoLoss),
            WF(L"限時最高：%d 分", S.bestTA), WF(L"生存最久：%d 秒", S.bestSurvSec), WF(L"分類最高：%d 分", S.bestSort),
            WF(L"小海龜 %d／寶箱 %d", S.turtles, S.chests), WF(L"海豚 %d／流星 %d", S.dolphins, S.stars), WF(L"油桶 %d／禮物 %d", S.barrels, S.gifts),
            WF(L"狂熱時間：%d 次", S.fevers), WF(L"圖鑑：%d/%d", BookCount(), NT), std::wstring(L"排行榜名字：") + Nick(),
            g_globalTotal >= 0 ? std::wstring(L"全球一起撿：") + Commas(g_globalTotal + S.globalPend) : std::wstring(L"全球一起撿：連線中") };
        int y = y0 + 20, half = (int)(st.size() + 1) / 2;
        for (int i = 0; i < (int)st.size(); i++) {
            int col = i / half, row = i % half;
            float cx = (float)x0 + 8 + col * 118;
            Txt(cx, (float)y + row * 10.5f, cx + 116, (float)y + row * 10.5f + 10, st[i], 0xffffff, F_SMALL, 1);
        }
        return;
    }
    int from = g_statTab == 1 ? 0 : 18, to = g_statTab == 1 ? std::min(NACH, 18) : NACH;
    int y = y0 + 19, half = 9;
    for (int i = from; i < to; i++) {
        bool g = S.ach & (1u << i);
        int col = (i - from) / half, row = (i - from) % half;
        int ax = x0 + 7 + col * 119, ay = y + row * 13;
        DrawSpr(c, SP_STAR, ax, ay + 2, false, false, 1, 0x555c6a, g ? 0.f : 0.85f);
        Txt((float)ax + 7, (float)ay, (float)ax + 117, (float)ay + 7, std::wstring(ACH[i].name) + WF(L"（$%d）", ACH[i].reward), g ? 0xffe25a : 0x8a96b0, F_SMALL, 1);
        Txt((float)ax + 7, (float)ay + 6, (float)ax + 117, (float)ay + 13, ACH[i].desc, g ? 0xcfe8ff : 0x6f7b95, F_SMALL, 1);
    }
}
static void RenderHelp(Canvas& c) {
    int x0 = 10, x1 = LW - 10, y0 = 6, y1 = LH - 6;
    OverlayFrame(c, x0, y0, x1, y1, L"玩法說明");
    const wchar_t* LM[] = {
        L"・每 1.5 秒沖上一個垃圾（最多 50 個）；2 分鐘沒撿會流進海扣 $1",
        L"・點右下角「拿袋子」（永遠只有一個），點垃圾裝進袋子",
        L"・把袋子拖到綠色回收桶丟掉換錢，不用裝滿也能丟",
        L"・裝滿再丟多 20%；連擊、漂流瓶、黃金時刻都有獎勵",
        L"・海鷗飛過點牠有禮物；螃蟹不是垃圾，點到會扣錢",
        L"・每日任務、每日轉盤、線上排行榜；連擊 15 進入狂熱時間",
        L"・海豚、流星（夜晚）、油桶（點 8 下）、聖誕禮物（12 月）都有獎勵",
        L"・商店：擴充袋子、自動夾子、價值、幸運星、大掃把、攔截網",
        L"・返回鍵：關閉視窗／暫停；在首頁按返回鍵離開",
        L"・小海龜要回家（先撿牠前面的垃圾）、寶藏記號點 5 下挖寶",
    };
    const wchar_t* L_[] = {
        L"・每 1.5 秒沖上一個垃圾（最多 50 個）；2 分鐘沒撿會流進海扣 $1",
        L"・Alt+T+C 拿垃圾袋（永遠只有一個），點垃圾裝進袋子",
        L"・袋子拖到桌面「資源回收筒」丟掉換錢，不用裝滿也能丟",
        L"・全螢幕時改用遊戲裡的綠色回收桶；裝滿再丟多 20%",
        L"・連擊、漂流瓶、黃金時刻、海鷗有獎勵；暴風雨時漂得更快",
        L"・小海龜要回家（先撿牠前面的垃圾）、寶藏記號點 5 下挖寶",
        L"・商店：擴充袋子、自動夾子、價值、幸運星、大掃把、攔截網",
        L"・Alt+S+P 隱身／Alt+S+T 恢復　F11 全螢幕　Ctrl+滾輪 縮放",
        L"・海豚、流星（夜晚）、油桶（點 8 下）、聖誕禮物（12 月）都有獎勵",
        L"・每日任務、轉盤、排行榜、分類挑戰；連擊 15 進入狂熱時間",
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
    OverlayFrame(c, x0, y0, x1, y1, L"");
    UIButton(c, LW / 2 - 52, y0 + 4, LW / 2 - 2, y0 + 16, WF(L"垃圾 %d/%d", BookCount(), NT), B_BTAB0, g_bookTab == 0 ? 0xe08a1e : 0x45526a);
    UIButton(c, LW / 2 + 2, y0 + 4, LW / 2 + 52, y0 + 16, WF(L"知識 %d/20", FactCount()), B_BTAB1, g_bookTab == 1 ? 0xe08a1e : 0x45526a);
    if (g_bookTab == 1) {
        int y = y0 + 20;
        for (int k = 0; k < 10; k++) {
            int i = g_factPage * 10 + k; bool got = (S.facts >> i) & 1;
            FillR(c, x0 + 6, y + k * 10, x1 - 6, y + k * 10 + 9, (k & 1) ? 0x232d4d : 0x283458);
            Txt((float)x0 + 9, (float)y + k * 10, (float)x0 + 24, (float)y + k * 10 + 9, WF(L"%d", i + 1), got ? 0xffe25a : 0x6f7b95, F_SMALL, 1);
            Txt((float)x0 + 24, (float)y + k * 10, (float)x1 - 8, (float)y + k * 10 + 9, got ? FACTS[i] : L"？？？（撿到漂流瓶就會解鎖）", got ? 0xffffff : 0x6f7b95, F_SMALL, 1);
        }
        UIButton(c, x0 + 8, y1 - 16, x0 + 58, y1 - 4, L"上一頁", B_FPREV, 0x3a7bd5, g_factPage > 0);
        Txt((float)x0 + 60, (float)y1 - 16, (float)x1 - 60, (float)y1 - 4, WF(L"%d / 2 頁　漂流瓶裡會有新的知識", g_factPage + 1), 0xcfe8ff, F_SMALL);
        UIButton(c, x1 - 58, y1 - 16, x1 - 8, y1 - 4, L"下一頁", B_FNEXT, 0x3a7bd5, g_factPage < 1);
        return;
    }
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
    if (!P_IsDemo()) {   // 帳號|兌換碼|更多
        int bw3 = (x1 - x0 - 18) / 3;
        UIButton(c, x0 + 6, y, x0 + 6 + bw3, y + 14, S.acct.empty() ? std::wstring(L"帳號：未登入") : L"帳號：" + FromUtf8(S.acct), B_SYNC, 0x1e9aa8);
        UIButton(c, x0 + 9 + bw3, y, x0 + 9 + 2 * bw3, y + 14, L"兌換碼", B_CODE, 0xe08a1e);
        if (!P_IsMobile()) UIButton(c, x1 - 6 - bw3, y, x1 - 6, y + 14, L"更多選項", B_MORE, 0x45526a);
        else if (P_CanExit()) UIButton(c, x1 - 6 - bw3, y, x1 - 6, y + 14, L"離開遊戲", B_EXIT, 0xb03a3a);
        return;
    }
    UIButton(c, x0 + 6, y, x0 + 6 + bw2, y + 14, P_IsDemo() ? std::wstring(L"帳號（完整版）") : S.acct.empty() ? std::wstring(L"帳號：未登入") : L"帳號：" + FromUtf8(S.acct), B_SYNC, P_IsDemo() ? 0x7a5cd6 : 0x1e9aa8);
    if (P_IsDemo()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"下載完整版", B_DL, 0xe08a1e);
    if (!P_IsMobile()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"更多選項（視窗、開機）", B_MORE, 0x45526a);
    else if (P_CanExit()) UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, L"離開遊戲", B_EXIT, 0xb03a3a);
}
static void RenderForm(Canvas& c) {
    int x0 = 4, x1 = LW - 4, y0 = 2, y1 = LH - 2;
    OverlayFrame(c, x0, y0, x1, y1, g_form == FORM_LOGIN ? L"登入帳號" : g_form == FORM_REG ? L"註冊新帳號" : g_form == FORM_CODE ? L"兌換碼" : L"自己取名字");
    int nf = OneField() ? 1 : 2;
    bool blink = (Now() / 400) & 1;
    for (int f = 0; f < nf; f++) {
        int fy = y0 + 19 + f * 15, bx0 = x0 + 34, bx1 = x0 + 150;
        Txt((float)x0 + 8, (float)fy, (float)bx0 - 2, (float)fy + 13, f == 1 ? L"密碼" : g_form == FORM_NAME ? L"名字" : g_form == FORM_CODE ? L"兌換碼" : L"帳號", 0xcfe8ff, F_SMALL, 1);
        FillR(c, bx0, fy, bx1, fy + 13, 0x0b1220); Frame(c, bx0, fy, bx1, fy + 13, g_ff == f ? 0xffd23a : 0x45526a);
        g_btns.push_back({ bx0, fy, bx1, fy + 13, B_FORM_F0 + f });
        std::wstring shown = f == 1 ? std::wstring(g_fv[1].size(), L'*') : g_fv[f];
        if (g_ff == f && blink) shown += L'_';
        Txt((float)bx0 + 4, (float)fy, (float)bx1 - 2, (float)fy + 13, shown, 0xffffff, F_HUD, 1);
    }
    const wchar_t* hint[4] = { L"", L"", L"", L"" };
    if (g_form == FORM_REG) { hint[0] = L"帳號：3～16 個字"; hint[1] = L"英文小寫、數字、_"; hint[2] = L"密碼：至少 6 個字"; hint[3] = L"不要用其他網站的密碼"; }
    else if (g_form == FORM_LOGIN) { hint[0] = L"登入後會改用"; hint[1] = L"帳號裡的進度"; hint[2] = L"電腦、手機、網頁、"; hint[3] = L"Roblox 都一樣"; }
    else if (g_form == FORM_CODE) { hint[0] = L"輸入官方公布的兌換碼"; hint[1] = L"英文會自動變大寫"; hint[2] = L"每個兌換碼每人只能用一次"; hint[3] = S.acct.empty() ? L"登入帳號後兌換更安全" : L"獎勵會存進你的帳號"; }
    else { hint[0] = L"最多 8 個字"; hint[1] = L"中文、英文、數字都可以"; hint[2] = P_IsMobile() ? L"中文請在電腦版輸入" : L"中文用電腦的輸入法打"; hint[3] = L"後面會自動加上 #編號"; }
    for (int i = 0; i < 4; i++) Txt((float)x0 + 156, (float)y0 + 19 + i * 8, (float)x1 - 6, (float)y0 + 27 + i * 8, hint[i], 0xb8c8e8, F_SMALL, 1);
    int kw = 22, gap = 2, kh = 13, ky = y0 + 53;
    for (int r = 0; r < 4; r++) {
        const char* row = KB_ROWS[r]; int n = (int)strlen(row);
        int total = n * (kw + gap) - gap + (r == 3 ? 2 * (34 + gap) : 0), kx = (LW - total) / 2;
        if (r == 3) { UIButton(c, kx, ky, kx + 34, ky + kh, g_fShift ? L"大寫" : L"小寫", B_FORM_SHIFT, g_fShift ? 0xe08a1e : 0x45526a); kx += 34 + gap; }
        for (int i = 0; i < n; i++) {
            char ch = row[i]; if (g_fShift && ch >= 'a' && ch <= 'z') ch -= 32;
            wchar_t lab[2] = { (wchar_t)ch, 0 };
            UIButton(c, kx, ky, kx + kw, ky + kh, lab, B_CH0 + r * 10 + i, 0x3a7bd5);
            kx += kw + gap;
        }
        if (r == 3) UIButton(c, kx, ky, kx + 34, ky + kh, L"刪除", B_FORM_DEL, 0xb03a3a);
        ky += kh + 2;
    }
    int by = y1 - 19;
    UIButton(c, x0 + 8, by, x0 + 58, by + 14, L"返回", B_FORM_BACK, 0x45526a);
    if (nf == 2) UIButton(c, LW / 2 - 30, by, LW / 2 + 30, by + 14, L"換下一格", B_FORM_TAB, 0x45526a);
    UIButton(c, x1 - 68, by, x1 - 8, by + 14, g_form == FORM_REG ? L"註冊" : g_form == FORM_LOGIN ? L"登入" : g_form == FORM_CODE ? L"兌換" : L"確定", B_FORM_OK, 0x2e9e4f, !g_syncBusy, F_HUD);
    if (g_syncBusy) Txt((float)LW / 2 + 34, (float)by, (float)x1 - 70, (float)by + 14, L"連線中…", 0xffffff, F_SMALL);
}
static void RenderSync(Canvas& c) {   // 帳號
    if (g_form != FORM_NONE) { RenderForm(c); return; }
    int x0 = 20, x1 = LW - 20, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"帳號");
    if (S.acct.empty()) {
        Txt((float)x0, (float)y0 + 20, (float)x1, (float)y0 + 29, L"登入後，電腦、手機、網頁、Roblox 都用同一份進度", 0xffffff, F_SMALL);
        Txt((float)x0, (float)y0 + 30, (float)x1, (float)y0 + 39, L"進度存在雲端，換裝置也不會不見", 0xb8c8e8, F_SMALL);
        if (!S.syncCode.empty()) Txt((float)x0, (float)y0 + 42, (float)x1, (float)y0 + 51, L"你有用同步碼的進度：註冊時會自動放進新帳號", 0xffe25a, F_SMALL);
        UIButton(c, x0 + 40, y0 + 56, x1 - 40, y0 + 72, L"登入", B_ACC_LOGIN, 0x2e9e4f, !g_syncBusy, F_HUD);
        UIButton(c, x0 + 40, y0 + 77, x1 - 40, y0 + 93, L"註冊新帳號", B_ACC_REG, 0x3a7bd5, !g_syncBusy, F_HUD);
        Txt((float)x0, (float)y0 + 98, (float)x1, (float)y0 + 107, L"沒登入的話，進度只存在這台裝置", 0x8a96b0, F_SMALL);
        if (g_syncBusy) Txt((float)x0, (float)y0 + 110, (float)x1, (float)y0 + 120, L"連線中…", 0xffffff, F_SMALL);
        return;
    }
    Txt((float)x0, (float)y0 + 20, (float)x1, (float)y0 + 36, L"帳號：" + FromUtf8(S.acct), 0xffe25a, F_BIG);
    std::wstring st = g_syncStatus.empty() ? std::wstring(L"等待同步…") : g_syncStatus;
    if (g_syncOkAt && st == L"已同步") st = WF(L"進度已存到雲端（%d 秒前）", (int)((Now() - g_syncOkAt) / 1000));
    Txt((float)x0, (float)y0 + 38, (float)x1, (float)y0 + 48, st, 0x9fffb0, F_SMALL);
    UIButton(c, x0 + 30, y0 + 52, x1 - 30, y0 + 66, L"立即同步", B_SYNC_NOW, 0x2e9e4f, !g_syncBusy, F_SMALL);
    UIButton(c, x0 + 30, y0 + 69, x1 - 30, y0 + 83, L"連結 Roblox（拿連結碼）", B_ACC_PIN, 0x7a5cd6, !g_syncBusy, F_SMALL);
    if (!g_pin.empty() && Now() < g_pinUntil) {
        Txt((float)x0, (float)y0 + 86, (float)x1, (float)y0 + 100, L"Roblox 連結碼：" + CodeW(g_pin), 0xffe25a, F_HUD);
        Txt((float)x0, (float)y0 + 100, (float)x1, (float)y0 + 109, WF(L"在 Roblox 版的「帳號」輸入（還有 %d 分鐘）", (int)((g_pinUntil - Now()) / 60000) + 1), 0xb8c8e8, F_SMALL);
    }
    UIButton(c, x0 + 60, y1 - 20, x1 - 60, y1 - 6, L"登出", B_ACC_OUT, 0xb03a3a, !g_syncBusy, F_SMALL);
}
static void RenderWheel(Canvas& c) {
    int x0 = 40, x1 = LW - 40, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"每日幸運轉盤");
    float cx = LW / 2.f, cy = 72, R = 40;
    for (int y = (int)(cy - R - 1); y <= (int)(cy + R + 1); y++) for (int x = (int)(cx - R - 1); x <= (int)(cx + R + 1); x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, r = sqrtf(dx * dx + dy * dy);
        if (r > R + 1) continue;
        if (r > R - 1) { PSet(c, x, y, 0x0b0f1c); continue; }
        float ang = atan2f(dx, -dy) * 57.29578f; if (ang < 0) ang += 360;
        float rel = fmodf(ang - g_wheelAngle + 3600.f, 360.f);
        int seg = (int)(rel / 45.f) % 8;
        u32 col = WHEEL[seg].col;
        if (fmodf(rel, 45.f) < 1.2f) col = 0xffffff;
        if (r < 6) col = r < 4 ? 0xffd23a : 0x0b0f1c;
        PSet(c, x, y, ((x + y) & 1) && r > R - 4 ? Mix(col, 0xffffff, 0.25f) : col);
    }
    for (int i = 0; i < 8; i++) {
        float a = (g_wheelAngle + i * 45 + 22.5f) / 57.29578f;
        float tx = cx + sinf(a) * R * 0.64f, ty = cy - cosf(a) * R * 0.64f;
        Txt(tx - 16, ty - 5, tx + 16, ty + 5, WHEEL[i].label, 0xffffff, F_SMALL);
    }
    for (int k = 0; k < 6; k++) FillR(c, (int)cx - 3 + k / 2, (int)(cy - R - 6 + k), (int)cx + 4 - k / 2, (int)(cy - R - 5 + k), 0xffd23a);
    FillR(c, (int)cx - 1, (int)(cy - R - 7), (int)cx + 2, (int)(cy - R - 6), 0x0b0f1c);
    bool ready = WheelReady();
    if (g_wheelSpinning) Txt((float)x0, (float)y1 - 20, (float)x1, (float)y1 - 6, L"轉呀轉…", 0xffe25a, F_HUD);
    else if (ready) UIButton(c, (int)cx - 30, y1 - 21, (int)cx + 30, y1 - 6, L"轉！", B_SPIN, 0xe08a1e, true, F_HUD);
    else Txt((float)x0, (float)y1 - 20, (float)x1, (float)y1 - 6, g_wheelPrize >= 0 ? std::wstring(L"抽到 ") + WHEEL[g_wheelPrize].label + L"！明天再來" : std::wstring(L"今天已經轉過了，明天再來"), 0xcfe8ff, F_SMALL);
}
static void RenderRank(Canvas& c) {
    int x0 = 10, x1 = LW - 10, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"線上排行榜");
    const wchar_t* bn[3] = { L"限時", L"生存", L"分類" };
    for (int i = 0; i < 3; i++) UIButton(c, x0 + 8 + i * 40, y0 + 19, x0 + 46 + i * 40, y0 + 31, bn[i], B_RB0 + i, g_rankBoard == i ? 0xe08a1e : 0x45526a);
    const wchar_t* unit = g_rankBoard == 1 ? L" 秒" : L" 分";
    int y = y0 + 34;
    if (!g_rankStatus.empty()) Txt((float)x0, (float)y + 30, (float)x1, (float)y + 42, g_rankStatus, 0xcfe8ff, F_SMALL);
    for (size_t i = 0; i < g_rankRows.size() && i < 8; i++) {
        const RankRow& r = g_rankRows[i];
        int ry = y + (int)i * 10;
        FillR(c, x0 + 6, ry, x1 - 6, ry + 9, r.me ? 0x4a3a10 : ((i & 1) ? 0x232d4d : 0x283458));
        u32 rc = r.rank == 1 ? 0xffd23a : r.rank == 2 ? 0xd8dee3 : r.rank == 3 ? 0xe0a060 : 0xffffff;
        Txt((float)x0 + 8, (float)ry, (float)x0 + 30, (float)ry + 9, WF(L"%d", r.rank), rc, F_SMALL);
        Txt((float)x0 + 34, (float)ry, (float)x1 - 60, (float)ry + 9, r.name, r.me ? 0xffe25a : 0xffffff, F_SMALL, 1);
        Txt((float)x1 - 60, (float)ry, (float)x1 - 10, (float)ry + 9, WF(L"%d", r.score) + unit, 0xffe25a, F_SMALL, 2);
    }
    int my = y1 - 17;
    int best = g_rankBoard == 0 ? S.bestTA : g_rankBoard == 1 ? S.bestSurvSec : S.bestSort;
    std::wstring me = std::wstring(L"我：") + Nick() + WF(L"　最佳 %d", best) + unit + (g_myRank > 0 ? WF(L"　第 %d 名", g_myRank) : std::wstring(L""));
    Txt((float)x0 + 8, (float)my, (float)x1 - 50, (float)my + 12, me, 0xcfe8ff, F_SMALL, 1);
    UIButton(c, x1 - 48, my, x1 - 8, my + 12, L"換名字", B_NICK, 0x7a5cd6);
}
static void RenderNick(Canvas& c) {
    if (g_form == FORM_NAME) { RenderForm(c); return; }
    int x0 = 10, x1 = LW - 10, y0 = 4, y1 = LH - 4;
    OverlayFrame(c, x0, y0, x1, y1, L"選一個名字");
    int bw = 54, gap = 3, bx0 = (LW - bw * 4 - gap * 3) / 2;
    Txt((float)x0 + 8, (float)y0 + 17, (float)x1 - 8, (float)y0 + 26, L"形容詞", 0xcfe8ff, F_SMALL, 1);
    for (int i = 0; i < 8; i++) { int bx = bx0 + (i % 4) * (bw + gap), by = y0 + 27 + (i / 4) * 14;
        UIButton(c, bx, by, bx + bw, by + 12, NICK_A[i], B_NA0 + i, g_pickA == i ? 0xe08a1e : 0x45526a); }
    Txt((float)x0 + 8, (float)y0 + 55, (float)x1 - 8, (float)y0 + 64, L"動物", 0xcfe8ff, F_SMALL, 1);
    for (int i = 0; i < 8; i++) { int bx = bx0 + (i % 4) * (bw + gap), by = y0 + 65 + (i / 4) * 14;
        UIButton(c, bx, by, bx + bw, by + 12, NICK_B[i], B_NB0 + i, g_pickB == i ? 0xe08a1e : 0x45526a); }
    std::wstring nm = std::wstring(NICK_A[g_pickA]) + NICK_B[g_pickB] + WF(L"#%d", (int)(RankId() % 1000));
    Txt((float)x0, (float)y0 + 94, (float)x1, (float)y0 + 108, nm, 0xffe25a, F_HUD);
    UIButton(c, LW / 2 - 98, y1 - 18, LW / 2 - 36, y1 - 5, L"隨機", B_NRAND, 0x7a5cd6);
    UIButton(c, LW / 2 - 31, y1 - 18, LW / 2 + 31, y1 - 5, L"自己取名字", B_NCUSTOM, 0xe08a1e);
    UIButton(c, LW / 2 + 36, y1 - 18, LW / 2 + 98, y1 - 5, L"就用這個", B_NOK, 0x2e9e4f);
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
    // 太長就拆成兩行（盡量在「：」「，」斷開），兩行的多停一下讓人讀完
    std::wstring l1 = g_cpop, l2;
    int maxw = LW - 40;
    if (TW(F_HUD, g_cpop) > maxw) {
        int cut = (int)g_cpop.size() / 2, best = -1;
        for (int i = 1; i < (int)g_cpop.size() - 1; i++) {
            if (TW(F_HUD, g_cpop.substr(0, i)) > maxw) break;
            wchar_t ch = g_cpop[i - 1];
            if (ch == L'：' || ch == L'，' || ch == L'。' || ch == L'！') best = i;
            cut = i;
        }
        if (best > 0 && TW(F_HUD, g_cpop.substr(best)) <= maxw) cut = best;
        l1 = g_cpop.substr(0, cut); l2 = g_cpop.substr(cut);
    }
    u32 dur = l2.empty() ? 2300 : 4200;
    if (e > dur) { g_cpopOn = false; return; }
    int w = std::max(TW(F_HUD, l1), TW(F_HUD, l2)) + 30, h = l2.empty() ? 20 : 32;
    int x0 = (LW - w) / 2, slide = e < 150 ? (int)((150 - e) / 10) : (e > dur - 250 ? (int)((e - (dur - 250)) / 12) : 0);
    int y0 = (g_ov != OV_NONE ? 2 : 34) - slide;
    for (size_t i = 0; i < g_texts.size();) {   // 蓋掉下面的字
        TextCmd& t = g_texts[i];
        if (t.x1 > x0 && t.x0 < x0 + w && t.y1 > y0 && t.y0 < y0 + h) g_texts.erase(g_texts.begin() + i); else i++;
    }
    WoodPanel(c, x0, y0, x0 + w, y0 + h);
    DrawSpr(c, SP_COIN, x0 + 7, y0 + 6);
    if (l2.empty()) Txt((float)x0 + 18, (float)y0, (float)x0 + w - 4, (float)y0 + h, l1, 0xffffff, F_HUD);
    else { Txt((float)x0 + 18, (float)y0 + 3, (float)x0 + w - 4, (float)y0 + 16, l1, 0xffffff, F_HUD, 1); Txt((float)x0 + 18, (float)y0 + 15, (float)x0 + w - 4, (float)y0 + 28, l2, 0xffffff, F_HUD, 1); }
}

#include "room_render.h"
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
    case SC_ROOM: RenderRoom(c, t, frame); break;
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
    case OV_WHEEL: RenderWheel(c); break;
    case OV_RANK: RenderRank(c); break;
    case OV_NICK: RenderNick(c); break;
    case OV_ROOM: RenderRoomLobby(c); break;
    default: break;
    }
    if (P_IsMobile()) RenderCorePopup(c);
    Frame(c, 0, 0, LW, LH, 0x13202e);
}
