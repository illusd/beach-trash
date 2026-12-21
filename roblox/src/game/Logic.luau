--!nonstrict
-- 海灘撿瓶子：從 C++ core.h 移植（第 3 部分：挑戰模式、轉盤、按鈕、輸入、漂流、事件、每幀更新）
local G = require(script.Parent.State)
local floor, max, min, abs, sin, fmod = math.floor, math.max, math.min, math.abs, math.sin, math.fmod
local band, bor, bnot, lshift = bit32.band, bit32.bor, bit32.bnot, bit32.lshift
local idiv, lround, tr = G.idiv, G.lround, G.tr
local WF, rand = G.WF, G.rand

function G.LeaveRunToTitle()
	G.holding = false; G.holdSel = false
	if G.mode ~= G.GM_CASUAL then G.trash = G.casualBackup; G.crabs = {}; G.gulls = {} end
	G.mode = G.GM_CASUAL; G.scene = G.SC_TITLE; G.ov = G.OV_NONE; G.paused = false
end
function G.EndRun(lost)
	local S = G.S
	G.lost = lost
	G.newBest = false
	G.holding = false; G.holdSel = false
	if G.mode == G.GM_TA then
		if G.score > S.bestTA then S.bestTA = G.score; G.newBest = true end
		G.runReward = idiv(G.score, 3)
		G.QuestEvent(G.Q_TA, G.score)
		if G.newBest then S.rankOk = band(S.rankOk, bnot(1)) end
		G.RankChanged(1)
	elseif G.mode == G.GM_SORT then
		if G.score > S.bestSort then S.bestSort = G.score; G.newBest = true end
		G.runReward = idiv(G.score, 3)
		G.QuestEvent(G.Q_SORT, G.score)
		if G.newBest then S.rankOk = band(S.rankOk, bnot(4)) end
		G.RankChanged(1)
	else
		local sec = floor(G.runT / 1000)
		if sec > S.bestSurvSec then S.bestSurvSec = sec; G.newBest = true end
		if G.runPicked > S.bestSurvItems then S.bestSurvItems = G.runPicked end
		G.runReward = idiv(G.runPicked, 3) + idiv(sec, 5)
		G.QuestEvent(G.Q_SURV, sec)
		if G.newBest then S.rankOk = band(S.rankOk, bnot(2)) end
		G.RankChanged(1)
	end
	S.money = S.money + G.runReward; S.earned = S.earned + G.runReward
	G.QuestEvent(G.Q_EARN, G.runReward)
	G.scene = G.SC_RESULT; G.ov = G.OV_NONE
	G.P_Beep(lost and 2 or 0)
	G.CheckAch()
	G.SaveNow()
end
function G.SortThrow(bin)
	local S = G.S
	local t = G.held
	G.holding = false; G.holdSel = false
	local now = G.Now()
	local bx = 14 + bin * 58 + 25
	if G.CAT[t.type] == bin then
		G.combo = (now - G.lastPickT <= 2000) and G.combo + 1 or 1; G.lastPickT = now
		if G.combo > S.bestCombo then S.bestCombo = G.combo end
		if G.combo % 15 == 0 then G.feverUntil = now + 8000; S.fevers = S.fevers + 1; G.Toast("狂熱時間！8 秒內分數 x2", 2500); G.P_Beep(1) end
		local pts = lround((2 + idiv(G.combo, 5)) * G.FeverMult())
		G.score = G.score + pts; G.sortRight = G.sortRight + 1; G.runPicked = G.runPicked + 1
		G.Float(bx, 106, WF("+%d 正確", pts), 0x9fffb0, G.F_SMALL)
		G.Burst(bx, 112, 0xffffff, 8); G.P_Beep(3)
		S.found[t.type] = S.found[t.type] + 1; S.picked = S.picked + 1; S.globalPend = S.globalPend + 1; G.QuestEvent(G.Q_PICK, 1); G.AddXp(1)
	else
		G.score = max(0, G.score - 2); G.combo = 0; G.sortWrong = G.sortWrong + 1
		G.Float(bx, 106, "錯了！" .. G.TD[t.type].name .. "是" .. G.CAT_NAME[G.CAT[t.type]], 0xff7070, G.F_SMALL)
		G.P_Beep(2)
	end
	G.dirty = true
end
function G.PutBackHeld() if G.holding then G.InsertTrash(G.held); G.holding = false; G.holdSel = false end end
function G.StartCasual()
	if G.mode ~= G.GM_CASUAL then G.trash = G.casualBackup; G.mode = G.GM_CASUAL end
	G.scene = G.SC_PLAY; G.ov = G.OV_NONE
	while #G.trash < G.CASUAL_MIN_ON_ENTER and G.SpawnTrash() do end   -- 一進沙灘就有東西撿
	if not G.S.hasBag then G.Toast(G.BagKey() .. "拿垃圾袋，開始清沙灘！", 4000) end
end

