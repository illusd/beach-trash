// 海灘撿瓶子 — Android 平台層（純 C++，NativeActivity，不需要 Java）
#include <android_native_app_glue.h>
#include <android/native_window.h>
#include <android/native_activity.h>
#include <android/window.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/api-level.h>
#include <aaudio/AAudio.h>
#include <time.h>
#include <unistd.h>
#include <mutex>
#include <thread>
#include <deque>
#include <jni.h>
#include "../core.h"
#include "../softrender.h"
#include "../audio.h"
#include "../net/rtc_room.h"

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
bool P_IsWeb() { return false; }
bool P_IsDemo() { return false; }
void P_OpenUrl(const char*) {}
bool P_CanExit() { return true; }
void P_Minimize() {}

// ---------------------------------------------------------------- 雲端同步 HTTP（透過 JNI 呼叫 HttpURLConnection，背景執行緒）
static const char* API_BASE = "https://beachtrash.huhm.cc";
struct HttpRes { int id, status; std::string body; };
static std::mutex g_hmx;
static std::deque<HttpRes> g_hres;
static bool JEx(JNIEnv* e) { if (e->ExceptionCheck()) { e->ExceptionClear(); return true; } return false; }
static int JniHttp(const std::string& method, const std::string& url, const std::string& body, std::string& out) {
    JavaVM* vm = g_app->activity->vm; JNIEnv* e = nullptr;
    if (vm->AttachCurrentThread(&e, nullptr) != JNI_OK || !e) return 0;
    int status = 0;
    e->PushLocalFrame(64);
    do {
        jclass cURL = e->FindClass("java/net/URL"); if (JEx(e) || !cURL) break;
        jobject u = e->NewObject(cURL, e->GetMethodID(cURL, "<init>", "(Ljava/lang/String;)V"), e->NewStringUTF(url.c_str())); if (JEx(e)) break;
        jobject con = e->CallObjectMethod(u, e->GetMethodID(cURL, "openConnection", "()Ljava/net/URLConnection;")); if (JEx(e) || !con) break;
        jclass cH = e->FindClass("java/net/HttpURLConnection"); if (JEx(e)) break;
        e->CallVoidMethod(con, e->GetMethodID(cH, "setRequestMethod", "(Ljava/lang/String;)V"), e->NewStringUTF(method.c_str())); if (JEx(e)) break;
        e->CallVoidMethod(con, e->GetMethodID(cH, "setConnectTimeout", "(I)V"), 7000);
        e->CallVoidMethod(con, e->GetMethodID(cH, "setReadTimeout", "(I)V"), 9000);
        e->CallVoidMethod(con, e->GetMethodID(cH, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V"),
                          e->NewStringUTF("Content-Type"), e->NewStringUTF("text/plain; charset=utf-8")); if (JEx(e)) break;
        if (method != "GET") {
            e->CallVoidMethod(con, e->GetMethodID(cH, "setDoOutput", "(Z)V"), JNI_TRUE);
            jobject os = e->CallObjectMethod(con, e->GetMethodID(cH, "getOutputStream", "()Ljava/io/OutputStream;")); if (JEx(e) || !os) break;
            jbyteArray arr = e->NewByteArray((jsize)body.size());
            e->SetByteArrayRegion(arr, 0, (jsize)body.size(), (const jbyte*)body.data());
            jclass cOS = e->FindClass("java/io/OutputStream");
            e->CallVoidMethod(os, e->GetMethodID(cOS, "write", "([B)V"), arr); if (JEx(e)) break;
            e->CallVoidMethod(os, e->GetMethodID(cOS, "close", "()V")); if (JEx(e)) break;
        }
        int code = e->CallIntMethod(con, e->GetMethodID(cH, "getResponseCode", "()I")); if (JEx(e)) break;
        status = code;
        jobject is = e->CallObjectMethod(con, e->GetMethodID(cH, code >= 400 ? "getErrorStream" : "getInputStream", "()Ljava/io/InputStream;"));
        if (JEx(e)) is = nullptr;
        if (is) {
            jclass cIS = e->FindClass("java/io/InputStream");
            jmethodID rd = e->GetMethodID(cIS, "read", "([B)I");
            jbyteArray buf = e->NewByteArray(8192);
            for (;;) {
                int n = e->CallIntMethod(is, rd, buf); if (JEx(e) || n <= 0) break;
                size_t old = out.size(); out.resize(old + n);
                e->GetByteArrayRegion(buf, 0, n, (jbyte*)&out[old]);
                if (out.size() > 1000000) break;
            }
            e->CallVoidMethod(is, e->GetMethodID(cIS, "close", "()V")); JEx(e);
        }
        e->CallVoidMethod(con, e->GetMethodID(cH, "disconnect", "()V")); JEx(e);
    } while (0);
    e->PopLocalFrame(nullptr);
    vm->DetachCurrentThread();
    return status;
}
// ---------------------------------------------------------------- 多人房間（原生 WebRTC，跟網頁版同一套配對）
static int RoomHttp(const std::string& method, const std::string& path, const std::string& body, std::string& out) {
    return JniHttp(method, std::string(API_BASE) + path, body, out);
}
void P_Room(const std::string& cmd) { rtcroom::Cmd(cmd); }
static void DrainRoom() { std::string ev; while (rtcroom::Poll(ev)) Game_RoomEvent(ev); }
static bool RoomKeepsRunning() { return rtcroom::Hosting() && g_rHost && g_rHost->Online() > 1; }
static bool g_exitAfterRoom = false, g_roomSvc = false, g_askedNotify = false;
// 房主時開前景服務（通知列），切到背景房間也不會被系統停掉
static void RoomService(bool on) {
    JavaVM* vm = g_app->activity->vm; JNIEnv* e = nullptr;
    if (vm->AttachCurrentThread(&e, nullptr) != JNI_OK || !e) return;
    e->PushLocalFrame(32);
    do {
        jobject act = g_app->activity->clazz;
        jclass cAct = e->GetObjectClass(act);
        if (on && !g_askedNotify && android_get_device_api_level() >= 33) {   // Android 13 以上要先問能不能顯示通知
            g_askedNotify = true;
            jobjectArray perms = e->NewObjectArray(1, e->FindClass("java/lang/String"), e->NewStringUTF("android.permission.POST_NOTIFICATIONS"));
            e->CallVoidMethod(act, e->GetMethodID(cAct, "requestPermissions", "([Ljava/lang/String;I)V"), perms, 7); JEx(e);
        }
        jobject loader = e->CallObjectMethod(act, e->GetMethodID(cAct, "getClassLoader", "()Ljava/lang/ClassLoader;")); if (JEx(e) || !loader) break;
        jclass cLoader = e->FindClass("java/lang/ClassLoader");
        jclass cSvc = (jclass)e->CallObjectMethod(loader, e->GetMethodID(cLoader, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"),
                                                  e->NewStringUTF("io.github.illusd.beachtrash.RoomService")); if (JEx(e) || !cSvc) break;
        jclass cIntent = e->FindClass("android/content/Intent");
        jobject intent = e->NewObject(cIntent, e->GetMethodID(cIntent, "<init>", "(Landroid/content/Context;Ljava/lang/Class;)V"), act, cSvc); if (JEx(e)) break;
        if (on) e->CallObjectMethod(act, e->GetMethodID(cAct, "startForegroundService", "(Landroid/content/Intent;)Landroid/content/ComponentName;"), intent);
        else e->CallBooleanMethod(act, e->GetMethodID(cAct, "stopService", "(Landroid/content/Intent;)Z"), intent);
        JEx(e);
    } while (0);
    e->PopLocalFrame(nullptr);
    vm->DetachCurrentThread();
}
static void MoveToBack() {
    JavaVM* vm = g_app->activity->vm; JNIEnv* e = nullptr;
    if (vm->AttachCurrentThread(&e, nullptr) != JNI_OK || !e) return;
    jobject act = g_app->activity->clazz; jclass c = e->GetObjectClass(act);
    e->CallBooleanMethod(act, e->GetMethodID(c, "moveTaskToBack", "(Z)Z"), JNI_TRUE); JEx(e);
    e->DeleteLocalRef(c);
    vm->DetachCurrentThread();
}
void P_Http(int id, const char* method, const std::string& path, const std::string& body, bool) {
    std::string m = method, url = std::string(API_BASE) + path;
    std::thread([id, m, url, body]() {
        HttpRes r{ id, 0, "" };
        r.status = JniHttp(m, url, body, r.body);
        std::lock_guard<std::mutex> lk(g_hmx);
        g_hres.push_back(std::move(r));
    }).detach();
}
static void DrainHttp() {
    std::deque<HttpRes> q;
    { std::lock_guard<std::mutex> lk(g_hmx); q.swap(g_hres); }
    for (auto& r : q) Game_HttpDone(r.id, r.status, r.body);
}
void P_ToggleFullscreen() {}
void P_BeginGhost() {}
void P_MoveGhost() {}
int  P_EndGhost() { return 1; }
void P_ShowMenu() {}
void P_Exit() {
    if (!g_app) return;
    if (RoomKeepsRunning()) {   // 房裡還有人：房間在背景繼續開著，大家都走了再真的結束
        g_rHost->HostToBackground(Now());
        g_exitAfterRoom = true;
        MoveToBack();
        return;
    }
    ANativeActivity_finish(g_app->activity);
}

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

// ---------------------------------------------------------------- 音訊（AAudio：背景音樂 + 音效）
static AAudioStream* g_stream = nullptr;
static Synth g_synth;
static std::mutex g_amx;
static aaudio_data_callback_result_t AudioCb(AAudioStream*, void*, void* data, int32_t frames) {
    std::lock_guard<std::mutex> lk(g_amx);
    g_synth.Render((float*)data, frames, g_musicTrack, !S.musicOff, !S.mute);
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
    { std::lock_guard<std::mutex> lk(g_amx); g_synth.Init(AAudioStream_getSampleRate(g_stream)); }
    AAudioStream_requestStart(g_stream);
}
static void AudioStop() {
    if (!g_stream) return;
    AAudioStream_requestStop(g_stream);
    AAudioStream_close(g_stream);
    g_stream = nullptr;
}
void P_Beep(int kind) {
    if (S.mute || !g_stream) return;
    std::lock_guard<std::mutex> lk(g_amx);
    g_synth.Play(kind);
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
    case APP_CMD_RESUME: g_resumed = true; g_visible = true; g_exitAfterRoom = false; AudioStart(); break;
    case APP_CMD_PAUSE: g_resumed = false; g_visible = false; SaveNow(); Game_SyncFlush(); AudioStop(); break;
    case APP_CMD_GAINED_FOCUS: g_nextSync = 0; break;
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
    rtcroom::Init(RoomHttp);
    u32 lastSave = Now();
    auto quit = [&]() { if (g_roomSvc) RoomService(false); rtcroom::Shutdown(); SaveNow(); AudioStop(); };
    for (;;) {
        int events; android_poll_source* src;
        // 在房間裡（尤其是房主）切到背景也要繼續跑，每 0.1 秒更新一次
        auto idleWait = [&]() { return (g_window && g_resumed) ? 0 : (InRoom() ? 100 : -1); };
        int timeout = idleWait();
        while (ALooper_pollOnce(timeout, nullptr, &events, (void**)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) { quit(); return; }
            timeout = idleWait();
        }
        if (app->destroyRequested) { quit(); return; }
        DrainHttp();
        bool host = rtcroom::Hosting();
        if (host != g_roomSvc) { g_roomSvc = host; RoomService(host); }
        if (!(g_window && g_resumed)) {
            if (InRoom()) { DrainRoom(); Game_Update(); }
            if (g_exitAfterRoom && !InRoom()) { g_exitAfterRoom = false; ANativeActivity_finish(app->activity); }
            continue;
        }
        u32 t0 = Now();
        DrainHttp();
        DrainRoom();
        Game_Update();
        if (g_dirty && t0 - lastSave > 5000) { SaveNow(); lastSave = t0; }
        DrawFrame();
        u32 el = Now() - t0;
        if (el < 33) usleep((33 - el) * 1000);
    }
}
