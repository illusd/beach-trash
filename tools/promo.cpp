// 宣傳影片錄影：用真正的遊戲邏輯跑一段腳本（點垃圾、拖袋子、各模式…），
// 把每一格畫面（1440x810 RGB）和指標位置串流到 stdout，音樂和音效寫到 wav。
// g++ -std=c++17 -O2 tools/promo.cpp -o promo && ./promo out.wav > frames.bin
#include <clocale>
#include "../src/core.h"
#include "../src/softrender.h"
#include "../src/audio.h"
static u32 g_now = 100000;
static Synth g_syn, g_mus;   // 音效、音樂分開錄，方便配旁白時把音樂壓低
u32 Now() { return g_now; }
float MeasureW(int f, const std::wstring& s) { return SR_Measure(f, s); }
void P_Popup(const std::wstring& s) { CorePopup(s); }
bool P_Fullscreen() { return true; }
bool P_IsMobile() { return true; }
bool P_IsWeb() { return false; }
bool P_IsDemo() { return false; }
void P_OpenUrl(const char*) {}
bool P_CanExit() { return true; }
void P_Minimize() {}
// 多人房間：電腦版、手機版的連線在下一階段加上
void P_Room(const std::string& cmd) { if (cmd.compare(0, 4, "open") == 0 || cmd.compare(0, 4, "join") == 0) Game_RoomEvent("error 這個版本還不能連線，請先用網頁版開房"); else if (cmd == "list") Game_RoomEvent("list\n"); }
void P_Http(int, const char*, const std::string&, const std::string&, bool) {}
void P_ToggleFullscreen() {}
void P_Beep(int k) { g_syn.Play(k); }
void P_BeginGhost() {} void P_MoveGhost() {} int P_EndGhost() { return 2; } void P_ShowMenu() {} void P_Exit() {}
void P_SaveFile(const std::string&) {} std::string P_LoadFile() { return ""; }

static const int SW = 1440, SH = 810;
static u32 px[LW * LH];
static std::vector<u32> screen((size_t)SW * SH);
static std::vector<unsigned char> rgb((size_t)SW * SH * 3);
static std::vector<float> audio, music;
static int g_vscene = 0, g_sceneFrame = 0, g_total = 0;
static bool g_keepPath = false;
static float pX = 128, pY = 100, tX = 128, tY = 100; static bool pOn = false, pDown = false; static int tapAge = 999;

