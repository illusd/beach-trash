// 多人房間核心（不碰網路）：房主的裝置就是這間房的伺服器，所有判定都在這裡做。
// 網路層（網頁 WebRTC、電腦/手機 libdatachannel）只負責把一行一行的文字訊息送來送去。
//
// 訊息格式（一則一行，欄位用空白分開；名字放最後，可以有空白）
//   玩家 -> 房主
//     H <名字>            加入（打招呼）
//     P <垃圾id>          我點了這個垃圾
//     C <x> <y>           我的游標位置（256x144 畫面座標）
//     V <1|0>             投票：同意 / 不同意關房
//     B                   我要離開
//   房主 -> 玩家
//     W <你的id> <房名>   歡迎（接著會送整份狀態）
//     N <id> <種類> <x> <y>      新垃圾
//     R <id> <撿到的人> <價值>   垃圾被撿走（撿到的人自己加錢）
//     G <id>              垃圾漂回海裡
//     J <玩家id> <名字>   有人加入（或已在房裡的人）
//     L <玩家id>          有人離開 / 斷線
//     U <玩家id> <x> <y>  別人的游標
//     T <整房累計> <目標>  整間房一起撿的數量
//     Q <同意> <不同意> <總人數>   投票進行中（總人數含房主）
//     K <0|1>             投票結果：1 = 關房，0 = 沒過、繼續開
//     Z                   房間關閉
#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

namespace room {

typedef long long ms_t;
static const int   MAX_PLAYERS   = 8;
static const int   MAX_TRASH     = 50;
static const ms_t  SPAWN_MS      = 1500;     // 每 1.5 秒沖上一個
static const ms_t  DRIFT_MS      = 120000;   // 2 分鐘沒撿就漂走
static const ms_t  EMPTY_CLOSE_MS = 5000;    // 剩 0 人，5 秒內沒人加入就關房
static const ms_t  REJOIN_MS     = 60000;    // 斷線 60 秒內回來可以接著玩
static const ms_t  VOTE_MS       = 20000;    // 投票 20 秒沒投完就用目前票數算
static const int   TEAM_GOAL     = 100;      // 整房一起撿 100 個
static const char* HOST_ID       = "host";

struct Trash  { int id, type, x, y; ms_t born; };
struct Out    { std::string to; std::string msg; };   // to = 玩家 id，"*" = 所有連著的人
struct Player {
    std::string id, name;
    int cx = 128, cy = 72, picked = 0, earned = 0;
    bool online = true;
    ms_t gone = 0;      // 斷線時間
    int vote = -1;      // -1 還沒投，1 同意，0 不同意
};

inline std::string Num(long long v) { char b[24]; snprintf(b, sizeof b, "%lld", v); return b; }
inline std::vector<std::string> Split(const std::string& s, int maxParts) {
    std::vector<std::string> p; size_t i = 0;
    while (i <= s.size() && (int)p.size() < maxParts - 1) {
        size_t j = s.find(' ', i); if (j == std::string::npos) break;
        p.push_back(s.substr(i, j - i)); i = j + 1;
    }
    if (i <= s.size()) p.push_back(s.substr(i));
    return p;
}

// 由遊戲本身提供：種類數量、每種的價值和出現權重（跟單人版一樣的表）
struct Rules {
    int types = 12;
    int (*value)(int type) = nullptr;
    int (*pickType)(unsigned rnd) = nullptr;   // 依權重抽一個種類
};

class Host {
public:
    std::string name;
    std::map<std::string, Player> players;
    std::vector<Trash> trash;
    std::vector<Out> out;
    int teamPicked = 0;
    bool closed = false, voting = false, background = false;
    ms_t voteStart = 0, emptySince = -1, nextSpawn = 0;

    Host(const std::string& roomName, const std::string& hostName, const Rules& r, ms_t now, unsigned seed = 1)
        : name(roomName), rules(r), rnd(seed ? seed : 1) {
        Player h; h.id = HOST_ID; h.name = hostName; players[h.id] = h;
        nextSpawn = now;
        for (int i = 0; i < 8; i++) Spawn(now);   // 一開房就有幾個垃圾
    }
    int Online() const { int n = 0; for (auto& kv : players) if (kv.second.online) n++; return n; }