G.WHEEL = {
	[0] = { label = "$10", money = 10, xp = 0, weight = 20, col = 0x3a7bd5 }, { label = "$20", money = 20, xp = 0, weight = 18, col = 0x2e9e4f },
	{ label = "$30", money = 30, xp = 0, weight = 14, col = 0xe08a1e }, { label = "$50", money = 50, xp = 0, weight = 10, col = 0x7a5cd6 },
	{ label = "$100", money = 100, xp = 0, weight = 5, col = 0xd64545 }, { label = "$15", money = 15, xp = 0, weight = 18, col = 0x1e9aa8 },
	{ label = "經驗+30", money = 0, xp = 30, weight = 12, col = 0x45526a }, { label = "$200", money = 200, xp = 0, weight = 3, col = 0xd4a017 },
}
function G.WheelReady() return G.S.wheelDay ~= G.DayNum(os.time()) end
local function cfmod(a, b) return fmod(a, b) end
function G.WheelSpin()
	if G.wheelSpinning or not G.WheelReady() then return end
	local tot = 0
	for i = 0, 7 do tot = tot + G.WHEEL[i].weight end
	local r = rand() % tot
	local i = 0
	while i < 8 do
		if r < G.WHEEL[i].weight then break end
		r = r - G.WHEEL[i].weight
		i = i + 1
	end
	G.wheelPrize = i
	local target = -(i * 45 + 22.5)
	G.wheelFrom = cfmod(G.wheelAngle, 360)
	local base = G.wheelFrom - 1440
	local d = cfmod(base - target, 360)
	if d < 0 then d = d + 360 end
	G.wheelTo = base - d   -- 至少轉 4 圈，停在獎項上
	G.wheelSpinning = true; G.wheelT0 = G.Now()
	G.S.wheelDay = G.DayNum(os.time()); G.SaveNow()
	G.P_Beep(3)
end
function G.WheelUpdate()
	if not G.wheelSpinning then return end
	local S = G.S
	local u = min(1, (G.Now() - G.wheelT0) / 3500)
	local e = 1 - (1 - u) * (1 - u) * (1 - u)
	G.wheelAngle = G.wheelFrom + (G.wheelTo - G.wheelFrom) * e
	if u >= 1 then
		G.wheelSpinning = false
		local p = G.WHEEL[G.wheelPrize]
		if p.money ~= 0 then S.money = S.money + p.money; S.earned = S.earned + p.money; G.QuestEvent(G.Q_EARN, p.money) end
		if p.xp ~= 0 then G.AddXp(p.xp) end
		G.P_Popup("轉盤獎勵：" .. p.label .. "！")
		G.P_Beep(0); G.SaveNow(); G.CheckAch()
	end
end
function G.FinishLoading()
	G.scene = G.S.autoCasual and G.SC_PLAY or G.SC_TITLE
	if G.scene == G.SC_PLAY then G.StartCasual() end
	G.DailyBonus()
	G.EnsureQuests()
	G.nextEvent = G.Now() + 30000 + rand() % 30000
	G.nextSpecial = G.Now() + 15000 + rand() % 20000
end

