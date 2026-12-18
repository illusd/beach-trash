// 把遊戲裡的像素精靈輸出成圖片（官網用）：./sprites out_dir
#include "../src/core.h"
u32 Now() { return 0; }
float MeasureW(int f, const std::wstring& s) { return s.size() * FONT_PX[f]; }
void P_Popup(const std::wstring&) {} bool P_Fullscreen() { return false; } bool P_IsMobile() { return false; } bool P_IsWeb() { return false; }
bool P_IsDemo() { return false; } void P_OpenUrl(const char*) {}
bool P_CanExit() { return false; } void P_Minimize() {} // 多人房間：電腦版、手機版的連線在下一階段加上
void P_Room(const std::string& cmd) { if (cmd.compare(0, 4, "open") == 0 || cmd.compare(0, 4, "join") == 0) Game_RoomEvent("error 這個版本還不能連線，請先用網頁版開房"); else if (cmd == "list") Game_RoomEvent("list\n"); }
void P_Http(int, const char*, const std::string&, const std::string&, bool) {}
void P_ToggleFullscreen() {} void P_Beep(int) {} void P_BeginGhost() {} void P_MoveGhost() {} int P_EndGhost() { return 0; }
void P_ShowMenu() {} void P_Exit() {} void P_SaveFile(const std::string&) {} std::string P_LoadFile() { return ""; }
static void Out(const char* dir, const char* name, int w, int h, std::function<void(Canvas&)> fn) {
    std::vector<u32> px(w * h, 0xFF00FF); Canvas c{ px.data(), w, h }; fn(c);
    char fn2[256]; snprintf(fn2, sizeof(fn2), "%s/%s.ppm", dir, name);
    FILE* f = fopen(fn2, "wb"); fprintf(f, "P6 %d %d 255\n", w, h);
    for (u32 v : px) { fputc(v >> 16 & 255, f); fputc(v >> 8 & 255, f); fputc(v & 255, f); } fclose(f);
}
int main(int, char** argv) {
    InitSprites();
    const char* d = argv[1];
    const char* names[NT] = { "water", "cola", "beer", "juice", "can", "pbag", "cup", "flip", "net", "chips", "tire", "msg" };
    for (int i = 0; i < NT; i++) { const Spr& s = TD[i].spr; Out(d, names[i], s.w, s.h, [&](Canvas& c) { DrawSpr(c, s, 0, 0); }); }
    Out(d, "coin", 8, 8, [](Canvas& c) { DrawSpr(c, SP_COIN, 0, 0); });
    Out(d, "crab", 11, 7, [](Canvas& c) { DrawSpr(c, SP_CRAB[0], 0, 0); });
    Out(d, "gull", 11, 5, [](Canvas& c) { DrawSpr(c, SP_GULL[0], 0, 0); });
    Out(d, "star", 5, 5, [](Canvas& c) { DrawSpr(c, SP_STAR, 0, 0); });
    Out(d, "bag", 30, 32, [](Canvas& c) { DrawBag(c, 15, 31, 1.f, true, false, 0); });
    Out(d, "turtle", 7, 8, [](Canvas& c) { DrawSpr(c, SP_TURTLE[0], 0, 0); });
    Out(d, "chest", 10, 8, [](Canvas& c) { DrawSpr(c, SP_CHEST, 0, 0); });
    Out(d, "bag_gold", 30, 32, [](Canvas& c) { g_bagSkin = 4; DrawBag(c, 15, 31, 1.f, true, false, 0); g_bagSkin = 0; });
    Out(d, "dolphin", 12, 6, [](Canvas& c) { DrawSpr(c, SP_DOLPHIN, 0, 0); });
    Out(d, "barrel", 9, 11, [](Canvas& c) { DrawSpr(c, SP_BARREL, 0, 0); });
    Out(d, "gift", 9, 9, [](Canvas& c) { DrawSpr(c, SP_GIFT, 0, 0); });
    Out(d, "bin", 22, 24, [](Canvas& c) { DrawBin(c, 3, 19, 23, false); });
    return 0;
}