    // 網路層：有人連上（還沒打招呼）時不用通知；收到 H 才算加入。回傳 false = 滿了 / 已關房
    bool OnMessage(const std::string& from, const std::string& line, ms_t now) {
        if (closed || line.empty() || from.empty()) return false;
        auto p = Split(line, 3);
        char c = line[0];
        if (c == 'H') return Join(from, p.size() > 1 ? line.substr(2) : std::string("玩家"), now);
        auto it = players.find(from);
        if (it == players.end() || !it->second.online) return false;
        Player& pl = it->second;
        if (c == 'P' && p.size() >= 2) Pick(pl, atoi(p[1].c_str()));
        else if (c == 'C' && p.size() >= 3) {
            pl.cx = Clamp(atoi(p[1].c_str()), 0, 255); pl.cy = Clamp(atoi(p[2].c_str()), 0, 143);
            Send("*", "U " + pl.id + " " + Num(pl.cx) + " " + Num(pl.cy), pl.id);
        }
        else if (c == 'V' && p.size() >= 2 && voting) { pl.vote = p[1] == "1" ? 1 : 0; CheckVote(now); }
        else if (c == 'B') Leave(from, now, true);
        return true;
    }
    // 房主自己操作（房主也是一個玩家，id = "host"）
    void HostPick(int trashId)      { Pick(players[HOST_ID], trashId); }
    void HostCursor(int x, int y)   { OnMessage(HOST_ID, "C " + Num(x) + " " + Num(y), 0); }
    void HostVote(bool yes, ms_t now) { if (voting) { players[HOST_ID].vote = yes ? 1 : 0; CheckVote(now); } }

    // 房主按「關閉房間」：只有房主一個人就直接關，不然發起投票
    void RequestClose(ms_t now) {
        if (closed || voting) return;
        if (Online() <= 1) { Close(); return; }
        voting = true; voteStart = now;
        for (auto& kv : players) kv.second.vote = -1;
        players[HOST_ID].vote = 1;   // 房主發起 = 房主同意
        CheckVote(now);
    }
    // 房主離開遊戲畫面（例如投票沒過）：房主不算在場，房間在背景繼續跑
    void HostToBackground(ms_t now) {
        Player& h = players[HOST_ID];
        if (!h.online) return;
        h.online = false; h.gone = now; background = true;
        Send("*", "L " + h.id);
        if (Online() == 0) emptySince = now;
    }
    void HostReturn(ms_t now) {
        Player& h = players[HOST_ID];
        if (h.online) return;
        h.online = true; background = false; emptySince = -1;
        Send("*", "J " + h.id + " " + h.name);
        (void)now;
    }
    // 網路層：某人斷線
    void OnDisconnect(const std::string& who, ms_t now) { Leave(who, now, false); }

    void Tick(ms_t now) {
        if (closed) return;
        while (now >= nextSpawn) { if ((int)trash.size() < MAX_TRASH) Spawn(nextSpawn); nextSpawn += SPAWN_MS; }
        for (size_t i = 0; i < trash.size();) {
            if (now - trash[i].born >= DRIFT_MS) { Send("*", "G " + Num(trash[i].id)); trash.erase(trash.begin() + i); }
            else i++;
        }
        for (auto it = players.begin(); it != players.end();) {   // 斷線超過 60 秒就移除（房主不移除）
            if (!it->second.online && it->first != HOST_ID && now - it->second.gone >= REJOIN_MS) it = players.erase(it);
            else ++it;
        }
        if (voting && now - voteStart >= VOTE_MS) FinishVote(now, true);
        if (Online() == 0) {
            if (emptySince < 0) emptySince = now;
            else if (now - emptySince >= EMPTY_CLOSE_MS) Close();
        } else emptySince = -1;
    }
    std::vector<Out> Take() { std::vector<Out> o; o.swap(out); return o; }

private:
    Rules rules;
    unsigned rnd;
    int nextId = 1;

