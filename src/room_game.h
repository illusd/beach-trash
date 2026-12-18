// 多人房間：遊戲這邊的邏輯（被 core.h 引入；畫面在 room_render.h）
// 網路由各平台的 P_Room 處理，結果用 Game_RoomEvent 傳回來：
//   P_Room 指令（第一行是指令，後面是資料）
//     "open\n<我的ID>\n<0|1 公開>\n<房名>"   開房        -> "opened <房號>" 或 "error <原因>"
//     "join\n<我的ID>\n<房號>"               加入        -> "joined" / "error <原因>"
//     "list"                                 公開房間列表 -> "list\n房號\t房名\t人數\t上限..."
//     "send\n<對象ID 或 host>\n<訊息...>"    傳訊息
//     "players\n<人數>"                      房主回報人數（給房間列表看）
//     "close"                                房主關房 / "leave" 玩家離開
//   Game_RoomEvent：opened / joined / list / msg <寄件者>\n<訊息...> / drop <ID> / lost / error <原因>
void P_Room(const std::string& cmd);

enum { RR_NONE, RR_HOST, RR_CLIENT };
struct RoomRow { std::string code; std::wstring name; int players, max; };
static int g_roomRole = RR_NONE;
static room::Host* g_rHost = nullptr;
static room::Client g_rCli;
static std::string g_rCode, g_rPeer;
static std::wstring g_rStatus;
static std::string g_rEntry;
static bool g_rEntering = false, g_rBusy = false, g_rPublic = true;
static std::vector<RoomRow> g_rList;
static u32 g_rListT = 0, g_rCurT = 0, g_rBeatT = 0;
static int g_rCurX = -1, g_rCurY = -1, g_rLastPlayers = -1, g_rSessPicked = 0, g_rSessEarned = 0;
static bool g_rIVoted = false;

static const char* MyPeer() {
    if (g_rPeer.empty()) { const char* a = "abcdefghijkmnpqrstuvwxyz23456789"; for (int i = 0; i < 10; i++) g_rPeer += a[rand() % 32]; }
    return g_rPeer.c_str();
}
static int RoomPickType(unsigned) { return PickType(); }
static int RoomValue(int t) { return TD[t].value; }
static bool InRoom() { return g_roomRole != RR_NONE; }

// 自己撿到：加錢、圖鑑、任務、經驗（價值提升升級也有效）
static void RoomCredit(int type, int base, int x, int y) {
    if (type < 0 || type >= NT) return;
    int v = (int)lroundf(base * (1.f + 0.1f * S.upValue));
    S.money += v; S.earned += v; S.picked++; S.globalPend++;
    if (S.found[type] == 0) Float((float)x, (float)y - 14, std::wstring(L"圖鑑新增：") + TD[type].name, 0x9fffb0, F_SMALL);
    S.found[type]++;
    QuestEvent(Q_PICK, 1); if (TD[type].rare) QuestEvent(Q_RARE, 1);
    AddXp(TD[type].xp);
    g_rSessPicked++; g_rSessEarned += v;
    Float((float)x, (float)y - 6, WF(L"+$%d", v), 0xffe25a, F_SMALL);
    Burst((float)x + 3, (float)y + 3, 0xffffff, 6);
    P_Beep(3);
    g_dirty = true; CheckAch();
}