function G.OnButton(id)
	local S = G.S
	if G.RoomOnButton and G.RoomOnButton(id) then return end
	if id == G.B_SHOP then G.ov = G.OV_SHOP; if G.mode ~= G.GM_CASUAL and G.scene == G.SC_PLAY then G.paused = true end
	elseif id == G.B_STATS then G.ov = G.OV_STATS
	elseif id == G.B_HELP then G.ov = G.OV_HELP
	elseif id == G.B_CLOSE then
		if G.ov == G.OV_WHEEL and G.wheelSpinning then return end
		G.form = G.FORM_NONE
		if G.ov == G.OV_NICK then G.ov = G.OV_RANK; return end
		G.ov = G.OV_NONE; G.paused = false
	elseif id == G.B_FULL or id == G.B_FSROW then G.P_ToggleFullscreen()
	elseif id == G.B_MENU then G.ov = G.OV_SETTINGS; if G.mode ~= G.GM_CASUAL and G.scene == G.SC_PLAY then G.paused = true end
	elseif id == G.B_QUESTS then G.EnsureQuests(); G.ov = G.OV_QUESTS
	elseif id == G.B_BOOK then G.ov = G.OV_BOOK
	elseif id == G.B_SND then S.mute = not S.mute; G.dirty = true; G.P_Beep(3)
	elseif id == G.B_MUSIC then S.musicOff = not S.musicOff; G.dirty = true
	elseif id == G.B_THAUTO then S.themeAuto = not S.themeAuto; G.dirty = true; G.lastThemeCheck = 0
	elseif id == G.B_AUTOC then S.autoCasual = not S.autoCasual; G.dirty = true
	elseif id == G.B_TH0 or id == G.B_TH1 or id == G.B_TH2 then
		local t = id - G.B_TH0
		if G.P_IsDemo() and t > 0 then G.ov = G.OV_NONE; G.DemoLocked("夕陽和夜晚主題"); return end
		if band(S.themesOwned, lshift(1, t)) == 0 then
			if S.money < G.THEMES[t].price then G.P_Beep(2); return end
			S.money = S.money - G.THEMES[t].price; S.themesOwned = bor(S.themesOwned, lshift(1, t)); G.P_Beep(0)
		end
		S.theme = t
		if not G.customBg then G.GenBeach(t) end
		G.SaveNow()
	elseif id == G.B_MORE then G.ov = G.OV_NONE; G.P_ShowMenu()
	elseif id == G.B_EXIT then G.SaveNow(); G.P_Exit()
	elseif id == G.B_GETBAG then G.GetBag()
	elseif id == G.B_CLOSEAPP then G.SaveNow(); G.Game_SyncFlush(); G.P_Exit()
	elseif id == G.B_MINI then G.P_Minimize()
	elseif id == G.B_SYNC then
		if G.P_IsDemo() then G.ov = G.OV_NONE; G.DemoLocked("雲端同步"); return end
		G.ov = G.OV_SYNC; G.syncEntering = false; G.syncEntry = ""; G.form = G.FORM_NONE
	elseif id == G.B_ACC_OUT then G.Logout()
	elseif id == G.B_ACC_REDEEM then G.AccountRedeem()
	elseif id == G.B_FORM_OK then G.FormSubmit()
	elseif id == G.B_FORM_BACK then if G.form == G.FORM_CODE then G.ov = G.OV_SETTINGS end; G.form = G.FORM_NONE
	elseif id == G.B_CODE then G.ov = G.OV_SYNC; G.FormOpen(G.FORM_CODE)
	elseif id == G.B_NCUSTOM then G.FormOpen(G.FORM_NAME)
	elseif id == G.B_TAB2 then G.shopTab = 2
	elseif id == G.B_AUNTIE then G.AuntieHire()
	elseif id == G.B_SYNC_NEW then G.SyncCreate()
	elseif id == G.B_SYNC_ENTER then G.syncEntering = true; G.syncEntry = ""
	elseif id == G.B_SYNC_BACK then G.syncEntering = false
	elseif id == G.B_SYNC_OK then G.SyncLink()
	elseif id == G.B_SYNC_NOW then G.nextSync = 0; G.syncDirtyFlag = true; G.syncStatus = "同步中…"
	elseif id == G.B_SYNC_OFF then
		S.syncCode = ""; S.syncSeen = 0; G.SaveNow()
		G.Toast("已解除同步（雲端資料還在，可以再輸入同步碼連回來）", 3500)
	elseif id == G.B_KEYDEL then if #G.syncEntry > 0 then G.syncEntry = string.sub(G.syncEntry, 1, -2) end
	elseif id == G.B_HOME then if G.mode ~= G.GM_CASUAL and G.scene == G.SC_PLAY then G.ov = G.OV_PAUSE else G.LeaveRunToTitle() end
	elseif id == G.B_PAUSE then G.ov = G.OV_PAUSE
	elseif id == G.B_RESUME then G.ov = G.OV_NONE; G.paused = false
	elseif id == G.B_QUITRUN then G.LeaveRunToTitle()
	elseif id == G.B_M_CASUAL then G.StartCasual(); if G.DemoOver() then G.ov = G.OV_DEMOEND end
	elseif id == G.B_M_TA then G.StartRun(G.GM_TA); if G.DemoOver() then G.ov = G.OV_DEMOEND end
	elseif id == G.B_M_SURV then
		if G.P_IsDemo() then G.DemoLocked("生存模式"); return end
		G.StartRun(G.GM_SURV)
	elseif id == G.B_M_SORT then G.StartRun(G.GM_SORT); if G.DemoOver() then G.ov = G.OV_DEMOEND end
	elseif id == G.B_WHEEL then G.ov = G.OV_WHEEL
	elseif id == G.B_SPIN then G.WheelSpin()
	elseif id == G.B_RANK then G.ov = G.OV_RANK; G.RankFetch()
	elseif id >= G.B_RB0 and id <= G.B_RB2 then G.rankBoard = id - G.B_RB0; G.RankFetch()
	elseif id == G.B_NICK then G.Nick(); G.pickA = S.nickA; G.pickB = S.nickB; G.ov = G.OV_NICK
	elseif id >= G.B_NA0 and id <= G.B_NA7 then G.pickA = id - G.B_NA0; G.P_Beep(3)
	elseif id >= G.B_NB0 and id <= G.B_NB7 then G.pickB = id - G.B_NB0; G.P_Beep(3)
	elseif id == G.B_NRAND then G.pickA = rand() % 8; G.pickB = rand() % 8; G.P_Beep(3)
	elseif id == G.B_NOK then
		if G.pickA ~= S.nickA or G.pickB ~= S.nickB or S.nickName ~= "" then
			S.nickA = G.pickA; S.nickB = G.pickB; S.nickName = ""; G.SaveNow()
			local any = S.bestTA > 0 or S.bestSurvSec > 0 or S.bestSort > 0
			if any then G.RankChanged(2) else G.Toast("新名字：" .. G.Nick() .. "（打完一場就會上榜）", 3000) end
		end
		G.ov = G.OV_RANK; G.RankFetch()
	elseif id == G.B_TAB0 or id == G.B_TAB1 then G.shopTab = id - G.B_TAB0
	elseif id >= G.B_STAB0 and id <= G.B_STAB2 then G.statTab = id - G.B_STAB0
	elseif id == G.B_BTAB0 or id == G.B_BTAB1 then G.bookTab = id - G.B_BTAB0
	elseif id == G.B_FPREV then G.factPage = 0
	elseif id == G.B_FNEXT then G.factPage = 1
	elseif id >= G.B_SKIN0 and id <= G.B_SKIN4 then
		local k = id - G.B_SKIN0
		if G.P_IsDemo() and k > 0 then G.ov = G.OV_NONE; G.DemoLocked("袋子外觀"); return end
		if band(S.skinsOwned, lshift(1, k)) == 0 then
			if S.money < G.SKINS[k].price then G.P_Beep(2); return end
			S.money = S.money - G.SKINS[k].price; S.skinsOwned = bor(S.skinsOwned, lshift(1, k)); G.P_Beep(0)
		end
		S.bagSkin = k; G.bagSkin = k; G.SaveNow()
	elseif id == G.B_AGAIN then
		if G.P_IsDemo() and G.mode == G.GM_SURV then return end
		G.PutBackHeld(); G.StartRun(G.mode)
		if G.DemoOver() then G.ov = G.OV_DEMOEND end
	elseif id == G.B_DL then G.P_OpenUrl("/download")
	elseif id == G.B_TITLE then G.LeaveRunToTitle()
	elseif id >= G.B_BUY0 and id <= G.B_BUY5 then G.Buy(id - G.B_BUY0)
	elseif id >= G.B_KEY0 and id <= G.B_KEY9 then
		if #G.syncEntry < 8 then G.syncEntry = G.syncEntry .. tostring(id - G.B_KEY0) end
	end
