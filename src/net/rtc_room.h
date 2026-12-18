// 多人房間：電腦版、手機版的連線（跟網頁版 game.js 的 Room 一模一樣的流程，所以可以跟網頁版的人一起玩）
//   配對：/api/room（開房、心跳、列表、交換連線資訊）
//   連線：WebRTC DataChannel（libdatachannel），房主的裝置就是伺服器
// 用法：
//   rtcroom::Init(http)       http 是平台提供的「同步」HTTP 函式（會在背景執行緒呼叫）
//   rtcroom::Cmd(cmd)         遊戲送來的指令（open / join / list / send / players / close / leave）
//   rtcroom::Poll(ev)         主執行緒每幀拿事件，交給 Game_RoomEvent
//   rtcroom::Hosting()        自己是不是房主（決定要不要在背景繼續跑）
//   rtcroom::Shutdown()       程式結束前呼叫：房主會通知伺服器關房
#pragma once
#include <rtc/rtc.hpp>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rtcroom {
using HttpFn = int (*)(const std::string& method, const std::string& path, const std::string& body, std::string& out);
using Clock = std::chrono::steady_clock;

// ---------------------------------------------------------------- 小工具：base64（UTF-8）、JSON 字串
inline std::string B64(const std::string& s) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o; size_t i = 0;
    for (; i + 2 < s.size(); i += 3) {
        unsigned v = ((unsigned char)s[i] << 16) | ((unsigned char)s[i + 1] << 8) | (unsigned char)s[i + 2];
        o += T[v >> 18]; o += T[(v >> 12) & 63]; o += T[(v >> 6) & 63]; o += T[v & 63];
    }
    if (i + 1 == s.size()) { unsigned v = (unsigned char)s[i] << 16; o += T[v >> 18]; o += T[(v >> 12) & 63]; o += "=="; }
    else if (i + 2 == s.size()) { unsigned v = ((unsigned char)s[i] << 16) | ((unsigned char)s[i + 1] << 8); o += T[v >> 18]; o += T[(v >> 12) & 63]; o += T[(v >> 6) & 63]; o += '='; }
    return o;
}
inline std::string UnB64(const std::string& s) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+' || c == '-') return 62; if (c == '/' || c == '_') return 63; return -1; };
    std::string o; unsigned acc = 0; int bits = 0;
    for (char c : s) { int v = val(c); if (v < 0) continue; acc = (acc << 6) | v; bits += 6; if (bits >= 8) { bits -= 8; o += (char)((acc >> bits) & 255); } }
    return o;
}
inline std::string JsonStr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\"; else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t"; else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; } else o += (char)c;
    }
    return o + "\"";
}
// 讀出 {"t":"offer","sdp":"..."} 裡某個欄位的字串
inline bool JsonGet(const std::string& j, const std::string& key, std::string& out) {
    size_t p = j.find("\"" + key + "\""); if (p == std::string::npos) return false;
    p = j.find(':', p); if (p == std::string::npos) return false;
    p = j.find('"', p); if (p == std::string::npos) return false;
    out.clear();
    for (size_t i = p + 1; i < j.size(); i++) {
        char c = j[i];
        if (c == '"') return true;
        if (c != '\\') { out += c; continue; }
        if (++i >= j.size()) return false;
        char e = j[i];
        if (e == 'n') out += '\n'; else if (e == 'r') out += '\r'; else if (e == 't') out += '\t'; else if (e == 'b') out += '\b'; else if (e == 'f') out += '\f';
        else if (e == 'u' && i + 4 < j.size()) {
            unsigned cp = (unsigned)strtoul(j.substr(i + 1, 4).c_str(), nullptr, 16); i += 4;
            if (cp < 0x80) out += (char)cp;
            else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 63)); }
            else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
        } else out += e;
    }
    return false;
}
inline std::vector<std::string> Split(const std::string& s, char d) {
    std::vector<std::string> v; size_t p = 0;
    for (;;) { size_t e = s.find(d, p); if (e == std::string::npos) { v.push_back(s.substr(p)); break; } v.push_back(s.substr(p, e - p)); p = e + 1; }
    return v;
}
inline std::string UrlEnc(const std::string& s) {
    std::string o; char b[4];
    for (unsigned char c : s) { if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c; else { snprintf(b, sizeof(b), "%%%02X", c); o += b; } }
    return o;
}

