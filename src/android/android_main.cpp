// 海灘撿瓶子 — Android 平台層（純 C++，NativeActivity，不需要 Java）
#include <android_native_app_glue.h>
#include <android/native_window.h>
#include <android/native_activity.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <aaudio/AAudio.h>
#include <time.h>
#include <unistd.h>
#include <mutex>
#include "../core.h"
#include "../softrender.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "BeachTrash", __VA_ARGS__)

static android_app* g_app;
static ANativeWindow* g_window = nullptr;
static bool g_resumed = false;
static u32 g_px[LW * LH];

// ---------------------------------------------------------------- 平台介面
u32 Now() {
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u32)((unsigned long long)ts.tv_sec * 1000ull + ts.tv_nsec / 1000000);
}
float MeasureW(int font, const std::wstring& s) { return SR_Measure(font, s); }
void P_Popup(const std::wstring& s) { CorePopup(s); }
bool P_Fullscreen() { return true; }        // 手機一律全螢幕，用遊戲內回收桶
bool P_IsMobile() { return true; }
void P_ToggleFullscreen() {}
void P_BeginGhost() {}
void P_MoveGhost() {}
int  P_EndGhost() { return 1; }
void P_ShowMenu() {}
void P_Exit() { if (g_app) ANativeActivity_finish(g_app->activity); }

static std::string SavePath() { return std::string(g_app->activity->internalDataPath) + "/save2.txt"; }
void P_SaveFile(const std::string& data) {
    std::string path = SavePath(), tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return;
    fwrite(data.data(), 1, data.size(), f);
    fflush(f); fsync(fileno(f)); fclose(f);
    rename(tmp.c_str(), path.c_str());
}
std::string P_LoadFile() {
    FILE* f = fopen(SavePath().c_str(), "rb");
    if (!f) return "";
    std::string s; char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

// ---------------------------------------------------------------- 音效（AAudio + 8-bit 方波）
static AAudioStream* g_stream = nullptr;
static std::vector<float> g_snd[4];
struct Voice { int snd; size_t pos; };
static Voice g_voices[8]; static int g_nv = 0;
static std::mutex g_amx;
static void MakeSnd(std::vector<float>& out, int sr, std::initializer_list<std::pair<float, int>> notes, float vol) {
    out.clear();
    for (auto& n : notes) {
        int len = sr * n.second / 1000;
        for (int i = 0; i < len; i++) {
            float env = 1.f - (float)i / len, ph = fmodf(i * n.first / sr, 1.f);
            out.push_back((ph < 0.5f ? 1.f : -1.f) * env * vol);
        }
    }
}
static aaudio_data_callback_result_t AudioCb(AAudioStream*, void*, void* data, int32_t frames) {
    float* out = (float*)data;
    memset(out, 0, frames * sizeof(float));
    if (g_amx.try_lock()) {
        for (int v = 0; v < g_nv;) {
            Voice& vo = g_voices[v];
            const std::vector<float>& s = g_snd[vo.snd];
            for (int i = 0; i < frames && vo.pos < s.size(); i++) out[i] += s[vo.pos++];
            if (vo.pos >= s.size()) g_voices[v] = g_voices[--g_nv]; else v++;
        }
        g_amx.unlock();
    }
    for (int i = 0; i < frames; i++) out[i] = std::max(-1.f, std::min(1.f, out[i]));
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void AudioStart() {
    if (g_stream) return;
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setDataCallback(b, AudioCb, nullptr);
    if (AAudioStreamBuilder_openStream(b, &g_stream) != AAUDIO_OK) g_stream = nullptr;
    AAudioStreamBuilder_delete(b);
    if (!g_stream) return;
    int sr = AAudioStream_getSampleRate(g_stream);
    if (sr <= 0) sr = 48000;
    {
        std::lock_guard<std::mutex> lk(g_amx);
        MakeSnd(g_snd[0], sr, { {988, 70}, {1319, 160} }, 0.18f);
        MakeSnd(g_snd[1], sr, { {523, 70}, {659, 70}, {784, 70}, {1047, 180} }, 0.16f);
        MakeSnd(g_snd[2], sr, { {196, 90}, {147, 140} }, 0.16f);
        MakeSnd(g_snd[3], sr, { {1568, 35} }, 0.10f);
        g_nv = 0;
    }
    AAudioStream_requestStart(g_stream);
}
static void AudioStop() {
    if (!g_stream) return;
    AAudioStream_requestStop(g_stream);
    AAudioStream_close(g_stream);
    g_stream = nullptr;
}
void P_Beep(int kind) {
    if (S.mute || kind < 0 || kind > 3 || !g_stream) return;
    std::lock_guard<std::mutex> lk(g_amx);
    if (g_nv < 8) g_voices[g_nv++] = { kind, 0 };
}

// ---------------------------------------------------------------- 字型
static void LoadFont() {
    AAsset* a = AAssetManager_open(g_app->activity->assetManager, "font.otf", AASSET_MODE_BUFFER);
    if (!a) { LOGI("font.otf missing"); return; }
    size_t n = AAsset_getLength(a);
    std::vector<unsigned char> d(n);
    AAsset_read(a, d.data(), n);
    AAsset_close(a);
    if (!g_font.Load(std::move(d))) LOGI("font load failed");
}

// ---------------------------------------------------------------- 輸入
static void ToLogical(float x, float y, float* lx, float* ly) { *lx = (x - g_srOx) / g_srS; *ly = (y - g_srOy) / g_srS; }
static int32_t OnInput(android_app* app, AInputEvent* e) {
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_MOTION) {
        int act = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
        float lx, ly;
        ToLogical(AMotionEvent_getX(e, 0), AMotionEvent_getY(e, 0), &lx, &ly);
        switch (act) {
        case AMOTION_EVENT_ACTION_DOWN: g_mouseIn = true; Game_MouseMove(lx, ly); Game_MouseDown(lx, ly); break;
        case AMOTION_EVENT_ACTION_MOVE: Game_MouseMove(lx, ly); break;
        case AMOTION_EVENT_ACTION_UP: Game_MouseUp(lx, ly); g_mouseIn = false; break;
        case AMOTION_EVENT_ACTION_CANCEL: Game_CancelDrag(); g_mouseIn = false; break;
        }
        return 1;
    }
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY && AKeyEvent_getKeyCode(e) == AKEYCODE_BACK) {
        if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_UP) {
            if (g_scene == SC_TITLE && g_ov == OV_NONE) { SaveNow(); ANativeActivity_finish(app->activity); }
            else Game_Key(27);
        }
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------- 生命週期
static void OnCmd(android_app* app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW:
        g_window = app->window;
        if (g_window) ANativeWindow_setBuffersGeometry(g_window, 0, 0, WINDOW_FORMAT_RGBX_8888);
        break;
    case APP_CMD_TERM_WINDOW: g_window = nullptr; break;
    case APP_CMD_RESUME: g_resumed = true; g_visible = true; AudioStart(); break;
    case APP_CMD_PAUSE: g_resumed = false; g_visible = false; SaveNow(); AudioStop(); break;
    case APP_CMD_SAVE_STATE: case APP_CMD_STOP: SaveNow(); break;
    case APP_CMD_LOST_FOCUS: if (g_scene == SC_PLAY && g_mode != GM_CASUAL && g_ov == OV_NONE) g_ov = OV_PAUSE; break;
    case APP_CMD_LOW_MEMORY: g_font.cache.clear(); break;
    }
}

