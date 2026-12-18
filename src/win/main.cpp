// 海灘撿瓶子 v2 — Windows 平台層
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <winhttp.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <exdisp.h>
#include <shlguid.h>
#include <servprov.h>
#include <gdiplus.h>
#include <deque>
#include <mutex>
#include "../core.h"
#include "../audio.h"
#include "../net/rtc_room.h"

static const wchar_t* APP_NAME = L"BeachTrash";
static const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
enum { WM_APP_HIDE = WM_APP + 1, WM_APP_SHOW, WM_APP_BAG, WM_APP_TRAY, WM_APP_HTTP };
enum { ID_FULL = 100, ID_SIZE0, ID_SIZE1, ID_SIZE2, ID_SIZE3, ID_Z0, ID_Z1, ID_Z2, ID_MUTE, ID_AUTOSTART,
       ID_AUTOCASUAL, ID_RESETPOS, ID_HOME, ID_GETBAG, ID_HIDE, ID_EXIT, ID_SHOW, ID_MIN, ID_MUSIC };

static HINSTANCE g_inst;
static HWND g_hwnd, g_ghost, g_pop;
static int g_dpi = 96;
static bool g_fs = false; static RECT g_savedRect;
static float g_s = 2, g_ox = 0, g_oy = 0;
static int g_cw = 0, g_ch = 0;
static HDC g_memDC; static HBITMAP g_memBmp, g_memOld;
static HDC g_measDC;
static HFONT g_fonts[4];
static u32 g_px[LW * LH];
enum WMode { WMV_NONE, WMV_PEND, WMV_MOVING };
static WMode g_wmove = WMV_NONE;
static POINT g_downScr, g_dragOff;
static RECT g_binRect; static bool g_binOK = false, g_overBin = false;
static bool g_tracking = false;
static u32 g_lastSave = 0;

// ---------------------------------------------------------------- 平台介面
u32 Now() { return GetTickCount(); }
float MeasureW(int font, const std::wstring& s) {
    if (!g_measDC || !g_fonts[font] || g_s <= 0) return s.size() * FONT_PX[font];
    HGDIOBJ o = SelectObject(g_measDC, g_fonts[font]);
    SIZE z; GetTextExtentPoint32W(g_measDC, s.c_str(), (int)s.size(), &z);
    SelectObject(g_measDC, o);
    return z.cx / g_s;
}
bool P_Fullscreen() { return g_fs; }
bool P_IsMobile() { return false; }
bool P_IsWeb() { return false; }
bool P_IsDemo() { return false; }
void P_OpenUrl(const char* url) { std::wstring u = L"https://beachtrash.huhm.cc"; for (const char* p = url; *p; p++) u += (wchar_t)*p; ShellExecuteW(NULL, L"open", u.c_str(), NULL, NULL, SW_SHOWNORMAL); }
bool P_CanExit() { return true; }
void P_Minimize() { ShowWindow(g_hwnd, SW_MINIMIZE); }

// ---------------------------------------------------------------- 雲端同步 HTTP（WinHTTP）
static const wchar_t* API_HOST = L"beachtrash.huhm.cc";
struct HttpJob { int id; std::string method, path, body; };
struct HttpRes { int id, status; std::string body; };
static std::wstring Widen(const std::string& s) { std::wstring w; for (char ch : s) w += (wchar_t)(unsigned char)ch; return w; }
static int DoHttp(const HttpJob& j, std::string& out) {
    int status = 0;
    HINTERNET ses = WinHttpOpen(L"BeachTrash/2.3", 4 /* AUTOMATIC_PROXY */, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"BeachTrash/2.3", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, 6000, 6000, 8000, 8000);
    HINTERNET con = WinHttpConnect(ses, API_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, Widen(j.method).c_str(), Widen(j.path).c_str(), NULL, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (req && WinHttpSendRequest(req, L"Content-Type: text/plain; charset=utf-8\r\n", (DWORD)-1L,
                                  j.body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)j.body.data(), (DWORD)j.body.size(), (DWORD)j.body.size(), 0)
        && WinHttpReceiveResponse(req, NULL)) {
        DWORD code = 0, sz = sizeof(code);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        status = (int)code;
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(req, &avail) && avail > 0 && out.size() < 1000000) {
            std::string buf(avail, '\0'); DWORD rd = 0;
            if (!WinHttpReadData(req, &buf[0], avail, &rd) || rd == 0) break;
            out.append(buf.data(), rd);
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return status;
}
static DWORD WINAPI HttpThread(LPVOID p) {
    HttpJob* j = (HttpJob*)p;
    HttpRes* r = new HttpRes{ j->id, 0, "" };
    r->status = DoHttp(*j, r->body);
    delete j;
    if (!PostMessageW(g_hwnd, WM_APP_HTTP, 0, (LPARAM)r)) delete r;
    return 0;
}
// ---------------------------------------------------------------- 多人房間（原生 WebRTC，跟網頁版同一套配對）
static int RoomHttp(const std::string& method, const std::string& path, const std::string& body, std::string& out) {
    HttpJob j{ 0, method, path, body };
    return DoHttp(j, out);
}
void P_Room(const std::string& cmd) { rtcroom::Cmd(cmd); }
static void DrainRoom() { std::string ev; while (rtcroom::Poll(ev)) Game_RoomEvent(ev); }
static bool g_exitAfterRoom = false;   // 房主按結束時房裡還有人：先藏到系統匣，房間沒人了再真的結束
static bool RoomKeepsRunning() { return rtcroom::Hosting() && g_rHost && g_rHost->Online() > 1; }
void P_Http(int id, const char* method, const std::string& path, const std::string& body, bool blocking) {
    HttpJob* j = new HttpJob{ id, method, path, body };
    if (blocking) { std::string out; int st = DoHttp(*j, out); delete j; Game_HttpDone(id, st, out); return; }
    HANDLE t = CreateThread(NULL, 0, HttpThread, j, 0, NULL);
    if (t) CloseHandle(t); else { delete j; Game_HttpDone(id, 0, ""); }
}
static void RequestExit();
void P_Exit() { RequestExit(); }

static std::wstring DataDir() {
    wchar_t p[MAX_PATH] = { 0 };
    SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, p);
    std::wstring d = std::wstring(p) + L"\\BeachTrash";
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}
void P_SaveFile(const std::string& data) {
    std::wstring dir = DataDir(), path = dir + L"\\save2.txt", tmp = dir + L"\\save2.tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
std::string P_LoadFile() {
    std::wstring dir = DataDir();
    std::wstring path = dir + L"\\save2.txt";
    bool v1 = false;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) { path = dir + L"\\save.txt"; v1 = true; }   // 舊版存檔
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return "";
    std::string s; char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    if (v1) {   // 只沿用金錢、容量和袋子
        std::string out;
        size_t pos = 0;
        while (pos < s.size()) {
            size_t e = s.find('\n', pos); if (e == std::string::npos) e = s.size();
            std::string line = s.substr(pos, e - pos); pos = e + 1;
            if (!line.compare(0, 6, "money=") || !line.compare(0, 9, "capacity=") || !line.compare(0, 7, "hasBag=") ||
                !line.compare(0, 9, "bagCount=") || !line.compare(0, 5, "size=") || !line.compare(0, 6, "zmode=") ||
                !line.compare(0, 2, "x=") || !line.compare(0, 2, "y=")) out += line + "\n";
            else if (!line.compare(0, 9, "bagCount=")) {}
        }
        int bc = 0; size_t p = s.find("bagCount="); if (p != std::string::npos) bc = atoi(s.c_str() + p + 9);
        char b[64]; snprintf(b, sizeof(b), "bagValue=%d\n", bc); out += b;
        return out;
    }
    return s;
}