struct Hdr { int scene, sceneFrame, pointerOn, pressed, tapAge; float px, py; };
static void Filter();
static void Emit() {
    Filter();
    // 指標慢慢移向目標
    pX += (tX - pX) * 0.45f; pY += (tY - pY) * 0.45f;
    SR_Layout(SW, SH);
    Canvas c{ px, LW, LH }; Game_Render(c);
    SR_Compose(px, screen.data(), SW, SH, SW, false);
    for (size_t i = 0; i < screen.size(); i++) { u32 v = screen[i]; rgb[i * 3] = v >> 16 & 255; rgb[i * 3 + 1] = v >> 8 & 255; rgb[i * 3 + 2] = v & 255; }
    Hdr h{ g_vscene, g_sceneFrame, pOn, pDown, tapAge, pX, pY };
    fwrite(&h, sizeof(h), 1, stdout); fwrite(rgb.data(), 1, rgb.size(), stdout);
    float buf[1600]; g_syn.Render(buf, 1600, 3, false, true); audio.insert(audio.end(), buf, buf + 1600);
    g_mus.Render(buf, 1600, 3, true, false); music.insert(music.end(), buf, buf + 1600);
    g_now += (g_total % 3 == 2) ? 34 : 33; g_total++; g_sceneFrame++; tapAge++;
    Game_Update(); g_xmas = true; Filter();
}
static void Filter() {
    if (g_keepPath) {   // 場景 7：小海龜前面不要有垃圾、只留挖寶的彈窗
        for (size_t i = 0; i < g_trash.size();) { const Trash& t = g_trash[i]; if (t.x + 14 > g_turtle.x - 4 && t.x < g_turtle.x + 12) g_trash.erase(g_trash.begin() + i); else i++; }
        for (size_t i = 0; i < g_cpopQ.size();) { if (g_cpopQ[i].find(L"寶箱") == std::wstring::npos) g_cpopQ.erase(g_cpopQ.begin() + i); else i++; }
        g_toastUntil = 0;
    } else {
        for (size_t i = 0; i < g_cpopQ.size();) { if (g_cpopQ[i].find(L"完成") != std::wstring::npos || g_cpopQ[i].find(L"成就") != std::wstring::npos) g_cpopQ.erase(g_cpopQ.begin() + i); else i++; }
    }
}
static void Frames(int n) { for (int i = 0; i < n; i++) Emit(); }
static void VScene(int id) { g_vscene = id; g_sceneFrame = 0; }
static void Quiet() { g_nextEvent = g_now + 100000000; g_nextSpecial = g_now + 100000000; g_toastUntil = 0; }
static void MoveTo(float x, float y, int frames) { pOn = true; tX = x; tY = y; for (int i = 0; i < frames; i++) { if (pDown) Game_MouseMove(pX, pY); Emit(); } }
static void Tap(float x, float y) { tX = pX = x; tY = pY = y; Game_MouseMove(x, y); Game_MouseDown(x, y); Game_MouseUp(x, y); tapAge = 0; }
static void TrashCenter(const Trash& t, float& x, float& y) {
    x = t.x + SprW(TD[t.type].spr, t.lying) / 2.f; y = t.y + SprH(TD[t.type].spr, t.lying) / 2.f;
}
static int Nearest(float x, float y, float maxX = 200) {
    int best = -1; float bd = 1e9f;
    for (size_t i = 0; i < g_trash.size(); i++) { float cx, cy; TrashCenter(g_trash[i], cx, cy); if (cx > maxX || cy < 70) continue; float d = (cx - x) * (cx - x) + (cy - y) * (cy - y); if (d < bd) { bd = d; best = (int)i; } }
    return best;
}
static void FillBeach(int n) { while ((int)g_trash.size() < n && SpawnTrash()) {} for (auto& t : g_trash) { t.age = rand() % 30000; t.y = t.y0 - (int)((t.y0 - SEA_Y) * (float)t.age / DriftMs()); } }

