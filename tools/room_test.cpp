// 多人房間核心測試：一個房主＋幾個玩家，訊息在記憶體裡傳，不碰網路
// g++ -std=c++17 -O1 -I src tools/room_test.cpp -o /tmp/room_test && /tmp/room_test
#include "room.h"
#include <cstdio>
using namespace room;

static int fails = 0;
#define CHECK(c, msg) do { if (c) printf("PASS %s\n", msg); else { printf("FAIL %s (line %d)\n", msg, __LINE__); fails++; } } while (0)

static int Val(int t) { return t == 10 ? 5 : 1 + t % 3; }
static int Pick(unsigned r) { return (int)(r % 12); }

struct Net {   // 把房主的訊息送到各玩家
    Host& h; std::map<std::string, Client> c;
    explicit Net(Host& host) : h(host) {}
    void Flush() { for (auto& o : h.Take()) { auto it = c.find(o.to); if (it != c.end()) it->second.OnMessage(o.msg); } }
    void Say(const std::string& who, const std::string& line, ms_t now) { h.OnMessage(who, line, now); Flush(); }
    bool Same(const std::string& who) {   // 玩家看到的垃圾跟房主一模一樣嗎
        auto& t = c[who].trash; if (t.size() != h.trash.size()) return false;
        for (auto& x : h.trash) { auto it = t.find(x.id); if (it == t.end() || it->second.x != x.x || it->second.type != x.type) return false; }
        return true;
    }
};