    static int Clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
    unsigned Rand() { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd; }
    void Send(const std::string& to, const std::string& msg, const std::string& except = "") {
        if (to == "*") { for (auto& kv : players) if (kv.second.online && kv.first != HOST_ID && kv.first != except) out.push_back({kv.first, msg}); }
        else if (to != HOST_ID) out.push_back({to, msg});
    }
    void Spawn(ms_t now) {
        Trash t; t.id = nextId++;
        t.type = rules.pickType ? rules.pickType(Rand()) : (int)(Rand() % (unsigned)rules.types);
        t.x = 16 + (int)(Rand() % 224); t.y = 70 + (int)(Rand() % 60); t.born = now;
        trash.push_back(t);
        Send("*", "N " + Num(t.id) + " " + Num(t.type) + " " + Num(t.x) + " " + Num(t.y));
    }
    void Pick(Player& pl, int id) {
        for (size_t i = 0; i < trash.size(); i++) if (trash[i].id == id) {
            int v = rules.value ? rules.value(trash[i].type) : 1;
            pl.picked++; pl.earned += v; teamPicked++;
            trash.erase(trash.begin() + i);
            Send("*", "R " + Num(id) + " " + pl.id + " " + Num(v));
            Send("*", "T " + Num(teamPicked) + " " + Num(TEAM_GOAL));
            return;
        }
        // 已經被別人撿走：什麼都不做（那個人會收到 R，畫面自己更新）
    }
    bool Join(const std::string& id, std::string nm, ms_t now) {
        if (nm.size() > 40) nm = nm.substr(0, 40);
        auto it = players.find(id);
        if (it == players.end()) {
            if (Online() >= MAX_PLAYERS || (int)players.size() >= MAX_PLAYERS + 4) { Send(id, "Z"); return false; }
            Player p; p.id = id; p.name = nm; players[id] = p;
        } else { it->second.online = true; it->second.name = nm; }   // 60 秒內回來：分數還在
        emptySince = -1;
        Player& me = players[id];
        Send(id, "W " + id + " " + name);
        for (auto& t : trash) Send(id, "N " + Num(t.id) + " " + Num(t.type) + " " + Num(t.x) + " " + Num(t.y));
        for (auto& kv : players) if (kv.second.online && kv.first != id) {
            Send(id, "J " + kv.first + " " + kv.second.name);
            Send(id, "U " + kv.first + " " + Num(kv.second.cx) + " " + Num(kv.second.cy));
        }
        Send(id, "T " + Num(teamPicked) + " " + Num(TEAM_GOAL));
        Send("*", "J " + id + " " + me.name, id);
        if (voting) { me.vote = -1; SendVote(); }
        (void)now;
        return true;
    }
    void Leave(const std::string& id, ms_t now, bool bye) {
        auto it = players.find(id);
        if (it == players.end() || id == HOST_ID || !it->second.online) return;
        it->second.online = false; it->second.gone = bye ? now - REJOIN_MS : now;   // 自己按離開就不保留
        it->second.vote = -1;
        Send("*", "L " + id);
        if (voting) CheckVote(now);
        if (Online() == 0 && emptySince < 0) emptySince = now;
    }
    void SendVote() {
        int y = 0, n = 0, total = Online();
        for (auto& kv : players) if (kv.second.online) { if (kv.second.vote == 1) y++; else if (kv.second.vote == 0) n++; }
        Send("*", "Q " + Num(y) + " " + Num(n) + " " + Num(total));
    }
    void CheckVote(ms_t now) {
        int y = 0, n = 0, total = Online();
        for (auto& kv : players) if (kv.second.online) { if (kv.second.vote == 1) y++; else if (kv.second.vote == 0) n++; }
        SendVote();
        if (y * 2 > total) FinishVote(now, false);                    // 已經超過半數同意
        else if ((total - n) * 2 <= total) FinishVote(now, false);    // 就算剩下的都同意也過不了半數
        else if (y + n >= total) FinishVote(now, false);
    }
    void FinishVote(ms_t now, bool timeout) {
        int y = 0, total = Online();
        for (auto& kv : players) if (kv.second.online && kv.second.vote == 1) y++;
        voting = false; (void)timeout;
        for (auto& kv : players) kv.second.vote = -1;
        if (y * 2 > total) { Send("*", "K 1"); Close(); }
        else { Send("*", "K 0"); HostToBackground(now); }   // 沒過：房間在房主裝置背景繼續跑
    }
    void Close() { if (closed) return; Send("*", "Z"); closed = true; }
};

// 玩家端：照房主送來的訊息更新自己的畫面資料
class Client {
public:
    std::string me, roomName;
    std::map<int, Trash> trash;
    std::map<std::string, Player> others;
    int teamPicked = 0, teamGoal = TEAM_GOAL, myPicked = 0, myEarned = 0;
    int voteYes = 0, voteNo = 0, voteTotal = 0, lastVoteResult = -1;
    bool voting = false, closed = false;

    void OnMessage(const std::string& line) {
        if (line.empty()) return;
        auto p = Split(line, 5);
        switch (line[0]) {
        case 'W': if (p.size() >= 2) { me = p[1]; roomName = line.size() > 3 + me.size() ? line.substr(3 + me.size()) : ""; trash.clear(); } break;
        case 'N': if (p.size() >= 5) { Trash t; t.id = atoi(p[1].c_str()); t.type = atoi(p[2].c_str()); t.x = atoi(p[3].c_str()); t.y = atoi(p[4].c_str()); t.born = 0; trash[t.id] = t; } break;
        case 'R': if (p.size() >= 4) { trash.erase(atoi(p[1].c_str())); if (p[2] == me) { myPicked++; myEarned += atoi(p[3].c_str()); } } break;
        case 'G': if (p.size() >= 2) trash.erase(atoi(p[1].c_str())); break;
        case 'J': if (p.size() >= 2) { auto q = Split(line, 3); Player& o = others[q[1]]; o.id = q[1]; o.name = q.size() > 2 ? q[2] : ""; o.online = true; } break;
        case 'L': if (p.size() >= 2) others.erase(p[1]); break;
        case 'U': if (p.size() >= 4) { Player& o = others[p[1]]; o.id = p[1]; o.cx = atoi(p[2].c_str()); o.cy = atoi(p[3].c_str()); } break;
        case 'T': if (p.size() >= 3) { teamPicked = atoi(p[1].c_str()); teamGoal = atoi(p[2].c_str()); } break;
        case 'Q': if (p.size() >= 4) { voting = true; voteYes = atoi(p[1].c_str()); voteNo = atoi(p[2].c_str()); voteTotal = atoi(p[3].c_str()); } break;
        case 'K': if (p.size() >= 2) { voting = false; lastVoteResult = atoi(p[1].c_str()); } break;
        case 'Z': closed = true; break;
        }
    }
};

}  // namespace room