end

-- ================================================================ 輸入
local function SpecialHit(p, now, lx, ly)
	local vis, px, py = G.SpecialPos(p, now)
	if not vis then return false end
	local cx = (p.kind == G.SPC_BARREL or p.kind == G.SPC_GIFT) and px + 4 or (p.kind == G.SPC_DOLPHIN and px + 6 or px)
	local cy = p.kind == G.SPC_DOLPHIN and py + 3 or py + (p.kind == G.SPC_STAR and 0 or 5)
	local rr = p.kind == G.SPC_STAR and 11 or (p.kind == G.SPC_DOLPHIN and 10 or 8)
	if abs(lx - cx) > rr or abs(ly - cy) > rr then return false end
	return true, cx, cy
end
local function AddPart(x, y, vx, vy, col, t0, life)
	table.insert(G.parts, { x = x, y = y, vx = vx, vy = vy, col = col, t0 = t0, life = life })
end
G.AddPart = AddPart

-- 回傳 1 = 點到空白背景
function G.Game_MouseDown(lx, ly)
	local S = G.S
	G.mx = lx; G.my = ly; G.downX = lx; G.downY = ly
	if G.scene == G.SC_LOADING then return 0 end
	local b = G.HitBtn(lx, ly)
	if b >= 0 then G.pressBtn = b; return 0 end
	if G.ov ~= G.OV_NONE then return 0 end
	if G.scene == G.SC_ROOM then G.RoomClick(lx, ly); return 0 end
	if G.scene ~= G.SC_PLAY then return 1 end
	local now = G.Now()
	if G.mode == G.GM_CASUAL and S.hasBag then
		if lx >= G.BAG_CX - 15 and lx < G.BAG_CX + 15 and ly >= G.bagTop - 2 and ly < G.BAG_BOTTOM + 2 then G.drag = G.DR_BAGPRESS; return 0 end
	end
	if G.paused then return 0 end
	if G.mode == G.GM_SORT then
		local bin = G.SortBinAt(lx, ly)
		if G.holdSel then
			if bin >= 0 then G.SortThrow(bin); return 0 end
			G.PutBackHeld()
		end
		if bin >= 0 then G.Toast("先點一個垃圾，再點桶子（或直接拖過去）"); return 0 end
		local i = G.HitTrash(lx, ly)
		if i >= 1 then
			G.held = table.remove(G.trash, i); G.holding = true; G.holdSel = false; G.heldX = lx; G.heldY = ly
		end
		return 0
	end
	if G.mode == G.GM_CASUAL then
		for i, p in ipairs(G.specials) do
			local hit, cx, cy = SpecialHit(p, now, lx, ly)
			if hit then
				local reward, msg = 0, ""
				if p.kind == G.SPC_BARREL then
					p.hits = p.hits + 1; G.P_Beep(3)
					for _ = 1, 4 do AddPart(cx, cy + 4, rand() % 30 - 15, -10 - rand() % 15, 0xc9a465, now, 400) end
					if p.hits < 8 then G.Float(cx, cy - 10, WF("拖！%d/8", p.hits), 0xffffff, G.F_SMALL); return 0 end
					reward = 40; S.barrels = S.barrels + 1; msg = "把油桶拖走了！"
				elseif p.kind == G.SPC_DOLPHIN then reward = 15; S.dolphins = S.dolphins + 1; msg = "海豚跟你打招呼！"
				elseif p.kind == G.SPC_STAR then reward = 20; S.stars = S.stars + 1; msg = "許了一個願望！"
				else reward = 10 + rand() % 21; S.gifts = S.gifts + 1; msg = "打開聖誕禮物！" end
				S.money = S.money + reward; S.earned = S.earned + reward; G.QuestEvent(G.Q_EARN, reward); G.QuestEvent(G.Q_EVENT, 1); G.AddXp(3)
				for k = 0, 11 do AddPart(cx, cy, rand() % 60 - 30, -25 - rand() % 30, (k % 2 == 1) and 0xffd23a or 0xffffff, now, 800) end
				G.Float(cx, cy - 10, msg .. WF(" +$%d", reward), 0xffe25a, G.F_HUD)
				G.P_Beep(0); table.remove(G.specials, i); G.CheckAch(); G.dirty = true
				return 0
			end
		end
	end
	local tre = G.treasure
	if G.mode == G.GM_CASUAL and tre.on and abs(lx - tre.x) < 8 and abs(ly - tre.y) < 8 then
		tre.hits = tre.hits + 1
		for _ = 1, 6 do AddPart(tre.x, tre.y, rand() % 40 - 20, -20 - rand() % 25, 0xc9a465, now, 500) end
		G.P_Beep(3)
		if tre.hits >= 5 then
			tre.on = false
			local r = 30 + rand() % 71
			S.money = S.money + r; S.earned = S.earned + r; S.chests = S.chests + 1; G.QuestEvent(G.Q_EVENT, 1)
			G.QuestEvent(G.Q_EARN, r)
			for _ = 1, 14 do AddPart(tre.x, tre.y - 4, rand() % 60 - 30, -30 - rand() % 30, 0xffd23a, now, 900) end
			G.Float(tre.x, tre.y - 10, WF("寶箱 +$%d", r), 0xffe25a, G.F_HUD)
			G.P_Popup(WF("挖到寶箱！+$%d", r)); G.P_Beep(0); G.CheckAch(); G.dirty = true
		else
			G.Float(tre.x, tre.y - 8, WF("挖！%d/5", tre.hits), 0xffffff, G.F_SMALL)
		end
		return 0
	end
	for i, g in ipairs(G.gulls) do
		if lx >= g.x - 2 and lx < g.x + 13 and ly >= g.y - 2 and ly < g.y + 8 then
			S.gulls = S.gulls + 1; G.QuestEvent(G.Q_GULL, 1)
			if G.mode == G.GM_CASUAL then
				S.money = S.money + 5; S.earned = S.earned + 5; G.QuestEvent(G.Q_EARN, 5); G.Float(g.x, g.y, "+$5 海鷗的禮物", 0xffe25a, G.F_HUD)
			else
				G.score = G.score + 8; G.Float(g.x, g.y, "+8", 0xffe25a, G.F_HUD)
			end
			for _ = 1, 6 do AddPart(g.x + 5, g.y + 4, rand() % 40 - 20, -20 - rand() % 20, 0xffd23a, now, 900) end
			table.remove(G.gulls, i); G.P_Beep(1); G.CheckAch(); G.dirty = true
			return 0
		end
	end
	for _, c in ipairs(G.crabs) do
		if not c.flee and lx >= c.x - 1 and lx < c.x + 12 and ly >= c.y - 1 and ly < c.y + 8 then
			c.flee = true
			if G.mode == G.GM_CASUAL then
				local p = min(S.money, 3); S.money = S.money - p; G.Toast(WF("螃蟹不是垃圾！放牠走吧（-$%d）", p))
			else
				G.score = max(0, G.score - 5); G.combo = 0; G.Float(c.x, c.y - 4, "-5 螃蟹不是垃圾", 0xff6060, G.F_SMALL)
			end
			G.P_Beep(2)
			return 0
		end
	end
	local i = G.HitTrash(lx, ly)
	if i >= 1 then G.PickAt(i); return 0 end
	return 1
