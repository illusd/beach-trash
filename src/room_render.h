// 多人房間：畫面（被 core.h 引入，放在其他畫面函式後面）
static const u32 ROOM_COLS[8] = { 0xffd23a, 0x4fc3f7, 0xff7aa8, 0x7be08a, 0xc79bff, 0xffa14a, 0xffffff, 0x9be8e0 };
static u32 RoomCol(const std::string& id) { unsigned h = 0; for (char ch : id) h = h * 31 + (unsigned char)ch; return ROOM_COLS[h % 8]; }

// 大廳：開房、輸入房號、公開房間列表；房主在背景開著房間時可以回去或關掉
static void RenderRoomLobby(Canvas& c) {
    int x0 = 20, x1 = LW - 20, y0 = 6, y1 = LH - 6;
    OverlayFrame(c, x0, y0, x1, y1, L"多人房間");
    int y = y0 + 22;
    if (InRoom()) {
        int n = g_rHost ? g_rHost->Online() : (int)g_rCli.others.size() + 1;
        Txt((float)x0, (float)y, (float)x1, (float)y + 14, L"你的房間 " + FromUtf8(g_rCode) + L" 還開著", 0xffe25a, F_HUD);
        Txt((float)x0, (float)y + 14, (float)x1, (float)y + 26, WF(L"房裡現在 %d 人", n), 0xcfe8ff, F_SMALL);
        int bw = 70, bx = (x0 + x1) / 2 - bw - 4;
        UIButton(c, bx, y + 34, bx + bw, y + 50, L"回到房間", B_ROOM_RETURN, 0x2e9e4f, true, F_HUD);
        if (g_roomRole == RR_HOST) UIButton(c, bx + bw + 8, y + 34, bx + 2 * bw + 8, y + 50, L"關閉房間", B_ROOM_CLOSE, 0xb03a3a, true, F_HUD);
        else UIButton(c, bx + bw + 8, y + 34, bx + 2 * bw + 8, y + 50, L"離開房間", B_ROOM_LEAVE, 0xb03a3a, true, F_HUD);
        Txt((float)x0 + 8, (float)y + 58, (float)x1 - 8, (float)y + 92,
            g_roomRole == RR_HOST ? L"房間開在你這台裝置上，關掉遊戲房間就會關閉。\n關閉房間要大家投票，超過一半同意才會關。" : L"", 0xa9b8c8, F_SMALL);
        return;
    }
    if (g_rEntering) {   // 輸入 6 位數房號
        Txt((float)x0, (float)y, (float)x1, (float)y + 12, L"輸入朋友給你的 6 位數房號", 0xcfe8ff, F_SMALL);
        std::wstring shown;
        for (int i = 0; i < 6; i++) { shown += i < (int)g_rEntry.size() ? (wchar_t)g_rEntry[i] : L'_'; if (i < 5) shown += L' '; }
        FillR(c, (x0 + x1) / 2 - 40, y + 13, (x0 + x1) / 2 + 40, y + 28, 0x0b1220); Frame(c, (x0 + x1) / 2 - 41, y + 12, (x0 + x1) / 2 + 41, y + 29, 0xffd23a);
        Txt((float)x0, (float)y + 13, (float)x1, (float)y + 28, shown, 0xffe25a, F_BIG);
        int kw = 34, kh = 13, gap = 3, kx0 = (x0 + x1) / 2 - (kw * 3 + gap * 2) / 2, ky = y + 33;
        for (int k = 0; k < 9; k++) UIButton(c, kx0 + (k % 3) * (kw + gap), ky + (k / 3) * (kh + gap), kx0 + (k % 3) * (kw + gap) + kw, ky + (k / 3) * (kh + gap) + kh, std::wstring(1, (wchar_t)(L'1' + k)), B_RK0 + 1 + k, 0x3a7bd5, true, F_HUD);
        int ry = ky + 3 * (kh + gap);
        UIButton(c, kx0, ry, kx0 + kw, ry + kh, L"刪除", B_RKDEL, 0xb03a3a);
        UIButton(c, kx0 + kw + gap, ry, kx0 + 2 * kw + gap, ry + kh, L"0", B_RK0, 0x3a7bd5, true, F_HUD);
        UIButton(c, kx0 + 2 * (kw + gap), ry, kx0 + 3 * kw + 2 * gap, ry + kh, L"加入", B_RKGO, 0x2e9e4f, g_rEntry.size() == 6 && !g_rBusy);
        UIButton(c, x0 + 8, y1 - 18, x0 + 50, y1 - 5, L"返回", B_ROOM_BACK, 0x45526a);
        if (!g_rStatus.empty()) Txt((float)x0 + 52, (float)y1 - 18, (float)x1 - 8, (float)y1 - 5, g_rStatus, 0xffb0b0, F_SMALL);
        return;
    }
    int bw = 64, gap = 4, bx = (x0 + x1) / 2 - (bw * 3 + gap * 2) / 2;
    UIButton(c, bx, y, bx + bw, y + 15, L"開公開房間", B_ROOM_OPEN, 0x2e9e4f, !g_rBusy); bx += bw + gap;
    UIButton(c, bx, y, bx + bw, y + 15, L"開私人房間", B_ROOM_OPENPRIV, 0x7a5cd6, !g_rBusy); bx += bw + gap;
    UIButton(c, bx, y, bx + bw, y + 15, L"輸入房號", B_ROOM_CODE, 0x3a7bd5, !g_rBusy);
    y += 20;
    Txt((float)x0 + 8, (float)y, (float)x1 - 60, (float)y + 11, L"公開房間", 0xffe25a, F_SMALL, 1);
    UIButton(c, x1 - 58, y - 1, x1 - 8, y + 11, L"重新整理", B_ROOM_REFRESH, 0x45526a, !g_rBusy);
    y += 13;
    for (int i = 0; i < 4; i++) {
        int ry = y + i * 16;
        Panel(c, x0 + 8, ry, x1 - 8, ry + 14, 0.35f);
        if (i >= (int)g_rList.size()) continue;
        const RoomRow& r = g_rList[i];
        Txt((float)x0 + 12, (float)ry, (float)x1 - 100, (float)ry + 14, r.name, 0xffffff, F_SMALL, 1);
        Txt((float)x1 - 100, (float)ry, (float)x1 - 50, (float)ry + 14, WF(L"%d/%d 人", r.players, r.max), 0xcfe8ff, F_SMALL);
        UIButton(c, x1 - 46, ry + 1, x1 - 10, ry + 13, L"加入", B_RJ0 + i, 0x2e9e4f, !g_rBusy);
    }
    y += 4 * 16 + 2;
    Txt((float)x0 + 8, (float)y, (float)x1 - 8, (float)y + 12,
        !g_rStatus.empty() ? g_rStatus : std::wstring(L"最多 8 人一起撿，撿到的錢算自己的"), g_rStatus.empty() ? 0xa9b8c8 : 0xffe25a, F_SMALL);
}

