// Linux 預覽工具：用和 Android 版相同的 softrender 畫出每個畫面，方便檢查排版。
// g++ -std=c++17 -O2 -Isrc tools/preview.cpp -o preview && ./preview out_dir [mobile]
#include <clocale>
#include "../src/core.h"
#include "../src/softrender.h"
static u32 g_now = 100000; static bool g_fsFake = false, g_mobile = false;
u32 Now() { return g_now; }
float MeasureW(int f, const std::wstring& s) { return SR_Measure(f, s); }
void P_Popup(const std::wstring& s) { if (g_mobile) CorePopup(s); }
bool P_Fullscreen() { return g_mobile || g_fsFake; }
bool P_IsMobile() { return g_mobile; }
bool P_IsWeb() { return false; }
bool P_IsDemo() { return getenv("BT_DEMO") != nullptr; }
void P_OpenUrl(const char*) {}
bool P_CanExit() { return true; }
void P_Minimize() {}
void P_Http(int, const char*, const std::string&, const std::string&, bool) {}
void P_ToggleFullscreen() { g_fsFake = !g_fsFake; }
void P_Beep(int) {} void P_BeginGhost() {} void P_MoveGhost() {} int P_EndGhost() { return 2; } void P_ShowMenu() {} void P_Exit() {}
void P_SaveFile(const std::string&) {} std::string P_LoadFile() { return ""; }
static u32 px[LW * LH];
static const char* g_dir;
static int SW = 1600, SH = 720;   // 預設 20:9 手機螢幕
static std::vector<u32> screen;
static void dump(const char* name) {
    SR_Layout(SW, SH);
    Canvas c{ px, LW, LH }; Game_Render(c);
    SR_Compose(px, screen.data(), SW, SH, SW, false);
    char fn[512]; snprintf(fn, sizeof(fn), "%s/%s.ppm", g_dir, name);
    FILE* f = fopen(fn, "wb"); fprintf(f, "P6 %d %d 255\n", SW, SH);
    for (u32 v : screen) { fputc(v >> 16 & 255, f); fputc(v >> 8 & 255, f); fputc(v & 255, f); }
    fclose(f);
}
static void step(int ms) { for (int i = 0; i < ms / 33; i++) { g_now += 33; Game_Update(); } }
int main(int argc, char** argv) {
    setlocale(LC_ALL, "C.UTF-8");
    g_dir = argc > 1 ? argv[1] : ".";
    g_mobile = argc > 2 && argv[2][0] == 'm';
    if (argc > 4) { SW = atoi(argv[3]); SH = atoi(argv[4]); }
    screen.assign((size_t)SW * SH, 0);
    FILE* ff = fopen("src/android/assets/font.otf", "rb");
    std::vector<unsigned char> fd; if (ff) { int ch; while ((ch = fgetc(ff)) != EOF) fd.push_back((unsigned char)ch); fclose(ff); }
    if (!g_font.Load(std::move(fd))) { fprintf(stderr, "font load failed\n"); return 1; }
    srand(3); Game_Init();
    g_now += 1300; Game_Update(); dump("01_loading");
    step(1500); dump("02_title");
    StartCasual(); dump("03_casual_nobag");
    GetBag();
    for (int i = 0; i < 10 && !g_trash.empty(); i++) { PickAt((int)g_trash.size() - 1); g_now += 300; Game_Update(); }
    g_goldenUntil = g_now + 12000; g_crabs.push_back({ 90, 110, 1, g_now, false }); g_gulls.push_back({ 100, 22, 1, g_now });
    step(300); dump("04_casual");
    for (int k = 0; k < 6; k++) SpawnTrash();
    for (auto& t : g_trash) t.age = DriftMs() - 5000 - (rand() % 20000);
    g_stormUntil = g_now + 15000; g_goldenUntil = 0;
    step(4000); dump("04b_storm_drift");
    g_stormUntil = 0;
    S.money = 620; g_ov = OV_SETTINGS; dump("05_settings");
    g_ov = OV_QUESTS; S.qProg[0] = 1; dump("06_quests");
    g_ov = OV_BOOK; dump("07_book");
    g_ov = OV_SHOP; dump("08_shop");
    g_ov = OV_HELP; dump("09_help");
    g_ov = OV_SYNC; dump("09b_sync"); S.syncCode = "731942058816"; g_syncStatus = L"已同步"; dump("09c_sync_linked");
    S.syncCode.clear(); g_syncEntering = true; g_syncEntry = "73194"; dump("09d_sync_enter"); g_syncEntering = false;
    g_ov = OV_PAUSE; dump("09e_pause_casual"); g_ov = OV_NONE;
    S.themesOwned = 7; S.theme = 1; GenBeach(1); dump("10_sunset");
    S.theme = 2; GenBeach(2); step(3000); dump("11_night");
    S.theme = 0; GenBeach(0);
    StartRun(GM_TA); step(20000); for (int i = 0; i < 8 && !g_trash.empty(); i++) { PickAt((int)g_trash.size() - 1); g_now += 200; } dump("12_timeattack");
    step(42000); dump("13_result");
    return 0;
}