// ---------------------------------------------------------------- 狀態（只在背景執行緒裡改）
struct Peer { std::shared_ptr<rtc::PeerConnection> pc; std::shared_ptr<rtc::DataChannel> dc; bool gone = false; };
struct Timer { int id; Clock::time_point at; int every; std::function<void()> fn; };
struct State {
    HttpFn http = nullptr;
    std::string me, role, code, hkey, hostId;
    int players = 1, gen = 0;              // gen：每次重設就加一，舊的連線回呼會自動作廢
    std::map<std::string, std::shared_ptr<Peer>> peers;
    std::shared_ptr<rtc::PeerConnection> pc;   // 玩家：連到房主
    std::shared_ptr<rtc::DataChannel> dc;
    bool opened = false;
    std::vector<Timer> timers; int nextTimer = 1;
};
inline State& St() { static State s; return s; }

// 背景執行緒：工作佇列 + 計時器
inline std::mutex& JobMx() { static std::mutex m; return m; }
inline std::condition_variable& JobCv() { static std::condition_variable c; return c; }
inline std::deque<std::function<void()>>& Jobs() { static std::deque<std::function<void()>> q; return q; }
inline std::atomic<bool>& Quit() { static std::atomic<bool> q{ false }; return q; }
inline std::atomic<bool>& HostFlag() { static std::atomic<bool> h{ false }; return h; }
inline void Post(std::function<void()> f) { { std::lock_guard<std::mutex> lk(JobMx()); Jobs().push_back(std::move(f)); } JobCv().notify_one(); }

// 給遊戲的事件（主執行緒拿）
inline std::mutex& EvMx() { static std::mutex m; return m; }
inline std::deque<std::string>& Evs() { static std::deque<std::string> q; return q; }
inline void Emit(const std::string& e) { std::lock_guard<std::mutex> lk(EvMx()); Evs().push_back(e); }

inline rtc::Configuration Cfg() {
    rtc::Configuration c;
    c.iceServers.emplace_back("stun:stun.cloudflare.com:3478");
    c.iceServers.emplace_back("stun:stun.l.google.com:19302");
    c.disableAutoNegotiation = true;   // 先接好回呼再開始交換連線資訊
    return c;
}
inline int Api(const std::string& method, const std::string& a, const std::string& body, const std::string& qs, std::string& out) {
    out.clear();
    if (!St().http) return 0;
    return St().http(method, "/api/room?a=" + a + qs, body, out);
}
inline int Signal(const std::string& to, const std::string& type, const std::string& sdp) {
    State& S = St(); std::string out;
    std::string payload = "{\"t\":" + JsonStr(type) + ",\"sdp\":" + JsonStr(sdp) + "}";
    return Api("POST", "signal", S.code + "\n" + S.me + "\n" + to + "\n" + B64(payload), "", out);
}
inline int Every(int ms, std::function<void()> fn, bool repeat = true) {
    State& S = St(); int id = S.nextTimer++;
    S.timers.push_back({ id, Clock::now() + std::chrono::milliseconds(ms), repeat ? ms : 0, std::move(fn) });
    return id;
}
inline void Reset() {
    State& S = St();
    S.gen++; S.timers.clear();
    for (auto& kv : S.peers) { try { if (kv.second->pc) kv.second->pc->close(); } catch (...) {} }
    S.peers.clear();
    try { if (S.pc) S.pc->close(); } catch (...) {}
    S.pc.reset(); S.dc.reset(); S.opened = false;
    S.role.clear(); S.code.clear(); S.hkey.clear(); S.hostId.clear();
    HostFlag() = false;
}
// 等連線資訊收集完（最多 3 秒，跟網頁版一樣不用 trickle），然後把完整的 SDP 交出去
inline void WhenGathered(std::shared_ptr<rtc::PeerConnection> pc, int gen, std::function<void(std::string)> done) {
    auto fired = std::make_shared<std::atomic<bool>>(false);
    auto fire = [pc, gen, done, fired]() {
        if (fired->exchange(true) || gen != St().gen) return;
        auto d = pc->localDescription();
        if (d) done(std::string(*d));
    };
    pc->onGatheringStateChange([fire](rtc::PeerConnection::GatheringState s) {
        if (s == rtc::PeerConnection::GatheringState::Complete) Post(fire);
    });
    Every(3000, fire, false);
}