static void DrawFrame() {
    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(g_window, &buf, nullptr) != 0) return;
    if (buf.format == WINDOW_FORMAT_RGBX_8888 || buf.format == WINDOW_FORMAT_RGBA_8888) {
        SR_Layout(buf.width, buf.height);
        Canvas c{ g_px, LW, LH };
        Game_Render(c);
        SR_Compose(g_px, (u32*)buf.bits, buf.width, buf.height, buf.stride, true);
    }
    ANativeWindow_unlockAndPost(g_window);
}

void android_main(android_app* app) {
    g_app = app;
    app->onAppCmd = OnCmd;
    app->onInputEvent = OnInput;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
    srand((unsigned)time(nullptr) ^ Now());
    LoadFont();
    Game_Init();
    u32 lastSave = Now();
    for (;;) {
        int events; android_poll_source* src;
        int timeout = (g_window && g_resumed) ? 0 : -1;
        while (ALooper_pollOnce(timeout, nullptr, &events, (void**)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) { SaveNow(); AudioStop(); return; }
            timeout = (g_window && g_resumed) ? 0 : -1;
        }
        if (app->destroyRequested) { SaveNow(); AudioStop(); return; }
        if (!(g_window && g_resumed)) continue;
        u32 t0 = Now();
        Game_Update();
        if (g_dirty && t0 - lastSave > 5000) { SaveNow(); lastSave = t0; }
        DrawFrame();
        u32 el = Now() - t0;
        if (el < 33) usleep((33 - el) * 1000);
    }
}
