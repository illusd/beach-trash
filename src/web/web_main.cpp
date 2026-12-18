// 海灘撿瓶子 — 網頁版平台層（WebAssembly，clang --target=wasm32-wasi）
#define BT_WEB 1
#include "../core.h"
#include "../softrender.h"
#include "../audio.h"

#define IMPORT(n) __attribute__((import_module("env"), import_name(n)))
#define EXPORT(n) extern "C" __attribute__((export_name(n)))
extern "C" {
IMPORT("js_now") double js_now();
IMPORT("js_save") void js_save(const char* p, int n);
IMPORT("js_load_len") int js_load_len();
IMPORT("js_load") void js_load(char* p);
IMPORT("js_http") void js_http(int id, const char* method, const char* path, int plen, const char* body, int blen, int keepalive);
IMPORT("js_fullscreen") void js_fullscreen();
IMPORT("js_open_url") void js_open_url(const char* p, int n);
IMPORT("js_room") void js_room(const char* p, int n);
}
// libc++ 需要的例外處理符號（這裡不使用例外）
extern "C" void* __cxa_allocate_exception(size_t) { abort(); }
extern "C" void __cxa_throw(void*, void*, void (*)(void*)) { abort(); }

static Synth g_synth; static bool g_synthReady = false;
u32 Now() { return (u32)(uint64_t)js_now(); }
float MeasureW(int font, const std::wstring& s) { return SR_Measure(font, s); }
void P_Popup(const std::wstring& s) { CorePopup(s); }
bool P_Fullscreen() { return true; }
bool P_IsMobile() { return true; }
bool P_IsWeb() { return true; }
bool P_IsDemo() { return false; }   // 網頁版也是完整版
void P_OpenUrl(const char* url) { js_open_url(url, (int)strlen(url)); }
bool P_CanExit() { return false; }
void P_Minimize() {}
void P_ToggleFullscreen() { js_fullscreen(); }
void P_Beep(int k) { if (!S.mute && g_synthReady) g_synth.Play(k); }
void P_BeginGhost() {} void P_MoveGhost() {} int P_EndGhost() { return 1; } void P_ShowMenu() {} void P_Exit() {}
void P_SaveFile(const std::string& d) { js_save(d.data(), (int)d.size()); }
std::string P_LoadFile() { int n = js_load_len(); if (n <= 0) return ""; std::string s(n, '\0'); js_load(&s[0]); return s; }
void P_Room(const std::string& cmd) { js_room(cmd.data(), (int)cmd.size()); }
void P_Http(int id, const char* method, const std::string& path, const std::string& body, bool blocking) {
    js_http(id, method, path.data(), (int)path.size(), body.data(), (int)body.size(), blocking ? 1 : 0);
}

static u32 g_px[LW * LH];
static std::vector<u32> g_screen;
static std::vector<unsigned char> g_fontBuf;
static std::vector<char> g_httpBuf;
static std::vector<float> g_audioBuf;

EXPORT("bt_font_buf") unsigned char* bt_font_buf(int n) { g_fontBuf.resize(n); return g_fontBuf.data(); }
EXPORT("bt_init") void bt_init(int tzOffsetMin) {
    g_tzOffsetSec = tzOffsetMin * 60;
    g_font.Load(std::move(g_fontBuf));
    srand((unsigned)time(nullptr) ^ Now());
    Game_Init();
}
EXPORT("bt_frame") u32* bt_frame(int w, int h) {
    if ((int)g_screen.size() != w * h) g_screen.assign((size_t)w * h, 0);
    Game_Update();
    SR_Layout(w, h);
    Canvas c{ g_px, LW, LH };
    Game_Render(c);
    SR_Compose(g_px, g_screen.data(), w, h, w, true);   // RGBA 位元組順序
    static u32 lastSave = 0;
    if (g_dirty && Now() - lastSave > 5000) { SaveNow(); lastSave = Now(); }
    return g_screen.data();
}
EXPORT("bt_mouse") void bt_mouse(int type, float x, float y) {
    float lx = (x - g_srOx) / g_srS, ly = (y - g_srOy) / g_srS;
    if (type == 0) { g_mouseIn = true; Game_MouseMove(lx, ly); Game_MouseDown(lx, ly); }
    else if (type == 1) Game_MouseMove(lx, ly);
    else if (type == 2) Game_MouseUp(lx, ly);
    else { Game_CancelDrag(); g_mouseIn = false; }
}
EXPORT("bt_hover_end") void bt_hover_end() { g_mouseIn = false; }
EXPORT("bt_key") void bt_key(int k) { Game_Key(k); }
static std::vector<char> g_roomBuf;
EXPORT("bt_room_buf") char* bt_room_buf(int n) { g_roomBuf.resize(n + 1); return g_roomBuf.data(); }
EXPORT("bt_room_event") void bt_room_event(int n) { Game_RoomEvent(std::string(g_roomBuf.data(), n)); }
EXPORT("bt_char") void bt_char(int ch) { Game_Char((unsigned)ch); }
EXPORT("bt_get_bag") void bt_get_bag() { GetBag(); }
EXPORT("bt_visible") void bt_visible(int v) { g_visible = v != 0; if (!v) { SaveNow(); Game_SyncFlush(); } }
EXPORT("bt_save") void bt_save() { SaveNow(); }
EXPORT("bt_audio") float* bt_audio(int frames, int sr) {
    if (!g_synthReady) { g_synth.Init(sr); g_synthReady = true; }
    if ((int)g_audioBuf.size() < frames) g_audioBuf.resize(frames);
    g_synth.Render(g_audioBuf.data(), frames, g_musicTrack, !S.musicOff && g_visible, !S.mute);
    return g_audioBuf.data();
}
EXPORT("bt_http_buf") char* bt_http_buf(int n) { g_httpBuf.resize(n + 1); return g_httpBuf.data(); }
EXPORT("bt_http_done") void bt_http_done(int id, int status, int n) {
    std::string body(g_httpBuf.data(), g_httpBuf.data() + std::max(0, std::min(n, (int)g_httpBuf.size())));
    Game_HttpDone(id, status, body);
}