end
function G.Game_MouseMove(lx, ly)
	G.mx = lx; G.my = ly; G.mouseIn = true
	if G.RoomMouseMove then G.RoomMouseMove(lx, ly) end
	if G.drag == G.DR_BAGPRESS and abs(lx - G.downX) + abs(ly - G.downY) > 3 then
		if G.S.bagCount == 0 then G.Toast("袋子是空的，先撿點垃圾吧"); G.drag = G.DR_NONE; return end
		G.drag = G.DR_BAG_GAME   -- Roblox 版跟全螢幕一樣，用遊戲裡的綠色回收桶
	end
	if G.drag == G.DR_BAG_GAME then G.dragX = lx; G.dragY = ly end
	if G.holding and not G.holdSel then G.heldX = lx; G.heldY = ly end
end
function G.OverGameBin(lx, ly) return lx >= G.BIN_X0 - 4 and lx < G.BIN_X1 + 4 and ly >= G.BIN_BOTTOM - 26 and ly < G.BIN_BOTTOM + 3 end
function G.Game_MouseUp(lx, ly)
	local S = G.S
	if G.pressBtn >= 0 then
		local id = G.pressBtn
		G.pressBtn = -1
		if G.HitBtn(lx, ly) == id then G.OnButton(id) end
		return
	end
	if G.holding and not G.holdSel then
		local bin = G.SortBinAt(lx, ly)
		if bin >= 0 then G.SortThrow(bin)
		elseif abs(lx - G.downX) + abs(ly - G.downY) < 4 then G.holdSel = true   -- 點一下：選起來，再點桶子
		else G.PutBackHeld() end
		return
	end
	if G.drag == G.DR_BAG_GAME then
		G.drag = G.DR_NONE
		if G.OverGameBin(lx, ly) then G.Discard() else G.Toast("把袋子拖到旁邊的綠色回收桶") end
	elseif G.drag == G.DR_BAGPRESS then
		G.drag = G.DR_NONE
		G.Toast(WF("袋子 %d/%d，價值 $%d。拖到綠色回收桶就能丟", S.bagCount, S.capacity, S.bagValue), 3000)
	end
end
function G.Game_CancelDrag()
	G.drag = G.DR_NONE; G.pressBtn = -1
	if G.holding and not G.holdSel then G.PutBackHeld() end
end
-- 8 = Backspace, 13 = Enter, 27 = Esc（Roblox 的 Esc 是系統選單，平台不會送）, 'P' = 暫停
function G.Game_Key(key)
	if G.ov == G.OV_DEMOEND then return end
	if G.form == G.FORM_NONE and G.RoomKey and G.RoomKey(key) then return end
	if G.form ~= G.FORM_NONE then
		if key == 27 then G.form = G.FORM_NONE end
		if key == 13 then G.FormSubmit() end
		return
	end
	if G.ov == G.OV_SYNC and G.S.acct == "" then   -- 輸入 8 位連結碼
		if key >= 48 and key <= 57 then
			if #G.syncEntry < 8 then G.syncEntry = G.syncEntry .. string.char(key) end
			return
		end
		if key == 8 then if #G.syncEntry > 0 then G.syncEntry = string.sub(G.syncEntry, 1, -2) end return end
		if key == 13 then G.AccountRedeem(); return end
	end
	if key == 27 then
		if G.ov == G.OV_WHEEL and G.wheelSpinning then return end
		if G.ov == G.OV_NICK then G.ov = G.OV_RANK; return end
		if G.ov ~= G.OV_NONE and G.ov ~= G.OV_PAUSE then G.ov = G.OV_NONE; return end
		if G.scene == G.SC_PLAY and G.mode ~= G.GM_CASUAL then G.ov = G.ov == G.OV_PAUSE and G.OV_NONE or G.OV_PAUSE; return end
		if G.scene == G.SC_PLAY or G.scene == G.SC_RESULT then G.LeaveRunToTitle() end
	end
	if key == 80 and G.scene == G.SC_PLAY and (G.ov == G.OV_NONE or G.ov == G.OV_PAUSE) then
		G.ov = G.ov == G.OV_PAUSE and G.OV_NONE or G.OV_PAUSE
	end
