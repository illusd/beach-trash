// 軟體繪製：把 256x144 的像素畫面放大貼到手機螢幕，並用 stb_truetype 畫中文字
// （Android 版使用；Linux 上的預覽工具也用同一份程式碼）
#pragma once
#include "core.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#include <unordered_map>

struct Glyph { int w = 0, h = 0, xoff = 0, yoff = 0; float adv = 0; std::vector<unsigned char> bmp; };
struct FontR {
    std::vector<unsigned char> data;
    stbtt_fontinfo info;
    bool ok = false;
    int ascent = 0, descent = 0, lineGap = 0;
    std::unordered_map<uint64_t, Glyph> cache;
    bool Load(std::vector<unsigned char>&& d) {
        data = std::move(d);
        if (data.empty()) return false;
        int off = stbtt_GetFontOffsetForIndex(data.data(), 0);
        if (off < 0) return false;
        ok = stbtt_InitFont(&info, data.data(), off) != 0;
        if (ok) stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return ok;
    }
    float Scale(int px) { return stbtt_ScaleForMappingEmToPixels(&info, (float)px); }
    const Glyph& Get(uint32_t cp, int px) {
        uint64_t key = ((uint64_t)px << 32) | cp;
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        if (cache.size() > 3000) cache.clear();
        Glyph g;
        float sc = Scale(px);
        int gi = stbtt_FindGlyphIndex(&info, (int)cp);
        if (gi == 0 && cp == 0x3000) gi = stbtt_FindGlyphIndex(&info, ' ');
        int adv, lsb; stbtt_GetGlyphHMetrics(&info, gi, &adv, &lsb);
        g.adv = adv * sc;
        if (cp == 0x3000) g.adv = (float)px;   // 全形空白
        unsigned char* b = stbtt_GetGlyphBitmap(&info, sc, sc, gi, &g.w, &g.h, &g.xoff, &g.yoff);
        if (b) { g.bmp.assign(b, b + g.w * g.h); stbtt_FreeBitmap(b, nullptr); }
        return cache.emplace(key, std::move(g)).first->second;
    }
    float Measure(const std::wstring& s, int px) { float w = 0; for (wchar_t ch : s) w += Get((uint32_t)ch, px).adv; return w; }
    void Draw(u32* dst, int W, int H, int stride, float x, float baseline, const std::wstring& s, int px, u32 col) {
        int cr = (col >> 16) & 255, cg = (col >> 8) & 255, cb = col & 255;
        float pen = x;
        for (wchar_t ch : s) {
            const Glyph& g = Get((uint32_t)ch, px);
            int gx = (int)lroundf(pen) + g.xoff, gy = (int)lroundf(baseline) + g.yoff;
            for (int j = 0; j < g.h; j++) {
                int yy = gy + j; if (yy < 0 || yy >= H) continue;
                u32* row = dst + (size_t)yy * stride;
                const unsigned char* src = &g.bmp[(size_t)j * g.w];
                for (int i = 0; i < g.w; i++) {
                    int a = src[i]; if (!a) continue;
                    int xx = gx + i; if (xx < 0 || xx >= W) continue;
                    u32 d = row[xx];
                    int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
                    dr += (cr - dr) * a / 255; dg += (cg - dg) * a / 255; db += (cb - db) * a / 255;
                    row[xx] = (d & 0xFF000000u) | (dr << 16) | (dg << 8) | db;
                }
            }
            pen += g.adv;
        }
    }
};

static FontR g_font;
static float g_srS = 1, g_srOx = 0, g_srOy = 0;
static void SR_Layout(int W, int H) {
    g_srS = std::min(W / (float)LW, H / (float)LH);
    g_srOx = (W - LW * g_srS) / 2; g_srOy = (H - LH * g_srS) / 2;
}
static int SR_Px(int font) { return std::max(4, (int)lroundf(FONT_PX[font] * g_srS)); }
static float SR_Measure(int font, const std::wstring& s) {
    if (!g_font.ok) return s.size() * FONT_PX[font];
    return g_font.Measure(s, SR_Px(font)) / g_srS;
}
static inline u32 SwapRB(u32 v) { return ((v & 0xFF) << 16) | (v & 0xFF00) | ((v >> 16) & 0xFF); }

// 把畫布貼到 dst（dst 每個像素是 0x00RRGGBB；swapRB=true 時最後轉成 Android 的 RGBX 位元組順序）
static void SR_Compose(const u32* src, u32* dst, int W, int H, int stride, bool swapRB) {
    static std::vector<int> xmap; xmap.resize(W);
    for (int x = 0; x < W; x++) {
        int lx = (int)floorf((x - g_srOx) / g_srS);
        xmap[x] = lx < 0 ? 1 : (lx >= LW ? LW - 2 : lx);   // 兩側黑邊改成延伸畫面邊緣
    }
    // 螢幕比 16:9 寬時，兩側用變暗的沙灘背景補滿（不延伸介面）
    int left = std::max(0, (int)ceilf(g_srOx)), right = std::min(W, (int)floorf(g_srOx + LW * g_srS));
    for (int y = 0; y < H; y++) {
        int ly = (int)floorf((y - g_srOy) / g_srS);
        ly = ly < 0 ? 1 : (ly >= LH ? LH - 2 : ly);
        const u32* s = src + ly * LW;
        const u32* b = g_bg + ly * LW;
        u32* d = dst + (size_t)y * stride;
        for (int x = 0; x < left; x++) { u32 v = b[(left - x) / 3 % 40 + 2]; d[x] = 0xFF000000u | Mix(v, 0x0a1020, 0.45f); }
        for (int x = left; x < right; x++) d[x] = 0xFF000000u | s[xmap[x]];
        for (int x = right; x < W; x++) { u32 v = b[LW - 3 - (x - right) / 3 % 40]; d[x] = 0xFF000000u | Mix(v, 0x0a1020, 0.45f); }
    }
    if (g_font.ok) {
        int o = std::max(1, (int)lroundf(g_srS * 0.45f));
        for (auto& t : g_texts) {
            int px = SR_Px(t.font);
            float sc = g_font.Scale(px);
            float x0 = t.x0 * g_srS + g_srOx, x1 = t.x1 * g_srS + g_srOx;
            float y0 = t.y0 * g_srS + g_srOy, y1 = t.y1 * g_srS + g_srOy;
            float w = g_font.Measure(t.s, px);
            float x = t.align == 1 ? x0 : (t.align == 2 ? x1 - w : (x0 + x1 - w) / 2);
            float lineH = (g_font.ascent - g_font.descent) * sc;
            float base = (y0 + y1) / 2 - lineH / 2 + g_font.ascent * sc;
            for (int dy = -o; dy <= o; dy += o) for (int dx = -o; dx <= o; dx += o)
                if (dx || dy) g_font.Draw(dst, W, H, stride, x + dx, base + dy, t.s, px, 0x0a0e18);
            g_font.Draw(dst, W, H, stride, x, base, t.s, px, t.col);
        }
    }
    if (swapRB) for (int y = 0; y < H; y++) { u32* d = dst + (size_t)y * stride; for (int x = 0; x < W; x++) d[x] = 0xFF000000u | SwapRB(d[x]); }
}