static void RoomReset() {
    delete g_rHost; g_rHost = nullptr;
    g_rCli = room::Client();
    g_roomRole = RR_NONE; g_rCode.clear(); g_rBusy = false; g_rIVoted = false; g_rLastPlayers = -1;
}
static void RoomToTitle(const std::wstring& msg) {
    if (g_scene == SC_ROOM) { g_scene = SC_TITLE; g_ov = OV_NONE; }
    if (!msg.empty()) Toast(msg, 3500);
}
static void RoomOpenLobby() {
    if (P_IsDemo()) { DemoLocked(L"多人房間"); return; }
    g_ov = OV_ROOM; g_rEntering = false; g_rEntry.clear();
    if (!InRoom()) { g_rStatus = L"載入公開房間中…"; P_Room("list"); g_rListT = Now(); }
}
static void RoomOpen(bool pub) {
    if (g_rBusy) return;
    std::wstring nm = Nick(); size_t h = nm.find(L'#'); if (h != std::wstring::npos) nm = nm.substr(0, h);
    std::wstring rn = nm + L"的房間";
    if (rn.size() > 12) rn = rn.substr(0, 12);
    g_rPublic = pub; g_rBusy = true; g_rStatus = L"開房中…";
    P_Room(std::string("open\n") + MyPeer() + "\n" + (pub ? "1" : "0") + "\n" + Utf8(rn));
}
static void RoomJoin(const std::string& code) {
    if (g_rBusy || code.size() != 6) return;
    g_rBusy = true; g_rCode = code; g_rStatus = L"連線到房主中…";
    P_Room(std::string("join\n") + MyPeer() + "\n" + code);
}
static void RoomEnterScene() {
    g_scene = SC_ROOM; g_ov = OV_NONE; g_rSessPicked = 0; g_rSessEarned = 0;
    if (g_roomRole == RR_HOST && g_rHost) g_rHost->HostReturn(Now());
}
// 房主按「關閉房間」：只有自己就直接關；有別人就投票
static void RoomRequestClose() {
    if (g_roomRole == RR_HOST && g_rHost) { g_rHost->RequestClose(Now()); g_rIVoted = true; }
}
static void RoomLeave() {   // 玩家離開 / 房主回主畫面（房間繼續在背景）
    if (g_roomRole == RR_CLIENT) {
        P_Room("send\nhost\nB"); P_Room("leave");
        RoomReset(); RoomToTitle(L"已離開房間");
    } else if (g_roomRole == RR_HOST && g_rHost) {
        g_rHost->HostToBackground(Now());
        RoomToTitle(std::wstring(L"房間 ") + FromUtf8(g_rCode) + L" 會在背景繼續開著");
    }
}
static void RoomVote(bool yes) {
    if (g_roomRole == RR_CLIENT) { P_Room(std::string("send\nhost\nV ") + (yes ? "1" : "0")); g_rIVoted = true; }
    else if (g_rHost) { g_rHost->HostVote(yes, Now()); g_rIVoted = true; }
}
// 點沙灘：玩家送給房主判定；房主自己直接判定
static void RoomClick(float lx, float ly) {
    std::vector<room::Trash> L;
    if (g_roomRole == RR_HOST && g_rHost) L = g_rHost->trash;
    else for (auto& kv : g_rCli.trash) L.push_back(kv.second);
    for (int i = (int)L.size() - 1; i >= 0; i--) {
        const room::Trash& t = L[i];
        const Spr& s = TD[t.type].spr;
        if (lx >= t.x - 1 && lx < t.x + s.w + 1 && ly >= t.y - 1 && ly < t.y + s.h + 1) {
            if (g_roomRole == RR_HOST) {
                int before = g_rHost->players[room::HOST_ID].earned;
                g_rHost->HostPick(t.id);
                if (g_rHost->players[room::HOST_ID].earned > before) RoomCredit(t.type, TD[t.type].value, t.x, t.y);
            } else P_Room("send\nhost\nP " + room::Num(t.id));
            return;
        }
    }
}
static void RoomMouseMove(float lx, float ly) {
    if (g_scene != SC_ROOM) return;
    g_rCurX = (int)lx; g_rCurY = (int)ly;
}
static void RoomHandleClientLine(const std::string& line) {
    int type = -1, x = 0, y = 0, earned = g_rCli.myEarned;
    if (line.size() > 2 && line[0] == 'R') {
        int id = atoi(line.c_str() + 2);
        auto it = g_rCli.trash.find(id); if (it != g_rCli.trash.end()) { type = it->second.type; x = it->second.x; y = it->second.y; }
    }
    bool wasClosed = g_rCli.closed;
    g_rCli.OnMessage(line);
    if (g_rCli.myEarned > earned && type >= 0) RoomCredit(type, g_rCli.myEarned - earned, x, y);
    if (line[0] == 'Q' && !g_rCli.voting) g_rIVoted = false;
    if (line[0] == 'K') { g_rIVoted = false; Toast(line == "K 1" ? std::wstring(L"投票通過，房間要關了") : std::wstring(L"投票沒通過，房間繼續開著"), 3000); }
    if (line[0] == 'J' && line.size() > 2) { auto p = room::Split(line, 3); if (p.size() > 2 && p[1] != g_rCli.me) Toast(FromUtf8(p[2]) + L" 加入了房間", 1800); }
    if (!wasClosed && g_rCli.closed) {
        P_Room("leave"); RoomReset(); RoomToTitle(L"房間已關閉");
    }
}
static void Game_RoomEvent(const std::string& ev) {
    size_t nl = ev.find('\n');
    std::string head = ev.substr(0, nl), rest = nl == std::string::npos ? "" : ev.substr(nl + 1);
    if (head == "list") {
        g_rList.clear();
        size_t i = 0;
        while (i < rest.size()) {
            size_t j = rest.find('\n', i); if (j == std::string::npos) j = rest.size();
            auto f = std::string(rest, i, j - i); i = j + 1;
            size_t a = f.find('\t'), b = a == std::string::npos ? a : f.find('\t', a + 1), d = b == std::string::npos ? b : f.find('\t', b + 1);
            if (d == std::string::npos) continue;
            g_rList.push_back({ f.substr(0, a), FromUtf8(f.substr(a + 1, b - a - 1)), atoi(f.c_str() + b + 1), atoi(f.c_str() + d + 1) });
        }
        if (!InRoom() && !g_rBusy) g_rStatus = g_rList.empty() ? L"現在沒有公開房間，自己開一間吧！" : L"";
        return;
    }
    if (head.compare(0, 6, "opened") == 0) {
        g_rCode = head.size() > 7 ? head.substr(7) : "";
        room::Rules R; R.types = NT; R.value = RoomValue; R.pickType = RoomPickType;
        delete g_rHost; g_rHost = new room::Host(Utf8(L""), Utf8(Nick()), R, Now(), (unsigned)rand() | 1u);
        g_rHost->name = Utf8(Nick());
        g_rHost->Take();
        g_roomRole = RR_HOST; g_rBusy = false; g_rStatus.clear();
        RoomEnterScene();
        Toast(std::wstring(L"房間開好了！房號 ") + FromUtf8(g_rCode) + (g_rPublic ? L"（公開）" : L"（私人，告訴朋友房號）"), 4000);
        P_Beep(1);
        return;
    }
    if (head == "joined") {
        g_roomRole = RR_CLIENT; g_rBusy = false; g_rStatus.clear(); g_rCli = room::Client();
        P_Room("send\nhost\nH " + Utf8(Nick()));
        RoomEnterScene();
        return;
    }
    if (head.compare(0, 3, "msg") == 0) {
        std::string from = head.size() > 4 ? head.substr(4) : "";
        size_t i = 0;
        while (i < rest.size()) {
            size_t j = rest.find('\n', i); if (j == std::string::npos) j = rest.size();
            std::string line(rest, i, j - i); i = j + 1;
            if (line.empty()) continue;
            if (g_roomRole == RR_HOST && g_rHost) g_rHost->OnMessage(from, line, Now());
            else if (g_roomRole == RR_CLIENT) RoomHandleClientLine(line);
        }
        return;
    }
    if (head.compare(0, 4, "drop") == 0) { if (g_rHost) g_rHost->OnDisconnect(head.size() > 5 ? head.substr(5) : "", Now()); return; }
    if (head == "lost") { if (g_roomRole == RR_CLIENT) { RoomReset(); RoomToTitle(L"和房主斷線了，房間可能已經關閉"); } return; }
    if (head.compare(0, 5, "error") == 0) {
        g_rBusy = false;
        g_rStatus = head.size() > 6 ? FromUtf8(head.substr(6)) : std::wstring(L"連線失敗");
        if (g_roomRole == RR_HOST && !g_rHost) g_roomRole = RR_NONE;
        if (g_ov != OV_ROOM) Toast(g_rStatus, 3500);
        return;
    }
}
// 每一幀：房主跑房間（就算在主畫面也繼續跑）、送訊息、回報人數；玩家送游標
static void RoomUpdate() {
    u32 now = Now();
    if (g_ov == OV_ROOM && !InRoom() && !g_rBusy && now - g_rListT > 8000) { g_rListT = now; P_Room("list"); }
    if (g_roomRole == RR_HOST && g_rHost) {
        if (g_scene == SC_ROOM && g_rCurX >= 0 && now - g_rCurT > 120) { g_rCurT = now; g_rHost->HostCursor(g_rCurX, g_rCurY); }
        g_rHost->Tick(now);
        std::map<std::string, std::string> batch;
        for (auto& o : g_rHost->Take()) { std::string& b = batch[o.to]; if (!b.empty()) b += '\n'; b += o.msg; }
        for (auto& kv : batch) P_Room("send\n" + kv.first + "\n" + kv.second);
        int n = g_rHost->Online();
        if (n != g_rLastPlayers || now - g_rBeatT > 5000) { g_rLastPlayers = n; g_rBeatT = now; P_Room("players\n" + std::to_string(n)); }
        if (g_rHost->closed) {
            P_Room("close"); RoomReset();
            RoomToTitle(L"房間已關閉");
        } else if (!g_rHost->voting && g_rIVoted) g_rIVoted = false;
        if (g_rHost && g_rHost->background && g_scene == SC_ROOM) {   // 投票沒過：房主回主畫面，房間在背景繼續
            RoomToTitle(std::wstring(L"投票沒通過，房間 ") + FromUtf8(g_rCode) + L" 在背景繼續開著");
        }
    } else if (g_roomRole == RR_CLIENT && g_scene == SC_ROOM && g_rCurX >= 0 && now - g_rCurT > 150) {
        static int lx = -1, ly = -1;
        if (g_rCurX != lx || g_rCurY != ly) { lx = g_rCurX; ly = g_rCurY; g_rCurT = now; P_Room("send\nhost\nC " + std::to_string(lx) + " " + std::to_string(ly)); }
    }
}
// 房間畫面 / 大廳的按鈕；回傳 true 代表處理掉了
static bool RoomOnButton(int id) {
    switch (id) {
    case B_ROOM: RoomOpenLobby(); return true;
    case B_ROOM_OPEN: RoomOpen(true); return true;
    case B_ROOM_OPENPRIV: RoomOpen(false); return true;
    case B_ROOM_CODE: g_rEntering = true; g_rEntry.clear(); g_rStatus.clear(); return true;
    case B_ROOM_BACK: g_rEntering = false; return true;
    case B_ROOM_REFRESH: g_rListT = Now(); g_rStatus = L"重新整理中…"; P_Room("list"); return true;
    case B_ROOM_RETURN: RoomEnterScene(); return true;
    case B_ROOM_CLOSE: RoomRequestClose(); return true;
    case B_ROOM_LEAVE: RoomLeave(); return true;
    case B_ROOM_YES: RoomVote(true); return true;
    case B_ROOM_NO: RoomVote(false); return true;
    case B_RKDEL: if (!g_rEntry.empty()) g_rEntry.pop_back(); return true;
    case B_RKGO: RoomJoin(g_rEntry); return true;
    }
    if (id >= B_RK0 && id <= B_RK0 + 9) { if (g_rEntry.size() < 6) g_rEntry += (char)('0' + id - B_RK0); return true; }
    if (id >= B_RJ0 && id < B_RJ0 + 4) { int k = id - B_RJ0; if (k < (int)g_rList.size()) RoomJoin(g_rList[k].code); return true; }
    return false;
}
static bool RoomKey(int key) {   // 房號輸入（數字、刪除、Enter）
    if (g_ov != OV_ROOM || !g_rEntering) return false;
    if (key >= '0' && key <= '9') { if (g_rEntry.size() < 6) g_rEntry += (char)key; return true; }
    if (key == 8) { if (!g_rEntry.empty()) g_rEntry.pop_back(); return true; }
    if (key == 13) { RoomJoin(g_rEntry); return true; }
    if (key == 27) { g_rEntering = false; return true; }
    return false;
}