// ---------------------------------------------------------------- 房主：有人送來 offer
inline void HostPeer(const std::string& from, const std::string& sdp) {
    State& S = St(); int gen = S.gen;
    auto old = S.peers.find(from);
    if (old != S.peers.end()) { try { old->second->pc->close(); } catch (...) {} S.peers.erase(old); }
    auto peer = std::make_shared<Peer>();
    peer->pc = std::make_shared<rtc::PeerConnection>(Cfg());
    S.peers[from] = peer;
    std::weak_ptr<Peer> wp = peer;
    auto drop = [from, wp, gen]() {
        Post([from, wp, gen]() {
            auto p = wp.lock(); State& S = St();
            if (!p || p->gone || gen != S.gen) return;
            auto it = S.peers.find(from);
            if (it == S.peers.end() || it->second != p) return;
            p->gone = true; S.peers.erase(it); Emit("drop " + from);
        });
    };
    peer->pc->onDataChannel([from, wp, drop](std::shared_ptr<rtc::DataChannel> dc) {
        dc->onMessage([from](rtc::message_variant m) {
            if (auto s = std::get_if<std::string>(&m)) Emit("msg " + from + "\n" + *s);
            else if (auto b = std::get_if<rtc::binary>(&m)) Emit("msg " + from + "\n" + std::string((const char*)b->data(), b->size()));
        });
        dc->onClosed(drop);
        Post([wp, dc]() { if (auto p = wp.lock()) p->dc = dc; });
    });
    peer->pc->onStateChange([drop](rtc::PeerConnection::State s) {
        if (s == rtc::PeerConnection::State::Failed || s == rtc::PeerConnection::State::Closed) drop();
    });
    WhenGathered(peer->pc, gen, [from](std::string sdp) { Signal(from, "answer", sdp); });
    peer->pc->setRemoteDescription(rtc::Description(sdp, "offer"));
    peer->pc->setLocalDescription(rtc::Description::Type::Answer);   // 產生 answer、開始收集連線資訊
}
inline void PollSignals() {
    State& S = St(); std::string out;
    if (S.code.empty()) return;
    int st = Api("GET", "poll", "", "&code=" + S.code + "&me=" + S.me, out);
    if (st != 200 || out.empty()) return;
    for (auto& line : Split(out, '\n')) {
        size_t t = line.find('\t'); if (t == std::string::npos) continue;
        std::string from = line.substr(0, t), j = UnB64(line.substr(t + 1)), type, sdp;
        if (!JsonGet(j, "t", type) || !JsonGet(j, "sdp", sdp)) continue;
        try {
            if (S.role == "host" && type == "offer") HostPeer(from, sdp);
            if (S.role == "client" && type == "answer" && S.pc && !S.pc->remoteDescription()) S.pc->setRemoteDescription(rtc::Description(sdp, "answer"));
        } catch (...) {}
    }
}