int main(int argc, char** argv) {
    setlocale(LC_ALL, "C.UTF-8");
    const char* wavPath = argc > 1 ? argv[1] : "promo.wav";
    FILE* ff = fopen("src/android/assets/font.otf", "rb");
    std::vector<unsigned char> fd; if (ff) { int ch; while ((ch = fgetc(ff)) != EOF) fd.push_back((unsigned char)ch); fclose(ff); }
    if (!g_font.Load(std::move(fd))) { fprintf(stderr, "font load failed\n"); return 1; }
    g_syn.Init(48000); g_mus.Init(48000);
    srand(11); Game_Init();
    S.themeAuto = 0; S.theme = 0; GenBeach(0); S.money = 128; S.level = 4; S.xp = 20; S.wheelDay = DayNum(time(nullptr));
    g_now += LOAD_MS + 200; Game_Update(); g_xmas = true; g_cpopQ.clear(); g_cpopOn = false;

    // 1. 沙灘被垃圾淹沒（2.5 秒）
    StartCasual(); g_trash.clear(); FillBeach(44); S.hasBag = false; Quiet();
    VScene(1); for (int i = 0; i < 75; i++) { g_toastUntil = 0; Emit(); }

    // 2. 點一下就撿起來（4.5 秒）：連擊到 15 觸發狂熱時間
    GetBag(); Quiet(); g_cpopQ.clear(); g_cpopOn = false;
    VScene(2); pOn = true; pX = tX = 60; pY = tY = 110;
    for (int k = 0; k < 19; k++) {
        int i = Nearest(pX, pY); if (i < 0) break;
        float x, y; TrashCenter(g_trash[i], x, y);
        MoveTo(x, y, 4); Tap(x, y); g_toastUntil = 0; Frames(3);
    }
    while (g_sceneFrame < 135) { g_toastUntil = 0; Emit(); }

    // 3. 拖袋子去回收桶換錢（3 秒）
    VScene(3); Quiet(); g_cpopQ.clear(); g_cpopOn = false;
    MoveTo(BAG_CX, (g_bagTop + BAG_BOTTOM) / 2.f, 10);
    Game_MouseMove(pX, pY); Game_MouseDown(pX, pY); pDown = true; tapAge = 0;
    for (int i = 1; i <= 24; i++) { float u = i / 24.f; tX = BAG_CX + (210 - BAG_CX) * u; tY = (g_bagTop + BAG_BOTTOM) / 2.f + (126 - (g_bagTop + BAG_BOTTOM) / 2.f) * u - sinf(u * 3.14159f) * 18; Game_MouseMove(pX, pY); Emit(); }
    for (int i = 0; i < 4; i++) { Game_MouseMove(pX, pY); Emit(); }
    g_cpopQ.clear(); g_cpopOn = false; Game_MouseUp(pX, pY); pDown = false; tapAge = 0;
    while (g_sceneFrame < 90) { g_toastUntil = 0; Emit(); }
    pOn = false;

    // 4a. 首頁：四種模式（1.2 秒）
    g_scene = SC_TITLE; g_ov = OV_NONE; Quiet(); g_cpopQ.clear(); g_cpopOn = false;
    VScene(4); Frames(36);

    // 4b. 限時挑戰（1.5 秒）
    StartRun(GM_TA); for (int i = 0; i < 300; i++) { g_now += 33; Game_Update(); } Quiet(); g_toastUntil = 0; g_cpopQ.clear(); g_cpopOn = false;
    VScene(5); pOn = true; pX = tX = 120; pY = tY = 110;
    while (g_sceneFrame < 45) {
        int i = Nearest(pX, pY, 250); if (i < 0) { Emit(); continue; }
        float x, y; TrashCenter(g_trash[i], x, y); MoveTo(x, y, 3); Tap(x, y); g_toastUntil = 0; Frames(1);
    }

    // 4c. 分類挑戰（1.8 秒）
    LeaveRunToTitle(); StartRun(GM_SORT); for (int i = 0; i < 90; i++) { g_now += 33; Game_Update(); } Quiet(); g_cpopQ.clear(); g_cpopOn = false;
    VScene(6);
    for (int k = 0; k < 3 && g_sceneFrame < 54; k++) {
        int i = Nearest(pX, pY, 250); if (i < 0) break;
        float x, y; TrashCenter(g_trash[i], x, y); MoveTo(x, y, 4);
        int bin = CAT[g_trash[i].type];
        Game_MouseMove(x, y); Game_MouseDown(x, y); pDown = true; tapAge = 0;
        MoveTo(14 + bin * 58 + 25, 124, 9);
        Game_MouseUp(pX, pY); pDown = false; g_toastUntil = 0; Frames(1);
    }
    while (g_sceneFrame < 54) Emit();
    pOn = false;

    // 5. 沙灘上的驚喜（4 秒）：海豚、小海龜、聖誕禮物、寶藏
    LeaveRunToTitle(); StartCasual(); g_trash.clear(); FillBeach(16); Quiet(); g_cpopQ.clear(); g_cpopOn = false;
    for (size_t i = 0; i < g_trash.size();) { const Trash& t = g_trash[i]; if (t.x > 70 && t.x < 110) g_trash.erase(g_trash.begin() + i); else i++; }
    g_turtle.on = true; g_turtle.x = 88; g_turtle.y = 132; g_turtle.stuckMs = 0;
    g_specials.clear();
    { Special d{}; d.kind = SPC_DOLPHIN; d.x = 140; d.dir = 1; d.t0 = g_now + 300; d.until = g_now + 6000; g_specials.push_back(d);
      Special g{}; g.kind = SPC_GIFT; g.x = 160; g.y = 112; g.t0 = g_now; g.until = g_now + 60000; g_specials.push_back(g); }
    g_treasure.on = true; g_treasure.x = 40; g_treasure.y = 120; g_treasure.hits = 0; g_treasure.until = g_now + 60000;
    g_keepPath = true; VScene(7); pOn = true; pX = tX = 120; pY = tY = 90;
    Frames(14);
    { float x, y; SpecialPos(g_specials[0], g_now + 330, x, y); MoveTo(x + 6, y + 3, 10); SpecialPos(g_specials[0], g_now, x, y); Tap(x + 6, y + 3); }
    Frames(18);
    for (auto& p : g_specials) if (p.kind == SPC_GIFT) { MoveTo(p.x + 4, p.y + 5, 10); Tap(p.x + 4, p.y + 5); break; }
    Frames(18);
    MoveTo(g_treasure.x, g_treasure.y, 10);
    for (int k = 0; k < 5; k++) { Tap(g_treasure.x, g_treasure.y); Frames(4); }
    while (g_sceneFrame < 120) { Emit(); }
    pOn = false;
    g_keepPath = false;

    // 6. 商店：袋子造型、成就（3.5 秒）
    S.money = 560; S.skinsOwned = 0x7; g_ov = OV_SHOP; g_shopTab = 1; g_cpopQ.clear(); g_cpopOn = false; Quiet();
    VScene(8); Frames(22);
    pOn = true; pX = tX = 150; pY = tY = 90;
    {   // 點黃金袋子的按鈕：從畫面上的按鈕位置找
        float bx = 0, by = 0; for (auto& b : g_btns) if (b.id == B_SKIN4) { bx = (b.x0 + b.x1) / 2.f; by = (b.y0 + b.y1) / 2.f; }
        MoveTo(bx, by, 10); tapAge = 0; OnButton(B_SKIN4);
    }
    Frames(28); pOn = false;
    S.ach |= 0x0F3A5u; g_ov = OV_STATS; g_statTab = 1;
    while (g_sceneFrame < 105) Emit();

    // 7. 結尾：下載（3.5 秒）
    g_ov = OV_NONE; g_cpopQ.clear(); g_cpopOn = false; S.bagSkin = 4; g_bagSkin = 4; Quiet();
    VScene(9); for (int i = 0; i < 140; i++) { g_toastUntil = 0; Emit(); }

    // 音訊：sfx 和 music 兩個檔，用同一個倍率（保留相對音量）
    float peak = 1e-6f; for (float v : audio) peak = std::max(peak, fabsf(v)); for (float v : music) peak = std::max(peak, fabsf(v));
    auto writeWav = [&](const std::string& path, const std::vector<float>& a) {
        FILE* w = fopen(path.c_str(), "wb");
        int n = (int)a.size(), sr = 48000, bytes = n * 2;
        auto u32w = [&](uint32_t v) { fwrite(&v, 4, 1, w); }; auto u16w = [&](uint16_t v) { fwrite(&v, 2, 1, w); };
        fwrite("RIFF", 1, 4, w); u32w(36 + bytes); fwrite("WAVEfmt ", 1, 8, w); u32w(16); u16w(1); u16w(1); u32w(sr); u32w(sr * 2); u16w(2); u16w(16);
        fwrite("data", 1, 4, w); u32w(bytes);
        for (float v : a) { int x = (int)lroundf(v / peak * 0.89f * 32767); u16w((uint16_t)(int16_t)std::max(-32767, std::min(32767, x))); }
        fclose(w);
    };
    writeWav(std::string(wavPath) + ".sfx.wav", audio); writeWav(std::string(wavPath) + ".music.wav", music);
    fprintf(stderr, "frames %d, audio peak %.3f\n", g_total, peak);
    return 0;
}