// ---------------------------------------------------------------- 音訊（waveOut 串流：背景音樂 + 音效）
static Synth g_synth;
static std::mutex g_amx;
static HWAVEOUT g_wo = nullptr;
static HANDLE g_aev = nullptr, g_athread = nullptr;
static volatile bool g_aquit = false;
static const int AFR = 1024, ANB = 4;
static WAVEHDR g_wh[ANB];
static short g_wbuf[ANB][AFR];
static void FillBuf(int i) {
    float tmp[AFR];
    {
        std::lock_guard<std::mutex> lk(g_amx);
        g_synth.Render(tmp, AFR, g_musicTrack, !S.musicOff && g_visible, !S.mute);
    }
    for (int k = 0; k < AFR; k++) g_wbuf[i][k] = (short)(tmp[k] * 30000);
    g_wh[i].dwFlags &= ~WHDR_DONE;
    waveOutWrite(g_wo, &g_wh[i], sizeof(WAVEHDR));
}
static DWORD WINAPI AudioThread(LPVOID) {
    for (int i = 0; i < ANB; i++) FillBuf(i);
    while (!g_aquit) {
        WaitForSingleObject(g_aev, 200);
        for (int i = 0; i < ANB && !g_aquit; i++) if (g_wh[i].dwFlags & WHDR_DONE) FillBuf(i);
    }
    return 0;
}
static void AudioInit() {
    WAVEFORMATEX f = {};
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 1; f.nSamplesPerSec = 44100; f.wBitsPerSample = 16;
    f.nBlockAlign = 2; f.nAvgBytesPerSec = 88200;
    g_synth.Init(44100);
    g_aev = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&g_wo, WAVE_MAPPER, &f, (DWORD_PTR)g_aev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { g_wo = nullptr; return; }
    for (int i = 0; i < ANB; i++) {
        g_wh[i] = {}; g_wh[i].lpData = (LPSTR)g_wbuf[i]; g_wh[i].dwBufferLength = AFR * 2;
        waveOutPrepareHeader(g_wo, &g_wh[i], sizeof(WAVEHDR));
    }
    g_athread = CreateThread(NULL, 0, AudioThread, NULL, 0, NULL);
}
static void AudioShutdown() {
    if (!g_wo) return;
    g_aquit = true; SetEvent(g_aev);
    if (g_athread) { WaitForSingleObject(g_athread, 1000); CloseHandle(g_athread); }
    waveOutReset(g_wo);
    for (int i = 0; i < ANB; i++) waveOutUnprepareHeader(g_wo, &g_wh[i], sizeof(WAVEHDR));
    waveOutClose(g_wo); g_wo = nullptr;
}
void P_Beep(int kind) {
    if (S.mute || !g_wo) return;
    std::lock_guard<std::mutex> lk(g_amx);
    g_synth.Play(kind);
}

// ---------------------------------------------------------------- 系統匣圖示 / 顯示視窗
static NOTIFYICONDATAW g_nid;
static UINT g_msgTaskbarCreated;
static void TrayAdd() {
    g_nid = {}; g_nid.cbSize = sizeof(g_nid); g_nid.hWnd = g_hwnd; g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
    wcscpy(g_nid.szTip, L"海灘撿瓶子（點我顯示）");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}