end

-- ================================================================ 漂流 / 主題
function G.LoseToSea(t)
	if G.MoreOn() then return end   -- 垃圾超多模式：流走不扣錢
	local S = G.S
	local w = G.SprW(G.TD[t.type].spr, t.lying)
	local cx = t.x + w / 2
	if G.mode == G.GM_CASUAL then
		local p = min(S.money, 1); S.money = S.money - p
		G.Float(cx, G.SEA_Y + 2, p ~= 0 and "-$1" or "流走了", 0xff6060, G.F_SMALL)
	else
		G.score = max(0, G.score - 1); G.Float(cx, G.SEA_Y + 2, "-1", 0xff6060, G.F_SMALL)
	end
	for k = 0, 7 do AddPart(cx, G.SEA_Y + 3, rand() % 30 - 15, -15 - rand() % 25, (k % 2 == 1) and 0xffffff or 0x7fd6ea, G.Now(), 500) end
	S.lost = S.lost + 1; G.noLossMs = 0; G.noLossSec = 0; G.dirty = true
	G.P_Beep(4)
	if G.Now() - G.lastLossToast > 6000 then G.lastLossToast = G.Now(); G.Toast("垃圾流進海裡了！每個扣 $1，快撿！", 2500) end
end
local function TrashKey(t) return t.y + G.SprH(G.TD[t.type].spr, t.lying) end
function G.DriftTrash(dt)
	local life = G.DriftMs()
	local add = dt * (G.Now() < G.stormUntil and 2 or 1)
	local keep, lostList = {}, {}
	for _, t in ipairs(G.trash) do
		t.age = t.age + add
		if t.age >= life then
			table.insert(lostList, t)
		else
			t.y = t.y0 - tr((t.y0 - G.SEA_Y) * t.age / life)
			table.insert(keep, t)
		end
	end
	-- 穩定排序（插入排序：清單本來就差不多排好）
	for i = 2, #keep do
		local v = keep[i]
		local k = TrashKey(v)
		local j = i - 1
		while j >= 1 and TrashKey(keep[j]) > k do keep[j + 1] = keep[j]; j = j - 1 end
		keep[j + 1] = v
	end
	G.trash = keep
	for _, t in ipairs(lostList) do G.LoseToSea(t) end
end
function G.AutoTheme()
	local S = G.S
	if not S.themeAuto or G.customBg then return end
	local lt = G.LocalTm(os.time())
	local h = lt.hour
	local d = (h >= 19 or h < 5) and 2 or (h >= 17 and 1 or 0)
	while d > 0 and band(S.themesOwned, lshift(1, d)) == 0 do d = d - 1 end
	if d ~= S.theme then S.theme = d; G.GenBeach(d); G.dirty = true end
end

-- ================================================================ 更新
function G.Game_Init(saveData)
	local S = G.S
	G.Deserialize(saveData)
	if not G.customBg then G.GenBeach(min(2, max(0, S.theme))) end
	if S.last <= 0 then for _ = 1, 8 do G.SpawnTrash(true) end end   -- 關掉遊戲時沙灘會暫停，不會偷扣錢
	local now = G.Now()
	G.t0 = now; G.loadT0 = now; G.lastFrame = now
	G.nextAuto = now + G.AutoInterval()
	if S.devId == 0 then
		S.devId = bit32.bxor(G.mul32(os.time(), 2654435761), (rand() * 256) % 4294967296, now % 4294967296)
		if S.devId == 0 then S.devId = 1 end
	end
	G.nextSync = now + 1500
	G.scene = G.SC_LOADING
end

