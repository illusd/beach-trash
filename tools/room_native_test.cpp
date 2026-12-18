// 原生連線測試：真的遊戲核心 + 原生 WebRTC，在 Linux 上跟瀏覽器（網頁版）互連
// 用法：room_native_test host <秒數>         開公開房間，印出房號
//       room_native_test join <房號> <秒數>  加入房間，到處點沙灘撿垃圾
// HTTP 打本機測試伺服器 127.0.0.1:8787（同一份 worker.js）
#include <clocale>
#include <cstdio>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include "../src/core.h"
#include "../src/net/rtc_room.h"

u32 Now() { return (u32)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void P_Popup(const std::wstring&) {}
bool P_Fullscreen() { return false; }
bool P_IsMobile() { return false; }
bool P_IsWeb() { return false; }
bool P_IsDemo() { return false; }
void P_OpenUrl(const char*) {}
bool P_CanExit() { return true; }
void P_Minimize() {}
void P_Room(const std::string& cmd) { rtcroom::Cmd(cmd); }
void P_Http(int, const char*, const std::string&, const std::string&, bool) {}
void P_ToggleFullscreen() {}
void P_Beep(int) {} void P_BeginGhost() {} void P_MoveGhost() {} int P_EndGhost() { return 2; } void P_ShowMenu() {} void P_Exit() {}
void P_SaveFile(const std::string&) {} std::string P_LoadFile() { return ""; }

static int LocalHttp(const std::string& method, const std::string& path, const std::string& body, std::string& out) {
    int fd = socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return 0;
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(8787); inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    if (connect(fd, (sockaddr*)&a, sizeof(a)) < 0) { close(fd); return 0; }
    std::string req = method + " " + path + " HTTP/1.0\r\nHost: localhost\r\nContent-Type: text/plain\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    send(fd, req.data(), req.size(), 0);
    std::string resp; char buf[4096]; ssize_t n;
    while ((n = recv(fd, buf, sizeof(buf), 0)) > 0) resp.append(buf, n);
    close(fd);
    size_t e = resp.find("\r\n\r\n"); if (e == std::string::npos) return 0;
    out = resp.substr(e + 4);
    return atoi(resp.c_str() + 9);
}
static void Pump(int ms) {
    for (int t = 0; t < ms; t += 30) {
        std::string ev;
        while (rtcroom::Poll(ev)) {
            std::string head = ev.substr(0, ev.find('\n'));
            if (head.compare(0, 4, "msg ") != 0) printf("[event] %s\n", head.c_str());
            Game_RoomEvent(ev);
        }
        Game_Update();
        usleep(30000);
    }
}
int main(int argc, char** argv) {
    setlocale(LC_ALL, "C.UTF-8");
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { printf("usage\n"); return 1; }
    if (getenv("RTCLOG")) rtc::InitLogger(rtc::LogLevel::Info);
    rtcroom::Init(LocalHttp);
    Game_Init();
    Pump(500);
    std::string mode = argv[1];
    if (mode == "host") {
        int secs = atoi(argv[2]);
        RoomOpen(true);
        Pump(3000);
        printf("[host] code=%s role=%d\n", g_rCode.c_str(), g_roomRole);
        for (int s = 0; s < secs; s++) {
            Pump(1000);
            if (s % 3 == 0 && g_rHost) printf("[host] t=%d online=%d team=%d\n", s, g_rHost->Online(), g_rHost->teamPicked);
        }
        printf("[host] final online=%d team=%d money=%d\n", g_rHost ? g_rHost->Online() : -1, g_rHost ? g_rHost->teamPicked : -1, (int)S.money);
        RoomRequestClose();
        Pump(2000);
        printf("[host] after close role=%d hosting=%d\n", g_roomRole, (int)rtcroom::Hosting());
    } else if (mode == "join" && argc >= 4) {
        int secs = atoi(argv[3]);
        RoomJoin(argv[2]);
        Pump(12000);
        printf("[client] role=%d scene=%d others=%d\n", g_roomRole, (int)g_scene, (int)g_rCli.others.size());
        long m0 = S.money;
        for (int y = 72; y < 134 && g_rSessPicked < 3; y += 3)
            for (int x = 10; x < 246 && g_rSessPicked < 3; x += 3) { RoomMouseMove((float)x, (float)y); RoomClick((float)x, (float)y); Pump(30); }
        Pump(1500);
        printf("[client] picked=%d earned=%d moneyDelta=%ld team=%d\n", g_rSessPicked, g_rSessEarned, (long)(S.money - m0), g_rCli.teamPicked);
        for (int s = 0; s < secs; s++) { Pump(1000); if (g_roomRole == RR_NONE) { printf("[client] room ended at t=%d\n", s); break; } }
        printf("[client] end role=%d\n", g_roomRole);
        if (g_roomRole != RR_NONE) { RoomLeave(); Pump(2000); }
    }
    rtcroom::Shutdown();
    return 0;
}