static void ApplyZ();
static void ShowMain() {
    g_visible = true; g_exitAfterRoom = false;
    ShowWindow(g_hwnd, IsIconic(g_hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_hwnd);
    ApplyZ();
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static void HideMain() { ShowWindow(g_hwnd, SW_HIDE); ShowWindow(g_ghost, SW_HIDE); g_visible = false; SaveNow(); }
static void RequestExit() {
    if (!RoomKeepsRunning()) { DestroyWindow(g_hwnd); return; }
    // 房裡還有其他人：房間繼續在這台電腦的背景開著，大家都走了（或投票關房）才結束
    if (g_rHost) g_rHost->HostToBackground(Now());
    g_exitAfterRoom = true;
    HideMain();
    NOTIFYICONDATAW n = g_nid; n.uFlags = NIF_INFO | NIF_TIP;
    wcscpy(n.szTip, L"海灘撿瓶子：多人房間還開著");
    wcscpy(n.szInfoTitle, L"多人房間還開著");
    wcscpy(n.szInfo, L"房裡還有人在玩，房間會在背景繼續開著；大家都離開後會自動關閉。點這個圖示可以回到遊戲。");
    n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// ---------------------------------------------------------------- 開機自動啟動
static bool GetAutostart() {
    HKEY k; bool on = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        on = RegQueryValueExW(k, APP_NAME, NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
        RegCloseKey(k);
    }
    return on;
}
static void SetAutostart(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
        std::wstring v = L"\"" + std::wstring(exe) + L"\"";
        RegSetValueExW(k, APP_NAME, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    } else RegDeleteValueW(k, APP_NAME);
    RegCloseKey(k);
}

// ---------------------------------------------------------------- 找桌面上的資源回收筒
static const wchar_t* RECYCLE_GUID = L"645FF040-5081-101B-9F08-08002B30309D";
static bool FindRecycleBin(RECT* out) {
    bool ok = false;
    IShellWindows* psw = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_IShellWindows, (void**)&psw)) || !psw) return false;
    VARIANT loc; VariantInit(&loc); loc.vt = VT_I4; loc.lVal = CSIDL_DESKTOP;
    VARIANT empty; VariantInit(&empty);
    long lhwnd = 0; IDispatch* disp = nullptr;
    if (psw->FindWindowSW(&loc, &empty, SWC_DESKTOP, &lhwnd, SWFO_NEEDDISPATCH, &disp) == S_OK && disp) {
        IServiceProvider* sp = nullptr;
        if (SUCCEEDED(disp->QueryInterface(IID_IServiceProvider, (void**)&sp)) && sp) {
            IShellBrowser* sb = nullptr;
            if (SUCCEEDED(sp->QueryService(SID_STopLevelBrowser, IID_IShellBrowser, (void**)&sb)) && sb) {
                IShellView* sv = nullptr;
                if (SUCCEEDED(sb->QueryActiveShellView(&sv)) && sv) {
                    HWND hDef = nullptr; sv->GetWindow(&hDef);
                    HWND hLV = hDef ? FindWindowExW(hDef, nullptr, L"SysListView32", nullptr) : nullptr;
                    HWND ref = hLV ? hLV : hDef;
                    IFolderView* fv = nullptr;
                    if (ref && IsWindowVisible(ref) && SUCCEEDED(sv->QueryInterface(IID_IFolderView, (void**)&fv)) && fv) {
                        IShellFolder* sf = nullptr;
                        if (SUCCEEDED(fv->GetFolder(IID_IShellFolder, (void**)&sf)) && sf) {
                            int n = 0; fv->ItemCount(SVGIO_ALLVIEW, &n);
                            POINT spc = { 0, 0 }; fv->GetSpacing(&spc);
                            for (int i = 0; i < n && !ok; i++) {
                                PITEMID_CHILD pidl = nullptr;
                                if (FAILED(fv->Item(i, &pidl)) || !pidl) continue;
                                STRRET sr; wchar_t name[MAX_PATH * 2] = { 0 };
                                if (SUCCEEDED(sf->GetDisplayNameOf(pidl, SHGDN_FORPARSING, &sr)) &&
                                    SUCCEEDED(StrRetToBufW(&sr, pidl, name, MAX_PATH * 2)) && StrStrIW(name, RECYCLE_GUID)) {
                                    POINT pt;
                                    if (SUCCEEDED(fv->GetItemPosition(pidl, &pt))) {
                                        ClientToScreen(ref, &pt);
                                        int sx = spc.x > 16 ? spc.x : 76, sy = spc.y > 16 ? spc.y : 90;
                                        SetRect(out, pt.x, pt.y, pt.x + sx, pt.y + sy);
                                        ok = true;
                                    }
                                }
                                CoTaskMemFree(pidl);
                            }
                            sf->Release();
                        }
                        fv->Release();
                    }
                    sv->Release();
                }
                sb->Release();
            }
            sp->Release();
        }
        disp->Release();
    }
    psw->Release();
    return ok;
}