int main() {
    Rules R; R.value = Val; R.pickType = Pick;
    ms_t now = 0;

    // ---------- 加入、同步、撿垃圾 ----------
    {
        Host h("海灘王的房間", "海灘王#1", R, now, 42); Net n(h); h.Take();
        for (const char* id : {"aaa111", "bbb222", "ccc333"}) { n.c[id]; n.Say(id, std::string("H 玩家") + id, now); }
        CHECK(h.Online() == 4, "房主＋3 人都在房裡");
        CHECK(n.Same("aaa111") && n.Same("ccc333"), "大家看到的垃圾一樣");
        CHECK(n.c["bbb222"].roomName == "海灘王的房間", "收到房名");
        CHECK(n.c["aaa111"].others.size() == 3, "看得到另外 3 個人");
        for (int i = 0; i < 10; i++) { now += 500; h.Tick(now); n.Flush(); }
        CHECK(n.Same("bbb222"), "5 秒後新沖上的垃圾也同步");
        int id = h.trash[0].id;
        n.Say("aaa111", "P " + Num(id), now); n.Say("bbb222", "P " + Num(id), now); h.HostPick(id); n.Flush();
        CHECK(n.c["aaa111"].myPicked == 1 && n.c["bbb222"].myPicked == 0 && h.players["host"].picked == 0, "同一個垃圾三個人搶，只算第一個");
        CHECK(n.c["ccc333"].trash.count(id) == 0, "其他人畫面上那個垃圾也消失了");
        CHECK(n.c["ccc333"].teamPicked == 1, "整房累計 +1");
        h.HostPick(h.trash[0].id); n.Flush();
        CHECK(n.c["aaa111"].teamPicked == 2 && h.players["host"].picked == 1, "房主自己撿也算");
        n.Say("aaa111", "C 300 50", now);
        CHECK(n.c["bbb222"].others["aaa111"].cx == 255, "游標同步，超出畫面會夾住");
        CHECK(h.OnMessage("zzz999", "P 1", now) == false, "沒打招呼的人不能撿");
        // 塞滿：第 9 個人進不來
        for (int i = 0; i < 4; i++) { std::string id2 = "fill" + Num(i) + "x"; n.c[id2]; n.Say(id2, "H x", now); }
        n.c["late99"]; bool ok = h.OnMessage("late99", "H 晚到", now); n.Flush();
        CHECK(h.Online() == 8 && !ok && n.c["late99"].closed, "8 人滿了，第 9 個人被擋");
        // 垃圾漂走
        Host h2("r", "h", R, 0, 7); h2.Take(); h2.Tick(DRIFT_MS + 1);
        bool drifted = false; for (auto& o : h2.Take()) if (o.msg[0] == 'G') drifted = true;
        int left = 0; for (auto& t : h2.trash) if (t.born == 0) left++;
        CHECK(left == 0, "2 分鐘沒撿的垃圾會漂走"); (void)drifted;
    }
    // ---------- 投票關房 ----------
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        n.c["p1aaaa"]; n.Say("p1aaaa", "H 一號", now);
        h.RequestClose(now); n.Flush();
        CHECK(h.voting && !h.closed, "2 人：房主發起後還要等另一個人");
        n.Say("p1aaaa", "V 1", now);
        CHECK(h.closed && n.c["p1aaaa"].closed, "2 人都同意 → 關房");
    }
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        for (const char* id : {"p1aaaa", "p2bbbb", "p3cccc"}) { n.c[id]; n.Say(id, "H x", now); }
        h.RequestClose(now); n.Flush();
        n.Say("p1aaaa", "V 1", now);
        CHECK(h.voting && !h.closed, "4 人：2 票同意（剛好一半）還不夠");
        n.Say("p2bbbb", "V 1", now);
        CHECK(h.closed, "4 人：3 票同意（超過半數）→ 關房");
    }
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        for (const char* id : {"p1aaaa", "p2bbbb", "p3cccc"}) { n.c[id]; n.Say(id, "H x", now); }
        h.RequestClose(now); n.Flush();
        n.Say("p1aaaa", "V 0", now); n.Say("p2bbbb", "V 0", now);
        CHECK(!h.closed && !h.voting, "4 人：2 票不同意 → 不可能過半，投票結束");
        CHECK(n.c["p3cccc"].lastVoteResult == 0, "大家都收到「沒通過」");
        CHECK(h.background && h.Online() == 3, "沒通過 → 房間在房主裝置背景繼續跑，其他人照玩");
        int id = h.trash[0].id; n.Say("p3cccc", "P " + Num(id), now);
        CHECK(n.c["p3cccc"].myPicked == 1, "房主在背景時大家還能撿");
    }
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        for (const char* id : {"p1aaaa", "p2bbbb"}) { n.c[id]; n.Say(id, "H x", now); }
        h.RequestClose(now); n.Flush(); n.Say("p1aaaa", "V 1", now);   // 3 人 2 票同意 = 過半
        CHECK(h.closed, "3 人：2 票同意（超過半數）→ 關房");
    }
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        for (const char* id : {"p1aaaa", "p2bbbb", "p3cccc"}) { n.c[id]; n.Say(id, "H x", now); }
        h.RequestClose(now); n.Flush();
        n.Say("p1aaaa", "V 1", now);
        now += VOTE_MS; h.Tick(now); n.Flush();
        CHECK(!h.closed && h.background, "投票時間到，2/4 沒過半 → 不關，房間轉背景");
    }
    {
        now = 0; Host h("r", "房主", R, now); h.Take();
        h.RequestClose(now);
        CHECK(h.closed, "只有房主一個人 → 按關閉直接關");
    }
    // ---------- 0 人 5 秒自動關 ----------
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        n.c["p1aaaa"]; n.Say("p1aaaa", "H x", now);
        h.HostToBackground(now); n.Flush();
        n.Say("p1aaaa", "B", now);
        CHECK(h.Online() == 0, "房主在背景＋最後一個人離開 → 0 人");
        now += 4000; h.Tick(now);
        CHECK(!h.closed, "4 秒：還沒關（等有沒有人加入）");
        n.c["p2bbbb"]; n.Say("p2bbbb", "H 新人", now); now += 3000; h.Tick(now);
        CHECK(!h.closed && h.emptySince < 0, "5 秒內有人加入 → 取消關房");
        n.Say("p2bbbb", "B", now); now += 4999; h.Tick(now);
        CHECK(!h.closed, "又變 0 人，4.999 秒還開著");
        now += 1; h.Tick(now); n.Flush();
        CHECK(h.closed, "滿 5 秒沒人加入 → 關閉伺服器 = 關房");
        CHECK(!h.OnMessage("p3cccc", "H x", now), "關房後不能再加入");
    }
    // ---------- 斷線重連 ----------
    {
        now = 0; Host h("r", "房主", R, now); Net n(h); h.Take();
        n.c["p1aaaa"]; n.Say("p1aaaa", "H 一號", now);
        n.Say("p1aaaa", "P " + Num(h.trash[0].id), now);
        h.OnDisconnect("p1aaaa", now); n.Flush();
        now += 30000; h.Tick(now);
        n.c["p1aaaa"] = Client(); n.Say("p1aaaa", "H 一號", now);
        CHECK(h.players["p1aaaa"].picked == 1 && n.Same("p1aaaa"), "斷線 30 秒回來：成績還在、垃圾重新同步");
        h.OnDisconnect("p1aaaa", now); now += REJOIN_MS; h.Tick(now);
        CHECK(h.players.count("p1aaaa") == 0, "斷線超過 60 秒就移除");
        CHECK(!h.closed, "房主還在，房間不會因為別人斷線而關");
    }
    printf(fails ? "\n%d FAILED\n" : "\nALL PASSED\n", fails);
    return fails ? 1 : 0;
}