local lastX = 0
local auntWasOn = false
function G.Game_Update()
	local S = G.S
	local now = G.Now()
	local dt = now - G.lastFrame
	G.lastFrame = now
	local fdt = min(dt, 100) / 1000
	G.SyncTick()
	G.GlobalTick()
	if G.scene ~= G.SC_LOADING then G.RankTick() end
	if G.RoomUpdate then G.RoomUpdate() end
	G.WheelUpdate()
	if lastX == 0 or now - lastX > 5000 then
		lastX = now ~= 0 and now or 1
		G.xmas = G.LocalTm(os.time()).month == 12
	end
	if G.scene == G.SC_LOADING then
		if now - G.loadT0 >= G.LOAD_MS then G.FinishLoading() end
		return
	end

	if now - G.lastThemeCheck > 30000 or G.lastThemeCheck == 0 then G.lastThemeCheck = now; G.AutoTheme() end
	G.musicTrack = ((G.scene == G.SC_PLAY or G.scene == G.SC_RESULT) and G.mode ~= G.GM_CASUAL) and 1 or (G.xmas and 3 or (G.themeIdx == 2 and 2 or 0))
	local frozen = false
	local auntOn = G.AuntieOn()
	if auntWasOn and not auntOn then G.aunt.on = false; G.P_Popup("打掃阿姨下班了！想再請她，到商店的「阿姨」") end
	auntWasOn = auntOn
	-- 有請阿姨的話，掛機（停在首頁、開著視窗）也會繼續
	local casualSim = G.mode == G.GM_CASUAL and ((G.scene == G.SC_PLAY and G.ov == G.OV_NONE and G.visible) or (auntOn and (G.scene == G.SC_PLAY or G.scene == G.SC_TITLE)))
	if casualSim then
		local d = min(dt, 1000)
		G.casualAcc = G.casualAcc + d
		local more = G.MoreOn()
		while true do   -- 沙灘垃圾少的時候沖得更快；超多模式每 0.001 秒一個
			local iv = more and G.MORE_SPAWN_MS or (#G.trash < G.CASUAL_FAST_BELOW and G.CASUAL_FAST_MS or G.CASUAL_SPAWN_MS)
			if G.casualAcc < iv then break end
			G.casualAcc = G.casualAcc - iv
			if not G.SpawnTrash() and more then G.casualAcc = 0; break end
		end
		-- 超多模式：螃蟹變多
		if more and G.scene == G.SC_PLAY and G.ov == G.OV_NONE and now >= G.nextCrabT and #G.crabs < 14 then
			table.insert(G.crabs, { x = 20 + rand() % 150, y = 90 + rand() % 40, dir = (rand() % 2 == 1) and 1 or -1, born = now, flee = false })
			G.nextCrabT = now + 2500 + rand() % 3500
		end
		if auntOn then G.AuntieUpdate(d / 1000) end
		G.DriftTrash(d)
		G.noLossMs = G.noLossMs + d
		if floor(G.noLossMs / 1000) ~= G.noLossSec then
			G.noLossSec = floor(G.noLossMs / 1000)
			if G.noLossSec > S.bestNoLoss then
				S.bestNoLoss = G.noLossSec
				if G.noLossSec == 180 then G.CheckAch() end
			end
			G.QuestEvent(G.Q_SAVE, G.noLossSec)
		end
	end
	if G.scene == G.SC_PLAY and G.mode == G.GM_CASUAL and G.ov == G.OV_NONE then
		-- 隨機事件
		if now >= G.nextEvent then
			local r = rand() % 100
			local crabW = max(8, 22 - S.upLuck * 3)
			if r < 24 then
				table.insert(G.gulls, { x = (rand() % 2 == 1) and -12 or G.LW, y = 14 + rand() % 16, dir = 0, born = now })
			elseif r < 24 + crabW then
				table.insert(G.crabs, { x = 20 + rand() % 150, y = 90 + rand() % 40, dir = (rand() % 2 == 1) and 1 or -1, born = now, flee = false })
			elseif r >= 78 and r < 89 and not G.turtle.on then
				local tu = G.turtle
				tu.on = true; tu.x = 20 + rand() % (G.CASUAL_MAX_X - 40); tu.y = G.LH - 12; tu.stuckMs = 0
				G.Toast("小海龜要回家了！幫牠把路上的垃圾撿掉", 3500); G.P_Beep(1)
			elseif r >= 89 and not G.treasure.on then
				local tre = G.treasure
				tre.on = true; tre.x = 20 + rand() % (G.CASUAL_MAX_X - 40); tre.y = 96 + rand() % 34; tre.hits = 0; tre.untilT = now + 40000
				G.Toast("沙灘上出現寶藏記號！點 5 下挖挖看", 3500); G.P_Beep(1)
			elseif r < 60 then
				G.tideUntil = now + 1800
				local n = 0
				for _ = 1, 6 do if G.SpawnTrash(true) then n = n + 1 end end
				G.Toast(n > 0 and WF("漲潮了！海浪沖上 %d 個垃圾", n) or "漲潮了！沙灘已經滿滿都是垃圾…")
			elseif r < 70 then
				G.goldenUntil = now + 20000; G.Toast("黃金時刻！20 秒內垃圾價值 x2", 3000); G.P_Beep(1)
			else
				G.stormUntil = now + 20000; G.Toast("暴風雨來了！垃圾漂得兩倍快", 3000); G.P_Beep(2)
			end
			for _, g in ipairs(G.gulls) do if g.dir == 0 then g.dir = g.x < 0 and 1 or -1 end end
			G.nextEvent = now + 35000 + rand() % 55000
		end
		-- 小海龜
		local tu = G.turtle
		if tu.on and casualSim then
			local stuck = false
			for _, t in ipairs(G.trash) do
				local w, h = G.SprW(G.TD[t.type].spr, t.lying), G.SprH(G.TD[t.type].spr, t.lying)
				if t.x < tu.x + 8 and t.x + w > tu.x - 1 and t.y < tu.y + 2 and t.y + h > tu.y - 5 then stuck = true; break end
			end
			if stuck then
				tu.stuckMs = tu.stuckMs + fdt * 1000
				if tu.stuckMs > 12000 then tu.on = false; G.Toast("小海龜被垃圾擋住，只好躲回沙堆裡了…", 3000); G.P_Beep(2) end
			else
				tu.stuckMs = 0   -- 路通了：重新計時，提示也消失
				tu.y = tu.y - 5 * fdt
				if tu.y <= G.SEA_Y + 2 then
					tu.on = false; S.turtles = S.turtles + 1; S.money = S.money + 25; S.earned = S.earned + 25
					G.QuestEvent(G.Q_TURTLE, 1); G.QuestEvent(G.Q_EVENT, 1); G.QuestEvent(G.Q_EARN, 25)
					for k = 0, 9 do AddPart(tu.x + 3, tu.y, rand() % 30 - 15, -15 - rand() % 25, (k % 2 == 1) and 0xffffff or 0x7fd6ea, now, 600) end
					G.P_Popup("小海龜平安回到海裡！+$25"); G.P_Beep(0); G.CheckAch(); G.dirty = true
				end
			end
		end
		if G.treasure.on and now > G.treasure.untilT then G.treasure.on = false; G.Toast("寶藏記號被海浪蓋掉了") end
		if now >= G.nextSpecial then
			local cand = {}
			if not G.HasSpecial(G.SPC_DOLPHIN) then table.insert(cand, G.SPC_DOLPHIN) end
			if not G.HasSpecial(G.SPC_BARREL) then table.insert(cand, G.SPC_BARREL) end
			if G.themeIdx == 2 and not G.HasSpecial(G.SPC_STAR) then table.insert(cand, G.SPC_STAR) end
			if G.xmas and not G.HasSpecial(G.SPC_GIFT) then table.insert(cand, G.SPC_GIFT); table.insert(cand, G.SPC_GIFT) end
			if #cand > 0 then
				local p = { kind = cand[rand() % #cand + 1], t0 = now, dir = (rand() % 2 == 1) and 1 or -1, x = 0, y = 0, untilT = 0, hits = 0 }
				if p.kind == G.SPC_DOLPHIN then
					p.x = p.dir > 0 and 20 + rand() % 60 or 120 + rand() % 60; p.untilT = now + 4700; G.Toast("海豚跳出水面了！快點牠")
				elseif p.kind == G.SPC_STAR then
					p.x = 120 + rand() % 120; p.y = 4 + rand() % 14; p.untilT = now + 3200; G.Toast("流星！快點它許願")
				elseif p.kind == G.SPC_BARREL then
					p.x = 20 + rand() % (G.CASUAL_MAX_X - 45); p.y = 92 + rand() % 34; p.untilT = now + 45000; G.Toast("油桶被沖上岸了！點 8 下把它拖走", 3000)
				else
					p.x = 20 + rand() % (G.CASUAL_MAX_X - 40); p.y = 94 + rand() % 34; p.untilT = now + 40000; G.Toast("海浪沖來一個聖誕禮物！點開看看", 3000)
				end
				table.insert(G.specials, p); G.P_Beep(1)
			end
			G.nextSpecial = now + 25000 + rand() % 30000
		end
		do
			local i = 1
			while i <= #G.specials do
				if now > G.specials[i].untilT then table.remove(G.specials, i) else i = i + 1 end
			end
		end
		-- 自動夾子
		if S.upAuto > 0 and now >= G.nextAuto then
			G.nextAuto = now + G.AutoInterval()
			if S.hasBag and S.bagCount < S.capacity and #G.trash > 0 then
				local i = rand() % #G.trash + 1
				local t = table.remove(G.trash, i)
				G.Float(t.x, t.y - 4, "自動夾子！", 0xa0e8ff)
				G.Collect(t, true)
			end
		end
	elseif G.scene == G.SC_PLAY then
		frozen = G.paused or G.ov ~= G.OV_NONE or not G.visible
		if not frozen then
			G.runT = G.runT + min(dt, 200)
			G.runSpawnAcc = G.runSpawnAcc + min(dt, 200)
			local iv = G.mode == G.GM_TA and 500 or (G.mode == G.GM_SORT and 900 or floor(max(320, 1600 - G.runT / 1000 * 13)))
			while G.runSpawnAcc >= iv do
				G.runSpawnAcc = G.runSpawnAcc - iv
				if G.mode == G.GM_SURV and #G.trash >= G.BEACH_MAX then break end
				if not (G.mode == G.GM_SORT and #G.trash >= 14) then G.SpawnTrash() end
			end
			if G.mode == G.GM_SORT then G.nextCrabT = G.runT + 99999; G.nextGullT = G.runT + 99999 end
			if G.runT >= G.nextCrabT then
				table.insert(G.crabs, { x = 20 + rand() % 200, y = 90 + rand() % 40, dir = (rand() % 2 == 1) and 1 or -1, born = now, flee = false })
				G.nextCrabT = G.runT + 7000 + rand() % 6000
			end
			if G.runT >= G.nextGullT then
				local l = rand() % 2 == 1
				table.insert(G.gulls, { x = l and -12 or G.LW, y = 14 + rand() % 16, dir = l and 1 or -1, born = now })
				G.nextGullT = G.runT + 9000 + rand() % 7000
			end
			if G.mode == G.GM_TA then G.DriftTrash(min(dt, 200)) end
			if (G.mode == G.GM_TA or G.mode == G.GM_SORT) and G.runT >= G.TA_MS then G.EndRun(false)
			elseif G.mode == G.GM_SURV and #G.trash >= G.BEACH_MAX then G.EndRun(true) end
		end
	end
	if not frozen then
		local i = 1
		while i <= #G.crabs do
			local c = G.crabs[i]
			local sp = c.flee and 45 or 8
			if not c.flee and now - c.born > 25000 then c.flee = true end
			if c.flee and c.dir == 0 then c.dir = 1 end
			c.x = c.x + c.dir * sp * fdt
			if not c.flee and (c.x < 4 or c.x > (G.mode == G.GM_CASUAL and G.CASUAL_MAX_X - 12 or G.LW - 16)) then c.dir = -c.dir end
			if c.x < -20 or c.x > G.LW + 20 then table.remove(G.crabs, i) else i = i + 1 end
		end
		i = 1
		while i <= #G.gulls do
			local g = G.gulls[i]
			g.x = g.x + g.dir * 32 * fdt
			if g.x < -20 or g.x > G.LW + 20 then table.remove(G.gulls, i) else i = i + 1 end
		end
	end
	do
		local i = 1
		while i <= #G.parts do
			local p = G.parts[i]
			if now - p.t0 > p.life then
				table.remove(G.parts, i)
			else
				p.x = p.x + p.vx * fdt; p.y = p.y + p.vy * fdt; p.vy = p.vy + 60 * fdt
				i = i + 1
			end
		end
		i = 1
		while i <= #G.floats do
			if now - G.floats[i].t0 > 1300 then table.remove(G.floats, i) else i = i + 1 end
		end
	end
end

return G