// ---------------------------------------------------------------- 指令
inline void Open(const std::string& me, const std::string& pub, const std::string& name) {
    Reset(); State& S = St(); std::string out;
    int st = Api("POST", "open", me + "\n" + name + "\n" + pub + "\n8", "", out);
    if (st != 200) { Emit(std::string("error ") + (st == 400 ? "房名不能用，換個名字試試" : "開房失敗，請檢查網路")); return; }
    auto f = Split(out, '\n');
    if (f.size() < 2) { Emit("error 開房失敗"); return; }
    S.code = f[0]; S.hkey = f[1]; S.me = me; S.role = "host"; S.players = 1; HostFlag() = true;
    Every(1500, PollSignals);
    Every(5000, []() { State& S = St(); std::string o; Api("POST", "beat", S.code + "\n" + S.hkey + "\n" + std::to_string(S.players), "", o); });
    Emit("opened " + S.code);
}
inline void Join(const std::string& me, const std::string& code) {
    Reset(); State& S = St(); std::string out;
    int st = Api("GET", "info", "", "&code=" + UrlEnc(code), out);
    if (st != 200) { Emit(std::string("error ") + (st == 404 ? "找不到這個房號（房間可能已經關了）" : "連線失敗，請檢查網路")); return; }
    auto f = Split(out, '\t');
    if (f.size() < 4) { Emit("error 連線失敗"); return; }
    if (atoi(f[1].c_str()) >= atoi(f[2].c_str())) { Emit("error 房間滿了"); return; }
    S.me = me; S.code = code; S.role = "client"; S.hostId = f[3];
    int gen = S.gen;
    auto pc = S.pc = std::make_shared<rtc::PeerConnection>(Cfg());
    rtc::DataChannelInit init; init.reliability.unordered = false;
    auto dc = S.dc = pc->createDataChannel("bt", init);
    auto lost = [gen]() { Post([gen]() { State& S = St(); if (gen == S.gen && S.opened && S.role == "client") { Reset(); Emit("lost"); } }); };
    dc->onOpen([gen]() { Post([gen]() { State& S = St(); if (gen != S.gen) return; S.opened = true; S.timers.clear(); Emit("joined"); }); });
    dc->onMessage([](rtc::message_variant m) {
        if (auto s = std::get_if<std::string>(&m)) Emit("msg host\n" + *s);
        else if (auto b = std::get_if<rtc::binary>(&m)) Emit("msg host\n" + std::string((const char*)b->data(), b->size()));
    });
    dc->onClosed(lost);
    pc->onStateChange([lost](rtc::PeerConnection::State s) { if (s == rtc::PeerConnection::State::Failed) lost(); });
    WhenGathered(pc, gen, [gen](std::string sdp) {
        State& S = St();
        // 原生版一定當 DTLS 的發起方（mbedTLS 讀不了新版 Chrome 拆成好幾片的 ClientHello）
        size_t p = sdp.find("a=setup:actpass");
        while (p != std::string::npos) { sdp.replace(p, 15, "a=setup:active"); p = sdp.find("a=setup:actpass", p); }
        if (Signal(S.hostId, "offer", sdp) != 200) { Reset(); Emit("error 房間已經關了"); return; }
        Every(1000, PollSignals);
    });
    pc->setLocalDescription(rtc::Description::Type::Offer);   // 產生 offer、開始收集連線資訊
    Every(15000, [gen]() { State& S = St(); if (gen == S.gen && !S.opened) { Reset(); Emit("error 連不上房主（這個網路可能不支援，換個網路試試）"); } }, false);
}
inline void CloseHost() {
    State& S = St(); std::string o;
    if (S.role == "host" && !S.code.empty()) Api("POST", "close", S.code + "\n" + S.hkey, "", o);
}
inline void Run(const std::string& c) {
    auto lines = Split(c, '\n'); const std::string& op = lines[0]; State& S = St();
    auto rest = [&](size_t from, const char* sep) { std::string r; for (size_t i = from; i < lines.size(); i++) { if (i > from) r += sep; r += lines[i]; } return r; };
    if (op == "list") { std::string out; int st = Api("GET", "list", "", "", out); Emit("list\n" + (st == 200 ? out : std::string())); }
    else if (op == "open" && lines.size() >= 3) Open(lines[1], lines[2], rest(3, " "));
    else if (op == "join" && lines.size() >= 3) Join(lines[1], lines[2]);
    else if (op == "send" && lines.size() >= 2) {
        std::string data = rest(2, "\n");
        try {
            if (S.role == "client" && S.dc && S.dc->isOpen()) S.dc->send(data);
            else if (S.role == "host") { auto it = S.peers.find(lines[1]); if (it != S.peers.end() && it->second->dc && it->second->dc->isOpen()) it->second->dc->send(data); }
        } catch (...) {}
    }
    else if (op == "players" && lines.size() >= 2) S.players = atoi(lines[1].c_str());
    else if (op == "close") { CloseHost(); Reset(); }
    else if (op == "leave") {   // 讓剛送出的「B」（我走了）有時間送到房主那邊再斷線
        int gen = S.gen;
        if (S.role == "client" && S.dc) Every(400, [gen]() { if (gen == St().gen) Reset(); }, false); else Reset();
    }
}
inline void Loop() {
    while (!Quit()) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lk(JobMx());
            auto until = Clock::now() + std::chrono::milliseconds(500);
            for (auto& t : St().timers) if (t.at < until) until = t.at;
            JobCv().wait_until(lk, until, [] { return !Jobs().empty() || Quit(); });
            if (!Jobs().empty()) { job = std::move(Jobs().front()); Jobs().pop_front(); }
        }
        if (Quit()) break;
        if (job) { try { job(); } catch (...) {} continue; }
        // 到期的計時器（逐一執行，執行中可能重設清單）
        auto now = Clock::now();
        for (size_t i = 0; i < St().timers.size(); i++) {
            Timer& t = St().timers[i];
            if (t.at > now) continue;
            int id = t.id, every = t.every; auto fn = t.fn;
            if (every > 0) t.at = now + std::chrono::milliseconds(every);
            else St().timers.erase(St().timers.begin() + i);
            try { fn(); } catch (...) {}
            break;   // 清單可能變了，下一圈再看
            (void)id;
        }
    }
}
inline std::thread& Worker() { static std::thread t; return t; }

// ---------------------------------------------------------------- 對外
inline void Init(HttpFn http) {
    St().http = http;
    if (!Worker().joinable()) Worker() = std::thread(Loop);
}
inline void Cmd(const std::string& c) { Post([c]() { Run(c); }); }
inline bool Poll(std::string& ev) {
    std::lock_guard<std::mutex> lk(EvMx());
    if (Evs().empty()) return false;
    ev = std::move(Evs().front()); Evs().pop_front(); return true;
}
inline bool Hosting() { return HostFlag(); }
inline void Shutdown() {
    if (!Worker().joinable()) return;
    std::mutex m; std::condition_variable cv; bool done = false;
    Post([&]() { CloseHost(); Reset(); std::lock_guard<std::mutex> lk(m); done = true; cv.notify_one(); });
    { std::unique_lock<std::mutex> lk(m); cv.wait_for(lk, std::chrono::seconds(4), [&] { return done; }); }
    Quit() = true; JobCv().notify_one();
    Worker().join();
}
}  // namespace rtcroom
