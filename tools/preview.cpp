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
// 多人房間：電腦版、手機版的連線在下一階段加上
void P_Room(const std::string& cmd) { if (cmd.compare(0, 4, "open") == 0 || cmd.compare(0, 4, "join") == 0) Game_RoomEvent("error 這個版本還不能連線，請先用網頁版開房"); else if (cmd == "list") Game_RoomEvent("list\n"); }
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
    // ---- v2.5 新畫面
    LeaveRunToTitle(); S.wheelDay = 0; S.bestSort = 34; g_now += 3000; Game_Update(); g_cpopQ.clear(); g_cpopOn = false; dump("20_title4");
    StartRun(GM_SORT); step(6000); g_toastUntil = 0;
    if (!g_trash.empty()) { g_held = g_trash.back(); g_trash.pop_back(); g_holding = true; g_heldX = 100; g_heldY = 118; g_mx = 100; g_my = 118; g_mouseIn = true; }
    g_score = 18; g_sortRight = 9; g_sortWrong = 1; g_combo = 4; g_lastPickT = g_now; dump("21_sort");
    g_holding = false; LeaveRunToTitle(); StartCasual(); GetBag();
    g_turtle.on = true; g_turtle.x = 120; g_turtle.y = 100; g_turtle.stuckMs = 2000;
    g_treasure.on = true; g_treasure.x = 60; g_treasure.y = 112; g_treasure.hits = 2; g_treasure.until = g_now + 30000;
    g_feverUntil = g_now + 6000; S.bagSkin = 4; g_bagSkin = 4; S.bagCount = 20; g_toastUntil = 0; g_cpopQ.clear(); g_cpopOn = false;
    dump("22_casual_events");
    S.money = 450; S.skinsOwned = 3; g_ov = OV_SHOP; g_shopTab = 1; dump("23_shop_skins"); g_shopTab = 0;
    g_ov = OV_STATS; g_statTab = 0; S.turtles = 2; S.chests = 1; dump("24_stats"); g_statTab = 1; S.ach = 0x5A5A5; dump("25_ach");
    g_ov = OV_WHEEL; g_wheelAngle = -30; dump("26_wheel");
    g_ov = OV_RANK; g_rankStatus.clear(); g_rankRows.clear();
    const wchar_t* nm[] = { L"勇敢的海龜#123", L"快樂的螃蟹#77", L"閃亮的海豚#901", L"認真的小魚#5", L"酷酷的鯨魚#640" };
    for (int i = 0; i < 5; i++) g_rankRows.push_back({ i + 1, nm[i], 120 - i * 17, i == 3 });
    g_myRank = 4; S.bestTA = 69; dump("27_rank");
    g_ov = OV_NONE; LeaveRunToTitle(); StartRun(GM_SORT); step(61000); dump("28_sort_result");
    // ---- v2.6
    LeaveRunToTitle(); g_xmas = true; g_globalTotal = 13480; S.globalPend = 12; S.level = 6; S.bagSkin = 0; g_bagSkin = 0; S.wheelDay = DayNum(time(nullptr));
    dump("30_title_xmas");
    StartCasual(); g_specials.clear(); g_cpopQ.clear(); g_cpopOn = false; g_toastUntil = 0;
    { Special d{}; d.kind = SPC_DOLPHIN; d.x = 60; d.dir = 1; d.t0 = g_now - 800; d.until = g_now + 4000; g_specials.push_back(d);
      Special b{}; b.kind = SPC_BARREL; b.x = 110; b.y = 108; b.hits = 3; b.t0 = g_now - 2000; b.until = g_now + 40000; g_specials.push_back(b);
      Special g{}; g.kind = SPC_GIFT; g.x = 160; g.y = 120; g.t0 = g_now; g.until = g_now + 40000; g_specials.push_back(g); }
    g_turtle.on = false; g_treasure.on = false; g_feverUntil = 0; dump("31_xmas_casual");
    g_xmas = false; GenBeach(2); g_specials.clear();
    { Special st{}; st.kind = SPC_STAR; st.x = 200; st.y = 8; st.t0 = g_now - 600; st.until = g_now + 3000; g_specials.push_back(st); }
    dump("32_night_star"); GenBeach(0); g_specials.clear();
    S.facts = 0x2F5u; S.msgBottles = 9; S.dolphins = 3; S.barrels = 1; S.gifts = 4; S.stars = 1;
    g_ov = OV_STATS; g_statTab = 0; dump("33_stats"); g_statTab = 2; S.ach |= 0x500000u; dump("34_ach2");
    g_ov = OV_BOOK; g_bookTab = 1; g_factPage = 0; dump("35_facts"); g_bookTab = 0;
    g_ov = OV_NONE; CorePopup(std::wstring(L"漂流瓶裡的新知識：") + FACTS[6] + L" +$10"); g_toastUntil = 0; g_now += 100; Game_Update(); dump("36_fact_popup");
    g_ov = OV_NICK; g_pickA = 2; g_pickB = 5; dump("40_nick");
    // 帳號、打字、自己取名字、打掃阿姨
    g_ov = OV_SYNC; g_form = FORM_NONE; S.acct.clear(); S.syncCode = "731942058816"; dump("50_account");
    FormOpen(FORM_LOGIN); for (char ch : std::string("beachfan_88")) FormType((unsigned char)ch); FormType(9); for (char ch : std::string("Secret12")) FormType((unsigned char)ch); dump("51_login");
    FormOpen(FORM_REG); g_fShift = true; dump("52_register");
    g_form = FORM_NONE; S.acct = "beachfan_88"; g_syncStatus = L"已同步"; g_syncOkAt = g_now - 3000; g_pin = "48213907"; g_pinUntil = g_now + 590000; dump("53_account_in");
    g_ov = OV_NICK; FormOpen(FORM_NAME); for (wchar_t ch : std::wstring(L"海灘小英雄")) FormType((unsigned)ch); dump("54_custom_name");
    FormSubmit(); g_ov = OV_RANK; dump("55_rank_custom");
    g_ov = OV_SHOP; g_shopTab = 2; S.money = 6200; dump("56_shop_auntie");
    OnButton(B_AUNTIE); dump("57_shop_auntie_on"); g_shopTab = 0;
    g_ov = OV_NONE; LeaveRunToTitle(); StartCasual(); for (int k = 0; k < 12; k++) SpawnTrash();
    step(3000); dump("58_auntie_working"); step(6000); dump("59_auntie_more");
    printf("auntie picked: money=%d picked=%d trash=%d\n", S.money, S.picked, (int)g_trash.size());
    return 0;
}