// ---------------------------------------------------------------- 拖曳中的袋子（桌面幽靈視窗）
static const int GHW = 34, GHH = 36;
static u32 g_ghostPx[GHW * GHH];
static int GhostScale() { return std::max(2, (int)lroundf(g_s)); }
static void PaintGhost(HDC dc) {
    Canvas c{ g_ghostPx, GHW, GHH };
    for (auto& p : g_ghostPx) p = 0xFF00FF;
    DrawBag(c, GHW / 2, GHH - 1, S.capacity ? (float)S.bagCount / S.capacity : 0, true, g_overBin, 0);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = GHW; bmi.bmiHeader.biHeight = -GHH;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    int k = GhostScale();
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, GHW * k, GHH * k, 0, 0, GHW, GHH, g_ghostPx, &bmi, DIB_RGB_COLORS, SRCCOPY);
}
static LRESULT CALLBACK GhostProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); PaintGhost(dc); EndPaint(h, &ps); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, m, w, l);
}
void P_MoveGhost() {
    POINT p; GetCursorPos(&p);
    int k = GhostScale();
    SetWindowPos(g_ghost, HWND_TOPMOST, p.x - GHW * k / 2, p.y - GHH * k * 2 / 3, GHW * k, GHH * k, SWP_NOACTIVATE);
    bool over = g_binOK && PtInRect(&g_binRect, p);
    if (over != g_overBin) { g_overBin = over; InvalidateRect(g_ghost, NULL, FALSE); }
}
void P_BeginGhost() {
    g_binOK = FindRecycleBin(&g_binRect);
    if (g_binOK) InflateRect(&g_binRect, 8, 8);
    g_overBin = false;
    P_MoveGhost();
    ShowWindow(g_ghost, SW_SHOWNOACTIVATE);
    InvalidateRect(g_ghost, NULL, FALSE);
}
int P_EndGhost() {
    ShowWindow(g_ghost, SW_HIDE);
    POINT p; GetCursorPos(&p);
    if (!g_binOK) return 0;
    return PtInRect(&g_binRect, p) ? 2 : 1;
}