// 房間裡的沙灘
static void RenderRoom(Canvas& c, float t, int frame) {
    DrawWorld(c, t, frame, true);
    std::vector<room::Trash> L;
    if (g_roomRole == RR_HOST && g_rHost) L = g_rHost->trash;
    else for (auto& kv : g_rCli.trash) L.push_back(kv.second);
    std::sort(L.begin(), L.end(), [](const room::Trash& a, const room::Trash& b) { return a.y + TD[a.type].spr.h < b.y + TD[b.type].spr.h; });
    int i = 0;
    for (auto& tr : L) {
        const Spr& s = TD[tr.type].spr;
        for (int x = 1; x <= s.w; x++) Blend(c, tr.x + x, tr.y + s.h, 0x6b4a1e, 0.35f);
        DrawSpr(c, s, tr.x, tr.y, false, (tr.id & 1) != 0);
        if (TD[tr.type].rare && ((frame / 4 + i * 3) % 9) == 0) PSet(c, tr.x + s.w / 2, tr.y - 1, 0xffffff);
        i++;
    }
    // 別人的游標＋名字
    auto drawCursor = [&](const std::string& id, const std::wstring& name, int cx, int cy) {
        u32 col = RoomCol(id);
        for (int k = 0; k < 5; k++) { PSet(c, cx, cy + k, col); if (k < 4) PSet(c, cx + k, cy + k, col); }
        PSet(c, cx + 1, cy + 2, col); PSet(c, cx + 1, cy + 3, col); PSet(c, cx + 2, cy + 3, col);
        int nw = TW(F_SMALL, name) + 2;
        if (cx + 4 + nw > LW - 2) Txt((float)cx - nw - 1, (float)cy + 3, (float)cx - 1, (float)cy + 11, name, col, F_SMALL, 1);
        else Txt((float)cx + 4, (float)cy + 3, (float)cx + 4 + nw, (float)cy + 11, name, col, F_SMALL, 1);
    };
    if (g_roomRole == RR_HOST && g_rHost) {
        for (auto& kv : g_rHost->players) if (kv.first != room::HOST_ID && kv.second.online) drawCursor(kv.first, FromUtf8(kv.second.name), kv.second.cx, kv.second.cy);
    } else {
        for (auto& kv : g_rCli.others) if (kv.first != g_rCli.me) drawCursor(kv.first, FromUtf8(kv.second.name), kv.second.cx, kv.second.cy);
    }
    DrawFX(c);

    // 上方：錢、房號、人數、離開/關閉
    Panel(c, 0, 0, LW, 14, 0.55f);
    DrawSpr(c, SP_COIN, 3, 3);
    std::wstring m = WF(L"$ %d", S.money); int mw = TW(F_HUD, m);
    Txt(13, 0, 13 + mw + 2, 14, m, 0xffe25a, F_HUD, 1);
    int n = g_rHost ? g_rHost->Online() : (int)g_rCli.others.size() + 1;
    std::wstring info = L"房號 " + FromUtf8(g_rCode) + WF(L"　%d 人", n);
    Txt((float)mw + 20, 0, (float)mw + 120, 14, info, 0xcfe8ff, F_SMALL, 1);
    if (g_roomRole == RR_HOST) {
        UIButton(c, LW - 98, 1, LW - 50, 13, L"回主畫面", B_ROOM_LEAVE, 0x45526a);
        UIButton(c, LW - 48, 1, LW - 2, 13, L"關閉房間", B_ROOM_CLOSE, 0xb03a3a, !(g_rHost && g_rHost->voting));
    } else UIButton(c, LW - 48, 1, LW - 2, 13, L"離開", B_ROOM_LEAVE, 0xb03a3a);

    // 整房一起撿的進度
    int tp = g_rHost ? g_rHost->teamPicked : g_rCli.teamPicked, tg = g_rHost ? room::TEAM_GOAL : g_rCli.teamGoal;
    int bw = 90, bx = (LW - bw) / 2, by = 17;
    Panel(c, bx - 4, by - 1, bx + bw + 4, by + 17, 0.5f);
    Txt((float)bx, (float)by, (float)bx + bw, (float)by + 9, WF(L"大家一起撿 %d / %d", tp, tg), tp >= tg ? 0x9fffb0 : 0xffffff, F_SMALL);
    FillR(c, bx, by + 11, bx + bw, by + 14, 0x0b1220);
    FillR(c, bx, by + 11, bx + std::min(bw, bw * tp / std::max(1, tg)), by + 14, 0x2e9e4f);
    BottomMsg(c, WF(L"我這次撿了 %d 個，賺了 $%d", g_rSessPicked, g_rSessEarned), 0xffe25a, LW / 2);

    // 投票
    bool voting = g_rHost ? g_rHost->voting : g_rCli.voting;
    if (voting) {
        int y = 0, no = 0, tot = 0;
        if (g_rHost) { tot = g_rHost->Online(); for (auto& kv : g_rHost->players) if (kv.second.online) { if (kv.second.vote == 1) y++; else if (kv.second.vote == 0) no++; } }
        else { y = g_rCli.voteYes; no = g_rCli.voteNo; tot = g_rCli.voteTotal; }
        int px0 = 58, px1 = LW - 58, py0 = 44, py1 = 100;
        WoodPanel(c, px0, py0, px1, py1);
        Txt((float)px0, (float)py0 + 4, (float)px1, (float)py0 + 18, L"房主想關閉房間", 0xffe25a, F_HUD);
        Txt((float)px0, (float)py0 + 18, (float)px1, (float)py0 + 30, WF(L"同意 %d　不同意 %d　（共 %d 人，要超過一半）", y, no, tot), 0xffffff, F_SMALL);
        if (!g_rIVoted) {
            UIButton(c, px0 + 12, py0 + 34, px0 + 62, py0 + 50, L"同意關閉", B_ROOM_YES, 0xb03a3a);
            UIButton(c, px1 - 62, py0 + 34, px1 - 12, py0 + 50, L"繼續玩", B_ROOM_NO, 0x2e9e4f);
        } else Txt((float)px0, (float)py0 + 34, (float)px1, (float)py0 + 50, L"已投票，等其他人…", 0xa9b8c8, F_SMALL);
    }
}