// ---------------------------------------------------------------- 彈窗佇列
static std::deque<std::wstring> g_popQ;
static std::wstring g_popText;
static u32 g_popT0; static bool g_popActive = false;
static int g_popPs = 3, g_popW = 0, g_popH = 0;
static HFONT g_popFont;
static std::vector<u32> g_popPx;
static const UINT TFMT = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX;
static void DrawOutlined(HDC dc, const wchar_t* s, RECT r, COLORREF col, UINT fmt, int o) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(10, 14, 24));
    for (int dy = -o; dy <= o; dy += o) for (int dx = -o; dx <= o; dx += o) {
        if (!dx && !dy) continue;
        RECT rr = r; OffsetRect(&rr, dx, dy); DrawTextW(dc, s, -1, &rr, fmt);
    }
    SetTextColor(dc, col);
    DrawTextW(dc, s, -1, &r, fmt);
}
static void PaintPopup(HDC dc) {
    int ps = g_popPs, W = g_popW, H = g_popH;
    g_popPx.assign(W * H, 0);
    Canvas c{ g_popPx.data(), W, H };
    WoodPanel(c, 0, 0, W, H);
    DrawSpr(c, SP_COIN, 7, (H - 16) / 2, false, false, 2);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W; bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    HDC mdc = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, W * ps, H * ps);
    HGDIOBJ ob = SelectObject(mdc, bmp);
    SetStretchBltMode(mdc, COLORONCOLOR);
    StretchDIBits(mdc, 0, 0, W * ps, H * ps, 0, 0, W, H, c.p, &bmi, DIB_RGB_COLORS, SRCCOPY);
    HGDIOBJ of = SelectObject(mdc, g_popFont);
    RECT r = { 28 * ps, 0, (W - 6) * ps, H * ps };
    DrawOutlined(mdc, g_popText.c_str(), r, RGB(255, 255, 255), TFMT | DT_CENTER, std::max(1, ps / 2));
    SelectObject(mdc, of);
    BitBlt(dc, 0, 0, W * ps, H * ps, mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, ob); DeleteObject(bmp); DeleteDC(mdc);
}
static u32 g_popDur = 2300;
static void ShowNextPopup();
static LRESULT CALLBACK PopProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); PaintPopup(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_TIMER: {
        u32 e = GetTickCount() - g_popT0;
        if (e > g_popDur) { KillTimer(h, 1); ShowWindow(h, SW_HIDE); g_popActive = false; ShowNextPopup(); return 0; }
        BYTE a = 255;
        if (e < 120) a = (BYTE)(255 * e / 120); else if (e > g_popDur - 500) a = (BYTE)(255 * (g_popDur - e) / 500);
        SetLayeredWindowAttributes(h, 0, a, LWA_ALPHA);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
static void ShowNextPopup() {
    if (g_popActive || g_popQ.empty()) return;
    g_popText = g_popQ.front(); g_popQ.pop_front();
    HMONITOR mon = MonitorFromWindow(IsWindowVisible(g_hwnd) ? g_hwnd : NULL, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(mon, &mi);
    int maxW = (int)((mi.rcWork.right - mi.rcWork.left) * 0.9);
    int ps = std::max(2, (int)lround(3.0 * g_dpi / 96.0));
    SIZE ts{};
    for (;;) {   // 長的字（漂流瓶知識）太寬就縮小，不要超出螢幕
        if (g_popFont) DeleteObject(g_popFont);
        g_popFont = CreateFontW(-(int)lround(10.0 * ps), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
        HGDIOBJ o = SelectObject(g_measDC, g_popFont);
        GetTextExtentPoint32W(g_measDC, g_popText.c_str(), (int)g_popText.size(), &ts);
        SelectObject(g_measDC, o);
        if (ps <= 1 || (28 + (ts.cx + ps - 1) / ps + 10) * ps <= maxW) break;
        ps--;
    }
    g_popPs = ps;
    g_popDur = g_popText.size() > 24 ? 4200 : 2300;
    g_popW = 28 + (ts.cx + ps - 1) / ps + 10; g_popH = 28;
    int W = g_popW * ps, H = g_popH * ps;
    int x = (mi.rcWork.left + mi.rcWork.right - W) / 2, y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top) * 2 / 5 - H / 2;
    SetWindowPos(g_pop, HWND_TOPMOST, x, y, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetLayeredWindowAttributes(g_pop, 0, 0, LWA_ALPHA);
    g_popT0 = GetTickCount(); g_popActive = true;
    InvalidateRect(g_pop, NULL, FALSE);
    SetTimer(g_pop, 1, 30, NULL);
}
void P_Popup(const std::wstring& s) { g_popQ.push_back(s); if (g_pop) ShowNextPopup(); }

// ---------------------------------------------------------------- 視窗大小 / 全螢幕
typedef UINT(WINAPI* PFN_GetDpiForWindow)(HWND);
static int QueryDpi(HWND h) {
    static PFN_GetDpiForWindow f = (PFN_GetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (f && h) { UINT d = f(h); if (d) return (int)d; }
    HDC dc = GetDC(NULL); int d = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(NULL, dc); return d ? d : 96;
}
static int WinScale() { return std::max(2, (int)lround((2 + S.sizeLevel) * g_dpi / 96.0)); }
static void Layout() {
    RECT rc; GetClientRect(g_hwnd, &rc);
    int cw = std::max(1, (int)(rc.right - rc.left)), ch = std::max(1, (int)(rc.bottom - rc.top));
    float s = std::min(cw / (float)LW, ch / (float)LH);
    bool changed = cw != g_cw || ch != g_ch || fabsf(s - g_s) > 0.001f || !g_memDC;
    g_cw = cw; g_ch = ch; g_s = s;
    g_ox = (cw - LW * s) / 2; g_oy = (ch - LH * s) / 2;
    if (!changed) return;
    HDC sdc = GetDC(NULL);
    if (g_memDC) { SelectObject(g_memDC, g_memOld); DeleteObject(g_memBmp); DeleteDC(g_memDC); }
    g_memDC = CreateCompatibleDC(sdc);
    g_memBmp = CreateCompatibleBitmap(sdc, cw, ch);
    g_memOld = (HBITMAP)SelectObject(g_memDC, g_memBmp);
    ReleaseDC(NULL, sdc);
    for (int i = 0; i < 4; i++) {
        if (g_fonts[i]) DeleteObject(g_fonts[i]);
        g_fonts[i] = CreateFontW(-(int)lroundf(FONT_PX[i] * s), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
    }
}
static void ApplyZ() {
    HWND after = g_fs || S.zmode == 1 ? HWND_TOPMOST : (S.zmode == 2 ? HWND_BOTTOM : HWND_NOTOPMOST);
    SetWindowPos(g_hwnd, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static void DefaultPos(int* x, int* y) {
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int k = WinScale();
    *x = wa.right - LW * k - 24; *y = wa.bottom - LH * k - 24;
}
static void ApplyWindowSize() {
    if (g_fs) return;
    int k = WinScale();
    SetWindowPos(g_hwnd, NULL, 0, 0, LW * k, LH * k, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT wr; GetWindowRect(g_hwnd, &wr);
    if (!MonitorFromRect(&wr, MONITOR_DEFAULTTONULL)) { int x, y; DefaultPos(&x, &y); SetWindowPos(g_hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
}
void P_ToggleFullscreen() {
    Game_CancelDrag();
    if (!g_fs) {
        GetWindowRect(g_hwnd, &g_savedRect);
        HMONITOR mon = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(mon, &mi);
        g_fs = true;
        SetWindowPos(g_hwnd, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
        SetForegroundWindow(g_hwnd); SetFocus(g_hwnd);
    } else {
        g_fs = false;
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, g_savedRect.left, g_savedRect.top, g_savedRect.right - g_savedRect.left,
            g_savedRect.bottom - g_savedRect.top, SWP_FRAMECHANGED | SWP_NOACTIVATE);
        ApplyWindowSize();
        ApplyZ();
    }
    Layout();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// ---------------------------------------------------------------- 繪製
static void Paint(HDC out) {
    Layout();
    Canvas c{ g_px, LW, LH };
    Game_Render(c);
    HDC dc = g_memDC;
    RECT all = { 0, 0, g_cw, g_ch };
    FillRect(dc, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = LW; bmi.bmiHeader.biHeight = -LH;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    int dx = (int)lroundf(g_ox), dy = (int)lroundf(g_oy), dw = (int)lroundf(LW * g_s), dh = (int)lroundf(LH * g_s);
    StretchDIBits(dc, dx, dy, dw, dh, 0, 0, LW, LH, g_px, &bmi, DIB_RGB_COLORS, SRCCOPY);
    int o = std::max(1, (int)lroundf(g_s * 0.45f));
    for (auto& t : g_texts) {
        HGDIOBJ of = SelectObject(dc, g_fonts[t.font]);
        RECT r = { (LONG)lroundf(t.x0 * g_s + g_ox), (LONG)lroundf(t.y0 * g_s + g_oy), (LONG)lroundf(t.x1 * g_s + g_ox), (LONG)lroundf(t.y1 * g_s + g_oy) };
        UINT fmt = TFMT | (t.align == 1 ? DT_LEFT : t.align == 2 ? DT_RIGHT : DT_CENTER);
        DrawOutlined(dc, t.s.c_str(), r, RGB((t.col >> 16) & 255, (t.col >> 8) & 255, t.col & 255), fmt, o);
        SelectObject(dc, of);
    }
    BitBlt(out, 0, 0, g_cw, g_ch, dc, 0, 0, SRCCOPY);
}

// ---------------------------------------------------------------- 右鍵選單
void P_ShowMenu() {
    HMENU m = CreatePopupMenu(), msz = CreatePopupMenu(), mz = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (g_fs ? MF_CHECKED : 0), ID_FULL, L"全螢幕\tF11");
    const wchar_t* sz[] = { L"小", L"中", L"大", L"特大" };
    for (int i = 0; i < 4; i++) AppendMenuW(msz, MF_STRING | (S.sizeLevel == i ? MF_CHECKED : 0) | (g_fs ? MF_GRAYED : 0), ID_SIZE0 + i, sz[i]);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)msz, L"視窗大小（Ctrl+滾輪）");
    AppendMenuW(mz, MF_STRING | (S.zmode == 0 ? MF_CHECKED : 0), ID_Z0, L"一般");
    AppendMenuW(mz, MF_STRING | (S.zmode == 1 ? MF_CHECKED : 0), ID_Z1, L"永遠在最上層");
    AppendMenuW(mz, MF_STRING | (S.zmode == 2 ? MF_CHECKED : 0), ID_Z2, L"釘在桌面（最底層）");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)mz, L"視窗層級");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (S.hasBag ? MF_GRAYED : 0), ID_GETBAG, L"取得垃圾袋\tAlt+T+C");
    AppendMenuW(m, MF_STRING, ID_MIN, L"最小化到工作列");
    AppendMenuW(m, MF_STRING, ID_HIDE, L"隱身\tAlt+S+P（恢復 Alt+S+T 或點系統匣圖示）");
    AppendMenuW(m, MF_STRING, ID_HOME, L"回首頁");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (S.mute ? 0 : MF_CHECKED), ID_MUTE, L"音效");
    AppendMenuW(m, MF_STRING | (S.musicOff ? 0 : MF_CHECKED), ID_MUSIC, L"背景音樂");
    AppendMenuW(m, MF_STRING | (GetAutostart() ? MF_CHECKED : 0), ID_AUTOSTART, L"開機自動啟動");
    AppendMenuW(m, MF_STRING | (S.autoCasual ? MF_CHECKED : 0), ID_AUTOCASUAL, L"啟動時直接進入休閒模式");
    AppendMenuW(m, MF_STRING | (g_fs ? MF_GRAYED : 0), ID_RESETPOS, L"移回右下角");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_EXIT, L"結束");
    POINT p; GetCursorPos(&p);
    SetForegroundWindow(g_hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case ID_FULL: P_ToggleFullscreen(); break;
    case ID_SIZE0: case ID_SIZE1: case ID_SIZE2: case ID_SIZE3: S.sizeLevel = cmd - ID_SIZE0; ApplyWindowSize(); g_dirty = true; break;
    case ID_Z0: case ID_Z1: case ID_Z2: S.zmode = cmd - ID_Z0; ApplyZ(); g_dirty = true; break;
    case ID_GETBAG: GetBag(); break;
    case ID_HIDE: PostMessageW(g_hwnd, WM_APP_HIDE, 0, 0); break;
    case ID_HOME: LeaveRunToTitle(); break;
    case ID_MUTE: S.mute = !S.mute; g_dirty = true; break;
    case ID_MUSIC: S.musicOff = !S.musicOff; g_dirty = true; break;
    case ID_MIN: ShowWindow(g_hwnd, SW_MINIMIZE); break;
    case ID_SHOW: ShowMain(); break;
    case ID_AUTOSTART: SetAutostart(!GetAutostart()); break;
    case ID_AUTOCASUAL: S.autoCasual = !S.autoCasual; g_dirty = true; break;
    case ID_RESETPOS: { int x, y; DefaultPos(&x, &y); SetWindowPos(g_hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); S.winx = x; S.winy = y; g_dirty = true; break; }
    case ID_EXIT: RequestExit(); break;
    }
}

// ---------------------------------------------------------------- 全域熱鍵
static HHOOK g_hook;
static DWORD g_pendKey = 0, g_pendT = 0;
static LRESULT CALLBACK KbProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && (w == WM_KEYDOWN || w == WM_SYSKEYDOWN)) {
        KBDLLHOOKSTRUCT* k = (KBDLLHOOKSTRUCT*)l;
        DWORD vk = k->vkCode, now = GetTickCount();
        bool alt = (k->flags & LLKHF_ALTDOWN) || (GetAsyncKeyState(VK_MENU) & 0x8000);
        bool isAlt = vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU;
        if (!isAlt) {
            if (g_pendKey && now - g_pendT < 1500) {
                UINT msg = 0;
                if (g_pendKey == 'S' && vk == 'P') msg = WM_APP_HIDE;
                else if (g_pendKey == 'S' && vk == 'T') msg = WM_APP_SHOW;
                else if (g_pendKey == 'T' && vk == 'C') msg = WM_APP_BAG;
                if (msg) { g_pendKey = 0; PostMessageW(g_hwnd, msg, 0, 0); return 1; }
            }
            if (alt && (vk == 'S' || vk == 'T')) { g_pendKey = vk; g_pendT = now; }
            else if (vk != g_pendKey) g_pendKey = 0;
        }
    }
    return CallNextHookEx(g_hook, code, w, l);
}

// ---------------------------------------------------------------- 主視窗
static void ToLogical(LPARAM l, float* lx, float* ly) {
    *lx = (GET_X_LPARAM(l) - g_ox) / g_s; *ly = (GET_Y_LPARAM(l) - g_oy) / g_s;
}
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Paint(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED) { g_visible = false; SaveNow(); return 0; }
        if (IsWindowVisible(h)) g_visible = true;
        Layout(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_APP_TRAY:
        if (LOWORD(l) == WM_LBUTTONUP) { if (IsWindowVisible(h) && !IsIconic(h)) SetForegroundWindow(h); else ShowMain(); }
        else if (LOWORD(l) == WM_RBUTTONUP) {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, ID_SHOW, L"顯示遊戲");
            AppendMenuW(m, MF_STRING, ID_HIDE, L"隱身");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, ID_EXIT, L"結束");
            POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
            PostMessageW(h, WM_NULL, 0, 0); DestroyMenu(m);
            if (cmd == ID_SHOW) ShowMain(); else if (cmd == ID_HIDE) HideMain(); else if (cmd == ID_EXIT) RequestExit();
        }
        return 0;
    case WM_MOUSEACTIVATE: return (S.zmode == 2 && !g_fs) ? MA_NOACTIVATE : MA_ACTIVATE;
    case WM_WINDOWPOSCHANGING:
        if (S.zmode == 2 && !g_fs) { WINDOWPOS* wp = (WINDOWPOS*)l; wp->hwndInsertAfter = HWND_BOTTOM; wp->flags &= ~SWP_NOZORDER; }
        break;
    case WM_TIMER: {
        DrainRoom();
        Game_Update();
        if (g_exitAfterRoom && !InRoom()) { DestroyWindow(h); return 0; }
        u32 now = GetTickCount();
        if (g_dirty && now - g_lastSave > 5000) { SaveNow(); g_lastSave = now; }
        if (IsWindowVisible(h)) InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
            float lx = (p.x - g_ox) / g_s, ly = (p.y - g_oy) / g_s;
            SetCursor(LoadCursor(NULL, Game_WantsHand(lx, ly) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        float lx, ly; ToLogical(l, &lx, &ly);
        GetCursorPos(&g_downScr);
        SetCapture(h);
        int r = Game_MouseDown(lx, ly);
        if (r == 1 && !g_fs) {
            RECT wr; GetWindowRect(h, &wr);
            g_dragOff = { g_downScr.x - wr.left, g_downScr.y - wr.top };
            g_wmove = WMV_PEND;
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_tracking) { TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 }; TrackMouseEvent(&tme); g_tracking = true; }
        float lx, ly; ToLogical(l, &lx, &ly);
        if (g_wmove != WMV_NONE && GetCapture() == h) {
            POINT p; GetCursorPos(&p);
            if (g_wmove == WMV_PEND && abs(p.x - g_downScr.x) + abs(p.y - g_downScr.y) > 3) g_wmove = WMV_MOVING;
            if (g_wmove == WMV_MOVING) SetWindowPos(h, NULL, p.x - g_dragOff.x, p.y - g_dragOff.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        Game_MouseMove(lx, ly);
        return 0;
    }
    case WM_MOUSELEAVE: g_tracking = false; if (GetCapture() != h) g_mouseIn = false; return 0;
    case WM_LBUTTONUP: {
        float lx, ly; ToLogical(l, &lx, &ly);
        WMode wm = g_wmove; g_wmove = WMV_NONE;
        if (wm == WMV_MOVING) { RECT wr; GetWindowRect(h, &wr); S.winx = wr.left; S.winy = wr.top; g_dirty = true; ReleaseCapture(); return 0; }
        Game_MouseUp(lx, ly);
        if (GetCapture() == h) ReleaseCapture();
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if ((HWND)l != h) {
            if (g_drag == DR_BAG_DESK) ShowWindow(g_ghost, SW_HIDE);
            if (g_drag != DR_NONE && g_drag != DR_BAGPRESS) Game_CancelDrag();
            g_wmove = WMV_NONE;
        }
        return 0;
    case WM_RBUTTONUP: P_ShowMenu(); return 0;
    case WM_MOUSEWHEEL:
        if ((GET_KEYSTATE_WPARAM(w) & MK_CONTROL) && !g_fs) {
            int d = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1;
            int n = std::min(3, std::max(0, S.sizeLevel + d));
            if (n != S.sizeLevel) { S.sizeLevel = n; ApplyWindowSize(); g_dirty = true; }
        }
        return 0;
    case WM_CHAR:   // 打字（登入、註冊、自己取名字），中文輸入法也會從這裡進來
        if (w >= 32 || w == 8 || w == 9 || w == 13) Game_Char((unsigned)w);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_F11) P_ToggleFullscreen();
        else if (w == VK_ESCAPE) Game_Key(27);
        else if (w == 'P') Game_Key('P');
        return 0;
    case WM_APP_HIDE: HideMain(); return 0;
    case WM_APP_SHOW: ShowMain(); return 0;
    case WM_APP_BAG: GetBag(); return 0;
    case WM_APP_HTTP: { HttpRes* r = (HttpRes*)l; Game_HttpDone(r->id, r->status, r->body); delete r; return 0; }
    case WM_DPICHANGED: {
        g_dpi = HIWORD(w);
        if (!g_fs) { RECT* r = (RECT*)l; int k = WinScale(); SetWindowPos(h, NULL, r->left, r->top, LW * k, LH * k, SWP_NOZORDER | SWP_NOACTIVATE); }
        return 0;
    }
    case WM_DISPLAYCHANGE:
        if (g_fs) { g_fs = false; P_ToggleFullscreen(); }
        else ApplyWindowSize();
        return 0;
    case WM_QUERYENDSESSION: SaveNow(); Game_SyncFlush(); return TRUE;
    case WM_DESTROY:
        rtcroom::Shutdown();   // 房主：通知伺服器關房
        SaveNow();
        Game_SyncFlush();
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        AudioShutdown();
        if (g_hook) UnhookWindowsHookEx(g_hook);
        PostQuitMessage(0);
        return 0;
    }
    if (m == g_msgTaskbarCreated && g_msgTaskbarCreated) { TrayAdd(); return 0; }
    return DefWindowProcW(h, m, w, l);
}

// ---------------------------------------------------------------- 自訂背景
static bool LoadCustomBackground() {
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    PathRemoveFileSpecW(exe);
    const wchar_t* names[] = { L"beach.png", L"beach.jpg", L"beach.jpeg", L"beach.bmp" };
    for (auto nm : names) {
        std::wstring p = std::wstring(exe) + L"\\" + nm;
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        Gdiplus::Bitmap src(p.c_str());
        if (src.GetLastStatus() != Gdiplus::Ok) continue;
        int sw = src.GetWidth(), sh = src.GetHeight();
        if (sw <= 0 || sh <= 0) continue;
        float want = (float)LW / LH, have = (float)sw / sh;
        int cx = 0, cy = 0, cw = sw, ch = sh;
        if (have > want) { cw = (int)(sh * want); cx = (sw - cw) / 2; } else { ch = (int)(sw / want); cy = (sh - ch) / 2; }
        Gdiplus::Bitmap dst(LW, LH, PixelFormat32bppRGB);
        { Gdiplus::Graphics g(&dst); g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
          g.DrawImage(&src, Gdiplus::Rect(0, 0, LW, LH), cx, cy, cw, ch, Gdiplus::UnitPixel); }
        Gdiplus::BitmapData bd; Gdiplus::Rect r(0, 0, LW, LH);
        if (dst.LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &bd) == Gdiplus::Ok) {
            for (int y = 0; y < LH; y++) { u32* row = (u32*)((BYTE*)bd.Scan0 + y * bd.Stride); for (int x = 0; x < LW; x++) g_bg[y * LW + x] = row[x] & 0xFFFFFF; }
            dst.UnlockBits(&bd);
            return true;
        }
    }
    return false;
}

typedef BOOL(WINAPI* PFN_SetDpiCtx)(HANDLE);
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int) {
    g_inst = hi;
    HANDLE mtx = CreateMutexW(NULL, TRUE, L"Local\\BeachTrash_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"BeachTrashWidget", NULL);
        if (other) {   // 已經開著：把原本的視窗叫到最前面
            DWORD pid = 0; GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_APP_SHOW, 0, 0);
        }
        return 0;
    }
    PFN_SetDpiCtx sdc = (PFN_SetDpiCtx)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    if (!sdc || !sdc((HANDLE)-4)) SetProcessDPIAware();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    ULONG_PTR gdipTok; Gdiplus::GdiplusStartupInput gsi; Gdiplus::GdiplusStartup(&gdipTok, &gsi, NULL);
    srand((unsigned)time(nullptr) ^ GetTickCount());
    g_measDC = CreateCompatibleDC(NULL);
    g_customBg = LoadCustomBackground();
    Game_Init();
    rtcroom::Init(RoomHttp);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"BeachTrashWidget";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);
    WNDCLASSEXW gc = { sizeof(gc) }; gc.lpfnWndProc = GhostProc; gc.hInstance = hi; gc.lpszClassName = L"BeachTrashGhost"; RegisterClassExW(&gc);
    WNDCLASSEXW pc = { sizeof(pc) }; pc.lpfnWndProc = PopProc; pc.hInstance = hi; pc.lpszClassName = L"BeachTrashPopup"; RegisterClassExW(&pc);

    g_dpi = QueryDpi(NULL);
    int k = WinScale();
    int x = S.winx, y = S.winy;
    RECT test = { x, y, x + LW * k, y + LH * k };
    if (x == INT_MIN || !MonitorFromRect(&test, MONITOR_DEFAULTTONULL)) DefaultPos(&x, &y);
    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW | (S.zmode == 1 ? WS_EX_TOPMOST : 0), wc.lpszClassName, L"海灘撿瓶子",
        WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, x, y, LW * k, LH * k, NULL, NULL, hi, NULL);
    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    int d2 = QueryDpi(g_hwnd);
    if (d2 != g_dpi) { g_dpi = d2; ApplyWindowSize(); }
    Layout();
    g_ghost = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
        gc.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, hi, NULL);
    SetLayeredWindowAttributes(g_ghost, RGB(255, 0, 255), 0, LWA_COLORKEY);
    g_pop = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
        pc.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, hi, NULL);

    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    ApplyZ();
    TrayAdd();
    AudioInit();
    g_lastSave = GetTickCount();
    SetTimer(g_hwnd, 1, 33, NULL);
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KbProc, hi, 0);
    ShowNextPopup();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    Gdiplus::GdiplusShutdown(gdipTok);
    CoUninitialize();
    ReleaseMutex(mtx);
    return 0;
}
