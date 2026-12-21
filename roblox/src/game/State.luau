--!nonstrict
-- 海灘撿瓶子：從 C++ core.h 移植（第 2 部分：遊戲狀態、存檔、成就、任務、同步、排行榜、商店、撿垃圾）
local G = require(script.Parent.Base)
local floor, max, min, sin, cos = math.floor, math.max, math.min, math.sin, math.cos
local band, bor, bxor, lshift, rshift = bit32.band, bit32.bor, bit32.bxor, bit32.lshift, bit32.rshift
local tr, idiv, lround = G.tr, G.idiv, G.lround
local WF = G.WF

-- 32 位元無號整數乘法（Luau 的數字是 double，直接乘會失去精度）
local function mul32(a, b)
	a = a % 4294967296; b = b % 4294967296
	local alo, ahi = a % 65536, floor(a / 65536)
	return (alo * b + ((ahi * b) % 65536) * 65536) % 4294967296
end
G.mul32 = mul32
local function u32(x) return x % 4294967296 end
G.u32 = u32

-- C 的 rand()
local rng = Random.new()
function G.rand() return rng:NextInteger(0, 2147483646) end
local rand = G.rand

-- ================================================================ 存檔資料
function G.NewSave()
	return {
		money = 0, capacity = G.BASE_CAP, bagCount = 0, bagValue = 0, hasBag = false,
		level = 1, xp = 0,
		upAuto = 0, upValue = 0, upLuck = 0, upSweep = 0,
		picked = 0, discards = 0, earned = 0, msgBottles = 0, bestCombo = 0, gulls = 0,
		bestTA = 0, bestSurvSec = 0, bestSurvItems = 0,
		ach = 0, lastDaily = 0, streak = 0,
		sizeLevel = 0, zmode = 0, winx = -2147483648, winy = -2147483648, autoCasual = false, mute = false,
		last = 0,
		found = { [0] = 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		qDay = 0, qType = { [0] = 0, 1, 2 }, qProg = { [0] = 0, 0, 0 }, qDone = 0,
		theme = 0, themesOwned = 1,
		upNet = 0, lost = 0, bestNoLoss = 0, musicOff = false, themeAuto = false,
		syncCode = "", devId = 0, syncSeen = 0,
		rankOk = 0, rankKey = 0, rankIdLast = 0, rankOld = 0,
		dolphins = 0, stars = 0, barrels = 0, gifts = 0, globalPend = 0, facts = 0,
		more = 0, moreN = 0, wheelDay = 0, turtles = 0, chests = 0, bestSort = 0, fevers = 0, nickA = -1, nickB = -1, bagSkin = 0, skinsOwned = 1,
		acct = "", nickName = "", auntieUntil = 0,   -- 帳號名稱、自己取的名字、打掃阿姨做到幾點（秒）
	}
end
G.S = G.NewSave()

-- 場景、模式、視窗、拖曳
G.SC_LOADING, G.SC_TITLE, G.SC_PLAY, G.SC_RESULT, G.SC_ROOM = 0, 1, 2, 3, 4
G.GM_CASUAL, G.GM_TA, G.GM_SURV, G.GM_SORT = 0, 1, 2, 3
G.OV_NONE, G.OV_SHOP, G.OV_STATS, G.OV_HELP, G.OV_PAUSE, G.OV_QUESTS, G.OV_BOOK, G.OV_SETTINGS, G.OV_SYNC, G.OV_DEMOEND, G.OV_WHEEL, G.OV_RANK, G.OV_NICK, G.OV_ROOM =
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13
G.DR_NONE, G.DR_BAGPRESS, G.DR_BAG_DESK, G.DR_BAG_GAME = 0, 1, 2, 3
function G.DriftMs() return G.DRIFT_BASE_MS + 20000 * G.S.upNet end

-- 按鈕 id（跟 C++ 的 enum 順序一樣）
do
	local names = {
		"B_SHOP", "B_FULL", "B_MENU", "B_HOME", "B_PAUSE", "B_M_CASUAL", "B_M_TA", "B_M_SURV", "B_STATS", "B_HELP", "B_CLOSE",
		"B_BUY0", "B_BUY1", "B_BUY2", "B_BUY3", "B_BUY4", "B_BUY5", "B_RESUME", "B_QUITRUN", "B_AGAIN", "B_TITLE",
		"B_QUESTS", "B_BOOK", "B_SND", "B_MUSIC", "B_THAUTO", "B_AUTOC", "B_TH0", "B_TH1", "B_TH2", "B_MORE", "B_EXIT", "B_GETBAG", "B_FSROW", "B_CLOSEAPP", "B_MINI", "B_SYNC", "B_SYNC_NEW", "B_SYNC_ENTER", "B_SYNC_NOW", "B_SYNC_OFF", "B_SYNC_OK", "B_SYNC_BACK",
		"B_M_SORT", "B_WHEEL", "B_SPIN", "B_RANK", "B_RB0", "B_RB1", "B_RB2", "B_NICK", "B_TAB0", "B_TAB1", "B_STAB0", "B_STAB1", "B_STAB2", "B_BTAB0", "B_BTAB1", "B_FPREV", "B_FNEXT",
		"B_SKIN0", "B_SKIN1", "B_SKIN2", "B_SKIN3", "B_SKIN4",
		"B_NA0", "B_NA1", "B_NA2", "B_NA3", "B_NA4", "B_NA5", "B_NA6", "B_NA7", "B_NB0", "B_NB1", "B_NB2", "B_NB3", "B_NB4", "B_NB5", "B_NB6", "B_NB7", "B_NRAND", "B_NOK",
		"B_DL", "B_KEY0", "B_KEY1", "B_KEY2", "B_KEY3", "B_KEY4", "B_KEY5", "B_KEY6", "B_KEY7", "B_KEY8", "B_KEY9", "B_KEYDEL",
		"B_ACC_LOGIN", "B_ACC_REG", "B_ACC_OUT", "B_ACC_PIN", "B_ACC_REDEEM", "B_FORM_OK", "B_FORM_BACK", "B_FORM_TAB", "B_FORM_SHIFT", "B_FORM_DEL", "B_FORM_F0", "B_FORM_F1",
		"B_NCUSTOM", "B_TAB2", "B_AUNTIE",
		"B_CODE", "B_ROOM", "B_ROOM_OPEN", "B_ROOM_OPENPRIV", "B_ROOM_CODE", "B_ROOM_BACK", "B_ROOM_REFRESH", "B_ROOM_RETURN", "B_ROOM_CLOSE", "B_ROOM_LEAVE", "B_ROOM_YES", "B_ROOM_NO", "B_RKDEL", "B_RKGO",
	}
	for i, n in ipairs(names) do G[n] = i end
	G.B_CH0 = 400
	G.B_RK0, G.B_RJ0 = 300, 320
end

G.scene = G.SC_LOADING
G.mode = G.GM_CASUAL
G.ov = G.OV_NONE
G.drag = G.DR_NONE
G.dragX, G.dragY, G.downX, G.downY = 0, 0, 0, 0
G.visible = true

G.trash, G.casualBackup = {}, {}
G.crabs, G.gulls, G.floats, G.parts, G.flies = {}, {}, {}, {}, {}
G.t0, G.loadT0, G.casualAcc, G.lastFrame = 0, 0, 0, 0
G.nextEvent, G.goldenUntil, G.tideUntil, G.nextAuto, G.bagShakeT = 0, 0, 0, 0, 0
G.toast, G.toastUntil = "", 0
G.combo, G.lastPickT = 0, 0
G.dirty = false
G.runT, G.runSpawnAcc, G.nextCrabT, G.nextGullT = 0, 0, 0, 0
G.score, G.runPicked, G.runReward = 0, 0, 0
G.paused, G.newBest, G.lost = false, false, false
G.bagTop = 110
G.noLossMs, G.stormUntil, G.lastThemeCheck, G.lastLossToast, G.noLossSec = 0, 0, 0, 0, 0
G.musicTrack = 0
G.DEMO_MS = 10 * 60 * 1000
G.demoPlayMs = 0
function G.DemoOver() return G.P_IsDemo() and G.demoPlayMs >= G.DEMO_MS end
G.feverUntil = 0
G.turtle = { on = false, x = 0, y = 0, stuckMs = 0 }
G.treasure = { on = false, x = 0, y = 0, hits = 0, untilT = 0 }
G.SPC_DOLPHIN, G.SPC_STAR, G.SPC_BARREL, G.SPC_GIFT = 0, 1, 2, 3
G.specials, G.nextSpecial = {}, 0

-- 回傳 visible, x, y
function G.SpecialPos(p, now)
	local e = now - p.t0
	if p.kind == G.SPC_DOLPHIN then
		local u = math.fmod(e, 1600) / 1600
		local x = p.x + p.dir * e / 1000 * 16
		local y = 58 - sin(3.14159 * u) * 15
		return u > 0.12 and u < 0.88, x, y
	end
	if p.kind == G.SPC_STAR then return true, p.x - e * 0.05, p.y + e * 0.02 end
	return true, p.x, p.y
end
function G.HasSpecial(k) for _, p in ipairs(G.specials) do if p.kind == k then return true end end return false end

G.wheelSpinning, G.wheelT0, G.wheelFrom, G.wheelTo, G.wheelAngle, G.wheelPrize = false, 0, 0, 0, 0, -1
G.pickA, G.pickB = 0, 0
G.shopTab, G.statTab, G.rankBoard, G.bookTab, G.factPage = 0, 0, 0, 0, 0
G.holding, G.holdSel, G.held, G.heldX, G.heldY = false, false, nil, 0, 0
G.sortRight, G.sortWrong = 0, 0
G.CAT = { [0] = 0, 1, 1, 0, 2, 0, 0, 3, 3, 3, 3, 1 }   -- 0 塑膠 1 玻璃 2 金屬 3 一般
G.CAT_NAME = { [0] = "塑膠", "玻璃", "金屬", "一般" }
G.CAT_COL = { [0] = 0x3a7bd5, 0x2e9e4f, 0x7d8a96, 0xe08a1e }
function G.SortBinAt(x, y)
	if y < 110 or y >= 142 then return -1 end
	for i = 0, 3 do local bx = 14 + i * 58; if x >= bx and x < bx + 50 then return i end end
	return -1
end
function G.FeverMult() return G.Now() < G.feverUntil and 2 or 1 end

function G.Toast(s, ms) G.toast = s; G.toastUntil = G.Now() + (ms or 2300) end
function G.DemoLocked(what) G.Toast(what .. "是完整版功能，到官網下載就能玩", 3000); G.P_Beep(2) end
function G.Float(x, y, s, col, font) table.insert(G.floats, { x = x, y = y, s = s, col = col, t0 = G.Now(), font = font or G.F_SMALL }) end
function G.Burst(x, y, col, n)
	for _ = 1, n do
		local a = (rand() % 628) / 100
		local sp = 12 + rand() % 30
		table.insert(G.parts, { x = x, y = y, vx = cos(a) * sp, vy = sin(a) * sp - 15, col = col, t0 = G.Now(), life = 350 + rand() % 300 })
	end
end

-- ================================================================ 垃圾
-- trash = { type, x, y, lying, flip, y0, age }
local function TrashKey(t) return t.y + G.SprH(G.TD[t.type].spr, t.lying) end
function G.InsertTrash(t)
	local k = TrashKey(t)
	local list = G.trash
	local lo, hi = 1, #list + 1          -- upper_bound：插在同樣深度的後面
	while lo < hi do
		local mid = floor((lo + hi) / 2)
		if k < TrashKey(list[mid]) then hi = mid else lo = mid + 1 end
	end
	table.insert(list, lo, t)
end
function G.PickType()
	local w, tot = {}, 0
	for i = 0, G.NT - 1 do w[i] = G.TD[i].weight + (G.TD[i].rare and G.S.upLuck or 0); tot = tot + w[i] end
	local r = rand() % tot
	for i = 0, G.NT - 1 do
		if r < w[i] then return i end
		r = r - w[i]
	end
	return 0
end
-- 垃圾超多模式只在悠閒沙灘（各種挑戰還是 50 個）
function G.MoreOn() return G.S.more ~= 0 and (G.mode == G.GM_CASUAL or G.scene ~= G.SC_PLAY) end
function G.BeachMax() return G.MoreOn() and G.MORE_MAX or G.BEACH_MAX end
function G.SpawnTrash(shore)
	if #G.trash >= G.BeachMax() then return false end
	local t = { type = G.PickType() }
	t.lying = G.TD[t.type].rot and (rand() % 100) < 60
	t.flip = (rand() % 2) == 1
	local w, h = G.SprW(G.TD[t.type].spr, t.lying), G.SprH(G.TD[t.type].spr, t.lying)
	local maxX = (G.mode == G.GM_CASUAL or G.scene ~= G.SC_PLAY) and G.CASUAL_MAX_X or G.LW - 4
	t.x = 3 + rand() % max(1, maxX - w - 3)
	local ymin, ymax = 96, G.LH - 4 - h
	if G.scene == G.SC_PLAY and G.mode == G.GM_SURV then ymin = 68 end
	if G.scene == G.SC_PLAY and G.mode == G.GM_SORT then ymin = 68; ymax = 104 - h end
	t.y0 = ymin + rand() % max(1, ymax - ymin + 1)
	t.age = shore and floor(G.DriftMs() * (0.35 + (rand() % 30) / 100)) or 0
	t.y = t.y0 - tr((t.y0 - G.SEA_Y) * t.age / G.DriftMs())
	G.InsertTrash(t)
	G.dirty = true
	return true
end

-- ================================================================ 存檔（格式跟 C++ 一模一樣，才能跨平台同步）
local SAVE_KEYS = {
	{ "money", "money" }, { "capacity", "capacity" }, { "hasBag", "hasBag" }, { "bagCount", "bagCount" }, { "bagValue", "bagValue" },
	{ "level", "level" }, { "xp", "xp" }, { "upAuto", "upAuto" }, { "upValue", "upValue" }, { "upLuck", "upLuck" }, { "upSweep", "upSweep" },
	{ "picked", "picked" }, { "discards", "discards" }, { "earned", "earned" }, { "msgBottles", "msgBottles" },
	{ "bestCombo", "bestCombo" }, { "gulls", "gulls" }, { "bestTA", "bestTA" }, { "bestSurvSec", "bestSurvSec" },
	{ "bestSurvItems", "bestSurvItems" }, { "ach", "ach" }, { "lastDaily", "lastDaily" }, { "streak", "streak" },
	{ "size", "sizeLevel" }, { "zmode", "zmode" }, { "x", "winx" }, { "y", "winy" }, { "autoCasual", "autoCasual" }, { "mute", "mute" }, { "last", "last" },
	{ "qDay", "qDay" }, { "qDone", "qDone" }, { "theme", "theme" }, { "themesOwned", "themesOwned" }, { "upNet", "upNet" }, { "lost", "lost" },
	{ "bestNoLoss", "bestNoLoss" }, { "musicOff", "musicOff" }, { "themeAuto", "themeAuto" }, { "devId", "devId" }, { "syncSeen", "syncSeen" },
	{ "rankOk", "rankOk" }, { "rankKey", "rankKey" }, { "rankIdLast", "rankIdLast" }, { "rankOld", "rankOld" },
	{ "dolphins", "dolphins" }, { "stars", "stars" }, { "barrels", "barrels" }, { "gifts", "gifts" }, { "globalPend", "globalPend" }, { "facts", "facts" },
	{ "wheelDay", "wheelDay" }, { "turtles", "turtles" }, { "chests", "chests" }, { "bestSort", "bestSort" }, { "fevers", "fevers" }, { "more", "more" }, { "moreN", "moreN" },
	{ "nickA", "nickA" }, { "nickB", "nickB" }, { "bagSkin", "bagSkin" }, { "skinsOwned", "skinsOwned" },
}
local KEY_AUNTIE = { "auntie", "auntieUntil" }
local BOOL_FIELDS = { hasBag = true, autoCasual = true, mute = true, musicOff = true, themeAuto = true }

function G.Serialize()
	local S = G.S
	S.last = os.time()
	local out = {}
	for _, kv in ipairs(SAVE_KEYS) do
		local v = S[kv[2]]
		if type(v) == "boolean" then v = v and 1 or 0 end
		table.insert(out, kv[1] .. "=" .. string.format("%d", tr(v)) .. "\n")
	end
	table.insert(out, "sync=" .. S.syncCode .. "\n")
	table.insert(out, "acct=" .. S.acct .. "\n")
	table.insert(out, "nick=" .. S.nickName .. "\n")
	table.insert(out, string.format("auntie=%d\n", tr(S.auntieUntil)))
	for i = 0, 2 do table.insert(out, string.format("q%d=%d,%d\n", i, S.qType[i], S.qProg[i])) end
	local f = {}
	for i = 0, G.NT - 1 do table.insert(f, S.found[i] .. ",") end
	table.insert(out, "found=" .. table.concat(f) .. "\n")
	local L = ((G.scene == G.SC_PLAY and G.mode ~= G.GM_CASUAL) or G.scene == G.SC_RESULT) and G.casualBackup or G.trash
	local ts = {}
	for i, t in ipairs(L) do
		if i > G.BEACH_MAX then break end   -- 超多模式只存 50 個（存檔和同步才不會太大）
		table.insert(ts, string.format("%d,%d,%d,%d,%d,%d,%d;", t.type, t.x, t.y, t.lying and 1 or 0, t.flip and 1 or 0, t.y0, t.age))
	end
	table.insert(out, "trash=" .. table.concat(ts) .. "\n")
	return table.concat(out)
end

G.syncDirtyFlag = false
function G.SaveNow() G.P_SaveFile(G.Serialize()); G.dirty = false; G.syncDirtyFlag = true end

local KEY_FIELD = {}
for _, kv in ipairs(SAVE_KEYS) do KEY_FIELD[kv[1]] = kv[2] end
KEY_FIELD.auntie = "auntieUntil"

function G.Deserialize(data)
	if data == nil or data == "" then return false end
	local S = G.S
	for line in string.gmatch(data, "[^\n]+") do
		local eq = string.find(line, "=", 1, true)
		if eq then
			local k = string.sub(line, 1, eq - 1)
			local v = string.sub(line, eq + 1)
			local n = tonumber(string.match(v, "^%s*(-?%d+)")) or 0
			if k == "found" then
				local i = 0
				for num in string.gmatch(v, "(-?%d+),") do if i < G.NT then S.found[i] = tonumber(num); i = i + 1 end end
			elseif #k == 2 and string.sub(k, 1, 1) == "q" and string.match(string.sub(k, 2, 2), "[0-2]") then
				local i = tonumber(string.sub(k, 2, 2))
				local a, b = string.match(v, "^(-?%d+),(-?%d+)")
				if a then S.qType[i] = tonumber(a); S.qProg[i] = tonumber(b) end
			elseif k == "acct" then
				S.acct = string.sub(string.gsub(string.lower(v), "[^a-z0-9_]", ""), 1, 16)
			elseif k == "nick" then
				S.nickName = (#v <= 40) and v or ""
			elseif k == "sync" then
				local c = string.gsub(v, "%D", "")
				S.syncCode = (#c == 12) and c or ""
			elseif k == "trash" then
				for item in string.gmatch(v, "([^;]*);") do
					local nums = {}
					for num in string.gmatch(item, "-?%d+") do table.insert(nums, tonumber(num)) end
					local t = nums[1]
					if #nums >= 5 and t >= 0 and t < G.NT and #G.trash < G.BEACH_MAX then
						local tt = { type = t, x = nums[2], y = nums[3], lying = nums[4] ~= 0, flip = nums[5] ~= 0 }
						if #nums >= 7 then tt.y0 = nums[6]; tt.age = nums[7]
						else tt.y0 = max(nums[3], 96); tt.age = 0; tt.y = tt.y0 end
						G.InsertTrash(tt)
					end
				end
			else
				local field = KEY_FIELD[k]
				if field then
					if BOOL_FIELDS[field] then S[field] = n ~= 0 else S[field] = n end
				end
			end
		end
	end
	S.capacity = max(G.BASE_CAP, S.capacity); S.level = max(1, S.level)
	S.sizeLevel = min(3, max(0, S.sizeLevel)); S.zmode = min(2, max(0, S.zmode))
	S.bagCount = min(max(0, S.bagCount), S.capacity)
	S.themesOwned = bor(S.themesOwned, 1); S.theme = min(2, max(0, S.theme))
	if band(S.themesOwned, lshift(1, S.theme)) == 0 then S.theme = 0 end
	for i = 0, 2 do S.qType[i] = min(11, max(0, S.qType[i])) end
	S.facts = band(S.facts, lshift(1, 20) - 1); S.globalPend = max(0, min(100000, S.globalPend))
	S.skinsOwned = bor(S.skinsOwned, 1); S.bagSkin = min(4, max(0, S.bagSkin))
	if band(S.skinsOwned, lshift(1, S.bagSkin)) == 0 then S.bagSkin = 0 end
	G.bagSkin = S.bagSkin
	return true
end

-- ================================================================ 成就 / 等級 / 每日
G.ACH = {
	{ "第一步", "撿起第一個垃圾", 10 }, { "淨灘新手", "累計撿 100 個", 50 }, { "淨灘達人", "累計撿 1000 個", 300 },
	{ "第一袋", "丟掉第一袋垃圾", 20 }, { "回收常客", "丟掉 20 袋", 150 }, { "小富翁", "累計賺 $500", 50 },
	{ "大富翁", "累計賺 $5000", 500 }, { "連擊高手", "連擊達到 20", 80 }, { "手速驚人", "限時挑戰 80 分", 100 },
	{ "海灘守護者", "生存模式撐過 90 秒", 100 }, { "尋寶家", "找到 5 個漂流瓶", 100 }, { "海鷗之友", "收到 10 次海鷗禮物", 80 },
	{ "圖鑑大師", "12 種垃圾全部撿過", 200 }, { "滴水不漏", "休閒模式連續 3 分鐘沒垃圾流進海", 150 },
	{ "海龜守護者", "救 5 隻小海龜", 100 }, { "尋寶高手", "挖到 5 個寶箱", 100 }, { "分類達人", "分類挑戰 40 分", 100 },
	{ "狂熱！", "觸發 10 次狂熱時間", 80 }, { "海豚之友", "點到 5 隻跳出水面的海豚", 80 }, { "許願星", "夜晚點到 3 顆流星", 80 },
	{ "大力士", "拖走 3 個油桶", 100 }, { "聖誕快樂", "打開 10 個聖誕禮物", 100 }, { "海洋博士", "集滿 20 則海洋知識", 200 },
}
G.NACH = #G.ACH
function G.BookCount() local n = 0; for i = 0, G.NT - 1 do if G.S.found[i] > 0 then n = n + 1 end end return n end
function G.FactCount() local n = 0; for i = 0, 19 do n = n + band(rshift(G.S.facts, i), 1) end return n end
function G.CheckAch()
	local S = G.S
	local cond = { S.picked >= 1, S.picked >= 100, S.picked >= 1000, S.discards >= 1, S.discards >= 20,
		S.earned >= 500, S.earned >= 5000, S.bestCombo >= 20, S.bestTA >= 80, S.bestSurvSec >= 90, S.msgBottles >= 5, S.gulls >= 10, G.BookCount() == G.NT, S.bestNoLoss >= 180,
		S.turtles >= 5, S.chests >= 5, S.bestSort >= 40, S.fevers >= 10,
		S.dolphins >= 5, S.stars >= 3, S.barrels >= 3, S.gifts >= 10, G.FactCount() >= 20 }
	for i = 0, G.NACH - 1 do
		if cond[i + 1] and band(S.ach, lshift(1, i)) == 0 then
			S.ach = bor(S.ach, lshift(1, i))
			local a = G.ACH[i + 1]
			S.money = S.money + a[3]; S.earned = S.earned + a[3]
			G.P_Popup("★ 成就解鎖：" .. a[1] .. WF("　+$%d", a[3]))
			G.dirty = true
		end
	end
end
function G.XpNeed(lv) return 10 + 8 * lv end
function G.TitleFor(lv)
	if lv >= 21 then return "海灘守護神" end
	if lv >= 16 then return "海灘英雄" end
	if lv >= 12 then return "海洋守護者" end
	if lv >= 8 then return "海岸巡守員" end
	if lv >= 5 then return "淨灘達人" end
	if lv >= 3 then return "沙灘小幫手" end
	return "新手淨灘員"
end
function G.AddXp(n)
	local S = G.S
	S.xp = S.xp + n
	while S.xp >= G.XpNeed(S.level) do
		S.xp = S.xp - G.XpNeed(S.level); S.level = S.level + 1
		local r = S.level * 10
		S.money = S.money + r; S.earned = S.earned + r
		local nt = G.TitleFor(S.level) ~= G.TitleFor(S.level - 1)
		G.P_Popup(WF("升級！Lv.%d　獎勵 $%d", S.level, r) .. (nt and ("　新稱號：" .. G.TitleFor(S.level)) or ""))
		G.P_Beep(1)
	end
end
function G.LocalTm(t) return os.date("*t", t) end
function G.DayNum(t) local lt = os.date("*t", t); return lt.year * 10000 + lt.month * 100 + lt.day end
function G.DailyBonus()
	local S = G.S
	local now = os.time()
	local today, yest = G.DayNum(now), G.DayNum(now - 86400)
	if S.lastDaily == today then return end
	S.streak = (S.lastDaily == yest) and S.streak + 1 or 1
	S.lastDaily = today
	local r = 20 + 10 * min(S.streak, 7)
	S.money = S.money + r; S.earned = S.earned + r
	G.P_Popup(WF("每日登入獎勵（連續第 %d 天）+$%d", S.streak, r))
	G.dirty = true
end

-- ================================================================ 每日任務（抽法跟 C++ 一樣，同一天各平台抽到一樣的任務）
G.Q_PICK, G.Q_BAG, G.Q_COMBO, G.Q_TA, G.Q_SURV, G.Q_GULL, G.Q_RARE, G.Q_EARN, G.Q_SAVE, G.Q_SORT, G.Q_TURTLE, G.Q_EVENT, G.NQ = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12
G.QD = {
	[0] = { fmt = "撿 %d 個垃圾", target = 60, reward = 50, best = false }, { fmt = "丟掉 %d 袋垃圾", target = 2, reward = 60, best = false },
	{ fmt = "連擊達到 %d", target = 12, reward = 50, best = true }, { fmt = "限時挑戰拿到 %d 分", target = 40, reward = 70, best = true },
	{ fmt = "生存模式撐過 %d 秒", target = 45, reward = 70, best = true }, { fmt = "點到 %d 隻海鷗", target = 1, reward = 40, best = false },
	{ fmt = "撿到 %d 個稀有垃圾", target = 1, reward = 60, best = false }, { fmt = "賺到 $%d", target = 150, reward = 50, best = false },
	{ fmt = "連續 %d 秒沒垃圾流進海", target = 90, reward = 60, best = true },
	{ fmt = "分類挑戰拿到 %d 分", target = 30, reward = 70, best = true }, { fmt = "救 %d 隻小海龜", target = 1, reward = 60, best = false },
	{ fmt = "參加 %d 次沙灘活動（海豚、油桶等）", target = 2, reward = 60, best = false },
}
function G.QText(q) return WF(G.QD[q].fmt, G.QD[q].target) end
function G.EnsureQuests()
	local S = G.S
	local d = G.DayNum(os.time())
	if S.qDay == d then return end
	S.qDay = d; S.qDone = 0
	local seed = mul32(d, 2654435761)
	local used, n = {}, 0
	while n < 3 do
		seed = u32(mul32(seed, 1103515245) + 12345)
		local q = floor(seed / 65536) % G.NQ
		if not used[q] then
			used[q] = true; S.qType[n] = q; S.qProg[n] = 0; n = n + 1
		end
	end
	G.dirty = true
end
function G.QuestEvent(qtype, amount)
	local S = G.S
	G.EnsureQuests()
	for i = 0, 2 do
		if S.qType[i] == qtype and band(S.qDone, lshift(1, i)) == 0 then
			local q = G.QD[qtype]
			S.qProg[i] = q.best and max(S.qProg[i], amount) or S.qProg[i] + amount
			if S.qProg[i] >= q.target then
				S.qProg[i] = q.target; S.qDone = bor(S.qDone, lshift(1, i))
				S.money = S.money + q.reward; S.earned = S.earned + q.reward
				G.P_Popup("每日任務完成：" .. G.QText(qtype) .. WF("　+$%d", q.reward))
				G.P_Beep(1)
			end
			G.dirty = true
		end
	end
end
function G.BagKey() return G.P_IsMobile() and "點右下角「拿袋子」" or "按 Alt+T+C" end

-- ================================================================ 雲端同步（同步碼 12 位數字）
G.REQ_PULL, G.REQ_PUSH, G.REQ_CREATE, G.REQ_LINK, G.REQ_FLUSH, G.REQ_RANKGET, G.REQ_RANKPUT = 1, 2, 3, 4, 5, 20, 21
G.syncBusy, G.syncDirty, G.applying = false, false, false
G.nextSync, G.syncOkAt = 0, 0
G.syncStatus = ""
G.syncEntry, G.pendingCode = "", ""
G.syncEntering = false
function G.CodeW(c)
	local o = {}
	for i = 1, #c do
		if i > 1 and (i - 1) % 4 == 0 then table.insert(o, " ") end
		table.insert(o, string.sub(c, i, i))
	end
	return table.concat(o)
end
function G.SyncPayload() return string.format("%d\n%d\n", os.time(), G.S.devId) .. G.Serialize() end
function G.SendPush(blocking)
	if G.S.syncCode == "" then return end
	G.syncBusy = not blocking
	G.P_Http(blocking and G.REQ_FLUSH or G.REQ_PUSH, "PUT", "/api/sync?code=" .. G.S.syncCode, G.SyncPayload(), blocking)
end
function G.Game_SyncFlush()
	if G.syncDirtyFlag then G.syncDirtyFlag = false; G.syncDirty = true end
	if G.S.syncCode ~= "" and G.syncDirty then G.SendPush(true) end
end
local function copySave(s)
	local c = {}
	for k, v in pairs(s) do
		if type(v) == "table" then local t = {}; for a, b in pairs(v) do t[a] = b end; c[k] = t else c[k] = v end
	end
	return c
end
-- 把雲端的存檔套用到本機，但保留這台裝置自己的設定
function G.ApplyRemote(data)
	local keep = copySave(G.S)
	local keepTrash = G.trash
	G.S = G.NewSave()
	G.trash = {}
	G.applying = true
	local ok = G.Deserialize(data)
	G.applying = false
	if not ok then G.S = keep; G.trash = keepTrash; return end
	local S = G.S
	S.winx = keep.winx; S.winy = keep.winy; S.sizeLevel = keep.sizeLevel; S.zmode = keep.zmode
	S.mute = keep.mute; S.musicOff = keep.musicOff; S.autoCasual = keep.autoCasual
	S.syncCode = keep.syncCode; S.devId = keep.devId; S.syncSeen = keep.syncSeen; S.acct = keep.acct
	S.rankIdLast = keep.rankIdLast; S.rankOld = keep.rankOld
	if G.scene == G.SC_PLAY and G.mode ~= G.GM_CASUAL then G.casualBackup = G.trash; G.trash = keepTrash end
	if not G.customBg then G.GenBeach(S.theme) end
	G.P_SaveFile(G.Serialize())
	G.dirty = false; G.syncDirty = false
end
-- 回傳 ok, upd, dev, data
function G.ParseRemote(body)
	local a = string.find(body, "\n", 1, true)
	if not a then return false end
	local b = string.find(body, "\n", a + 1, true)
	if not b then return false end
	local upd = tonumber(string.match(string.sub(body, 1, a - 1), "-?%d+")) or 0
	local dev = tonumber(string.match(string.sub(body, a + 1, b - 1), "%d+")) or 0
	return true, upd, dev, string.sub(body, b + 1)
end

G.NICK_A = { [0] = "勇敢的", "快樂的", "閃亮的", "認真的", "酷酷的", "可愛的", "厲害的", "愛海的" }
G.NICK_B = { [0] = "海龜", "螃蟹", "海鷗", "海豚", "寄居蟹", "小魚", "海星", "鯨魚" }
function G.RankId()
	local S = G.S
	if S.syncCode == "" then return S.devId end
	local h = 2166136261
	for i = 1, #S.syncCode do
		h = bxor(h, string.byte(S.syncCode, i))
		h = mul32(h, 16777619)
	end
	return h ~= 0 and h or 1
end
function G.Nick()
	local S = G.S
	if S.nickA < 0 or S.nickA > 7 or S.nickB < 0 or S.nickB > 7 then S.nickA = S.devId % 8; S.nickB = floor(S.devId / 8) % 8 end
	if S.nickName ~= "" then return S.nickName .. WF("#%d", G.RankId() % 1000) end
	return G.NICK_A[S.nickA] .. G.NICK_B[S.nickB] .. WF("#%d", G.RankId() % 1000)
end

G.rankRows, G.rankStatus, G.myRank, G.myRankScore = {}, "", 0, 0
G.RANK_KEY = { [0] = "ta", "surv", "sort" }
function G.RankFetch()
	G.rankRows = {}; G.rankStatus = "載入中…"; G.myRank = 0
	G.P_Http(G.REQ_RANKGET, "GET", string.format("/api/rank?board=%s&dev=%d", G.RANK_KEY[G.rankBoard], G.RankId()), "", false)
end
function G.RankBest(b) local S = G.S; return b == 0 and S.bestTA or (b == 1 and S.bestSurvSec or S.bestSort) end
function G.RankKeyNow()
	local h = 2166136261
	local n = G.S.nickName
	for i = 1, #n do h = bxor(h, string.byte(n, i)); h = mul32(h, 16777619) end
	return u32(mul32(G.RankId(), 131) + (G.S.nickA * 8 + G.S.nickB) + 1 + mul32(h, 7))
end
G.rankInflight, G.rankSentKey, G.rankNextTry = { [0] = false, false, false }, { [0] = 0, 0, 0 }, 0
G.rankNotify, G.rankNotifyKind = false, 0
function G.RankTick()
	local S = G.S
	local now = G.Now()
	if now < G.rankNextTry then return end
	G.rankNextTry = now + 2000
	G.Nick()
	local id = G.RankId()
	if S.rankIdLast ~= id then
		local prev = S.rankIdLast ~= 0 and S.rankIdLast or S.devId
		if prev ~= id then S.rankOld = prev end
		S.rankIdLast = id; S.rankOk = 0; G.dirty = true
	end
	local key = G.RankKeyNow()
	if S.rankKey ~= key then S.rankKey = key; S.rankOk = 0; G.dirty = true end
	for b = 0, 2 do
		local best = G.RankBest(b)
		local skip = best <= 0 or G.rankInflight[b] or (band(rshift(S.rankOk, b), 1) ~= 0 and S.rankOld == 0)
		if not skip then
			local body = string.format("%d\n", id) .. G.Nick() .. "\n" .. tostring(best)
			if S.rankOld ~= 0 then body = body .. "\n" .. string.format("%d", S.rankOld) end
			G.rankInflight[b] = true; G.rankSentKey[b] = key
			G.P_Http(G.REQ_RANKPUT + b, "POST", "/api/rank?board=" .. G.RANK_KEY[b], body, false)
		end
	end
end
function G.RankChanged(kind) G.rankNotify = true; G.rankNotifyKind = kind; G.rankNextTry = 0 end
function G.RankDone(req, status, body)
	local S = G.S
	if req >= G.REQ_RANKPUT and req < G.REQ_RANKPUT + 3 then
		local b = req - G.REQ_RANKPUT
		G.rankInflight[b] = false
		if status == 200 then
			if G.rankSentKey[b] == S.rankKey then S.rankOk = bor(S.rankOk, lshift(1, b)); S.rankOld = 0; G.dirty = true end
			local r = tonumber(string.match(body, "^%s*(%d+)")) or 0
			if G.rankNotify then
				G.rankNotify = false
				if G.rankNotifyKind == 2 then G.Toast("名字已更新：" .. G.Nick(), 3000)
				elseif r > 0 then G.Toast("成績已上傳：" .. (b == 0 and "限時榜" or (b == 1 and "生存榜" or "分類榜")) .. WF("第 %d 名", r), 3000) end
			end
			if G.ov == G.OV_RANK and b == G.rankBoard then G.RankFetch() end
		else
			G.rankNextTry = G.Now() + 60000
			if G.rankNotify then
				G.rankNotify = false
				G.Toast(status <= 0 and "排行榜連不上，1 分鐘後自動重試" or WF("排行榜上傳失敗（%d），1 分鐘後自動重試", status), 3500)
			end
		end
		return
	end
	if status ~= 200 then G.rankStatus = status <= 0 and "連不上伺服器" or WF("載入失敗（%d）", status); return end
	G.rankRows = {}; G.rankStatus = ""
	for line in string.gmatch(body, "[^\n]+") do
		local parts = string.split(line, "\t")
		if #parts >= 3 then
			if string.sub(line, 1, 2) == "me" then
				G.myRank = tonumber(parts[2]) or 0; G.myRankScore = tonumber(parts[3]) or 0
			else
				table.insert(G.rankRows, { rank = tonumber(parts[1]) or 0, name = parts[2], score = tonumber(parts[3]) or 0, me = parts[4] == "1" })
			end
		end
	end
	if #G.rankRows == 0 then G.rankStatus = "還沒有人上榜，快去拿第一名！" end
end

G.REQ_GLOBGET, G.REQ_GLOBPUT = 30, 31
G.globalTotal, G.globalSending, G.nextGlobal = -1, 0, 0
function G.GlobalTick()
	local now = G.Now()
	if now < G.nextGlobal or G.globalSending ~= 0 then return end
	G.nextGlobal = now + 60000
	if G.S.globalPend > 0 then
		G.globalSending = min(500, G.S.globalPend)
		G.P_Http(G.REQ_GLOBPUT, "POST", "/api/global", tostring(G.globalSending), false)
	else
		G.P_Http(G.REQ_GLOBGET, "GET", "/api/global", "", false)
	end
end
function G.GlobalDone(req, status, body)
	if status == 200 then
		local v = tonumber(string.match(body, "^%s*(%d+)"))
		if v and v >= 0 then G.globalTotal = v end
		if req == G.REQ_GLOBPUT then G.S.globalPend = max(0, G.S.globalPend - G.globalSending) end
	end
	G.globalSending = 0
end
function G.Commas(v)
	local d = string.format("%d", v)
	local n = #d
	local o = {}
	for i = 1, n do
		if i > 1 and (n - i + 1) % 3 == 0 then table.insert(o, ",") end
		table.insert(o, string.sub(d, i, i))
	end
	return table.concat(o)
end
function G.NextGoal(v)
	local p = 1000
	while true do
		for _, m in ipairs({ 1, 2, 5 }) do if p * m > v then return p * m end end
		p = p * 10
	end
end

function G.Game_HttpDone(req, status, body)
	local S = G.S
	if req >= G.REQ_GLOBGET then G.GlobalDone(req, status, body); return end
	if req >= G.REQ_RANKGET then G.RankDone(req, status, body); return end
	if req >= G.REQ_ACC_REG and req <= G.REQ_CODE then G.AccountDone(req, status, body); return end
	G.syncBusy = false
	local now = G.Now()
	if status <= 0 then
		G.syncStatus = "連不上伺服器，稍後會再試"; G.nextSync = now + 60000; G.linkAcct = false
		if req == G.REQ_LINK or req == G.REQ_CREATE then G.Toast("連不上伺服器，請檢查網路") end
		return
	end
	if status == 503 then G.syncStatus = "伺服器還沒設定好同步功能"; G.nextSync = now + 300000; return end
	if req == G.REQ_PULL then
		if status == 200 then
			local ok, upd, dev, data = G.ParseRemote(body)
			if ok then
				if dev ~= S.devId and upd > S.syncSeen then
					S.syncSeen = upd; G.ApplyRemote(data)
					G.Toast("已同步另一台裝置的進度", 3000)
					G.syncOkAt = now; G.syncStatus = "已同步"; G.nextSync = now + 30000
					return
				end
				G.S.syncSeen = max(G.S.syncSeen, upd)
			end
		end
		if status == 200 or status == 404 then
			if G.syncDirty or status == 404 then G.SendPush(false); return end
			G.syncOkAt = now; G.syncStatus = "已同步"
		else G.syncStatus = WF("同步失敗（%d）", status) end
		G.nextSync = now + 30000
	elseif req == G.REQ_PUSH or req == G.REQ_FLUSH then
		if status == 200 then
			G.S.syncSeen = tonumber(string.match(body, "^%s*(%d+)")) or G.S.syncSeen
			G.syncDirty = false; G.syncOkAt = now; G.syncStatus = "已同步"; G.P_SaveFile(G.Serialize())
		else G.syncStatus = WF("上傳失敗（%d）", status) end
		G.nextSync = now + 30000
	elseif req == G.REQ_CREATE then
		if status == 200 then
			G.S.syncCode = G.pendingCode; G.S.syncSeen = tonumber(string.match(body, "^%s*(%d+)")) or 0
			G.syncDirty = false; G.syncOkAt = now; G.syncStatus = "已同步"
			G.SaveNow(); G.Toast("同步碼建立好了！在另一台裝置輸入它", 3500); G.P_Beep(0)
		elseif status == 409 then G.Toast("同步碼重複了，請再按一次")
		else G.Toast(WF("建立失敗（%d）", status)) end
	elseif req == G.REQ_LINK then
		local ok, upd, dev, data = false, 0, 0, ""
		if status == 200 then ok, upd, dev, data = G.ParseRemote(body) end
		if ok then
			G.S.syncCode = G.pendingCode; G.S.syncSeen = upd
			G.ApplyRemote(data)
			G.S.syncCode = G.pendingCode; G.S.syncSeen = upd
			if G.linkAcct then G.S.acct = G.pendingAcct end
			G.P_SaveFile(G.Serialize())
			G.syncEntering = false; G.syncEntry = ""; G.syncOkAt = now; G.syncStatus = "已同步"; G.nextSync = now + 30000
			G.Toast(G.linkAcct and ("登入成功！已載入帳號 " .. G.S.acct .. " 的進度") or "連結成功！已載入雲端上的進度", 3500); G.P_Beep(1)
			G.linkAcct = false
		elseif status == 404 and G.linkAcct then
			G.S.syncCode = G.pendingCode; G.S.syncSeen = 0; G.S.acct = G.pendingAcct; G.linkAcct = false
			G.SaveNow(); G.syncDirty = true; G.SendPush(false)
			G.Toast("登入成功！帳號 " .. G.S.acct .. " 改用這裡的進度", 3500); G.P_Beep(1)
		elseif status == 404 then G.Toast("找不到這個同步碼，請再確認"); G.P_Beep(2)
		else G.Toast(WF("連結失敗（%d）", status)); G.linkAcct = false end
	end
end
function G.SyncTick()
	if G.syncDirtyFlag then G.syncDirtyFlag = false; G.syncDirty = true end
	if G.S.syncCode == "" or G.syncBusy or G.applying then return end
	local now = G.Now()
	if now < G.nextSync then return end
	G.syncBusy = true
	G.nextSync = now + 30000
	G.P_Http(G.REQ_PULL, "GET", "/api/sync?code=" .. G.S.syncCode, "", false)
end
function G.SyncCreate()
	if G.syncBusy then return end
	local r = bxor(bxor(os.time() % 4294967296, mul32(G.S.devId, 2654435761)), G.Now() % 4294967296)
	local c = {}
	for _ = 1, 12 do
		r = u32(mul32(r, 1103515245) + 12345 + rand())
		table.insert(c, tostring(floor(r / 65536) % 10))
	end
	if c[1] == "0" then c[1] = "7" end
	G.pendingCode = table.concat(c); G.syncBusy = true
	G.P_Http(G.REQ_CREATE, "PUT", "/api/sync?create=1&code=" .. G.pendingCode, G.SyncPayload(), false)
end
function G.SyncLink()
	if #G.syncEntry ~= 12 then G.Toast("同步碼是 12 位數字"); return end
	if G.syncBusy then return end
	G.pendingCode = G.syncEntry; G.syncBusy = true
	G.P_Http(G.REQ_LINK, "GET", "/api/sync?code=" .. G.syncEntry, "", false)
end

-- ================================================================ 帳號（Roblox 版用電腦／手機／網頁版給的 8 位連結碼登入）
G.REQ_ACC_REG, G.REQ_ACC_LOGIN, G.REQ_ACC_PIN, G.REQ_ACC_REDEEM, G.REQ_CODE = 6, 7, 8, 9, 10
G.FORM_NONE, G.FORM_LOGIN, G.FORM_REG, G.FORM_NAME, G.FORM_CODE = 0, 1, 2, 3, 4
G.form = G.FORM_NONE
G.fv = { [0] = "", "" }
G.pendingAcct, G.linkAcct = "", false
local BAD = { "fuck", "shit", "bitch", "dick", "cunt", "nigg", "porn", "sex", "幹你", "操你", "靠北", "靠杯", "雞掰", "機掰", "屌", "白癡", "白痴", "智障", "去死", "婊", "屄", "他媽", "你媽", "垃圾人" }
function G.BadName(n)
	local l = string.lower(n)
	for _, w in ipairs(BAD) do if string.find(l, w, 1, true) then return true end end
	return false
end
-- 名字只能有中文、英文、數字、底線，最多 8 個字
function G.CleanName(n)
	local out, cnt = {}, 0
	for _, c in utf8.codes(n) do
		local ok = (c >= 48 and c <= 57) or (c >= 65 and c <= 90) or (c >= 97 and c <= 122) or c == 95 or (c >= 0x4E00 and c <= 0x9FFF)
		if ok and cnt < 8 then table.insert(out, utf8.char(c)); cnt = cnt + 1 end
	end
	return table.concat(out)
end
function G.FormOpen(f)
	G.form = f; G.fv[0] = ""; G.fv[1] = ""
	if f == G.FORM_NAME then G.fv[0] = G.S.nickName end
end
function G.NameDone(n)   -- 名字確定（Roblox 版先經過 Roblox 的文字過濾）
	local S = G.S
	S.nickName = n; G.form = G.FORM_NONE; G.SaveNow()
	if S.bestTA > 0 or S.bestSurvSec > 0 or S.bestSort > 0 then G.RankChanged(2)
	else G.Toast("新名字：" .. G.Nick() .. "（打完一場就會上榜）", 3000) end
	G.ov = G.OV_RANK; G.RankFetch()
end
-- 兌換碼：英文大寫、數字、- _，最多 20 個字
function G.CleanCode(n)
	return string.sub(string.gsub(string.upper(n), "[^A-Z0-9_%-]", ""), 1, 20)
end
function G.RedeemWho() return G.S.syncCode == "" and ("d" .. tostring(G.RankId())) or ("a" .. G.S.syncCode) end
function G.FormSubmit()
	if G.form == G.FORM_CODE then
		if G.syncBusy then return end
		local code = G.CleanCode(G.fv[0])
		if #code < 3 then G.Toast("請輸入兌換碼"); G.P_Beep(2); return end
		if code == "MORE" or code == "LESS" then   -- 垃圾超多模式開關（不用連網）
			local on = code == "MORE"
			if on == (G.S.more ~= 0) then
				G.Toast(on and "已經是垃圾超多模式了（輸入 LESS 恢復）" or "現在就是一般模式"); G.form = G.FORM_NONE; G.ov = G.OV_NONE; return
			end
			G.S.more = on and 1 or 0
			if not on then   -- 恢復一般：沙灘留 50 個
				while #G.trash > G.BEACH_MAX do table.remove(G.trash) end
				while #G.casualBackup > G.BEACH_MAX do table.remove(G.casualBackup) end
			end
			G.form = G.FORM_NONE; G.ov = G.OV_NONE; G.SaveNow(); G.P_Beep(1)
			G.P_Popup(on and "垃圾超多模式開啟！沙灘最多 10000 個、每 0.001 秒沖上一個、螃蟹變多；每 10 件垃圾 2 元，流走不扣錢。輸入 LESS 恢復"
				or "已恢復一般模式：沙灘最多 50 個、垃圾原本的價錢")
			return
		end
		G.syncBusy = true
		G.P_Http(G.REQ_CODE, "POST", "/api/redeem", code .. "\n" .. G.RedeemWho(), false)
		return
	end
	if G.form ~= G.FORM_NAME then return end
	local n = G.CleanName(G.fv[0])
	if n ~= "" and G.BadName(n) then G.Toast("這個名字不能用，換一個吧"); G.P_Beep(2); return end
	if n == "" then G.NameDone(""); return end
	if G.P_FilterName then
		G.syncBusy = true
		G.P_FilterName(n, function(ok)
			G.syncBusy = false
			if ok then G.NameDone(n) else G.Toast("這個名字不能用，換一個吧"); G.P_Beep(2) end
		end)
	else
		G.NameDone(n)
	end
end
function G.Logout()
	if G.syncDirty or G.syncDirtyFlag then G.SendPush(false) end
	local keep = G.S
	G.S = G.NewSave()
	local S = G.S
	S.winx = keep.winx; S.winy = keep.winy; S.sizeLevel = keep.sizeLevel; S.zmode = keep.zmode
	S.mute = keep.mute; S.musicOff = keep.musicOff; S.autoCasual = keep.autoCasual; S.devId = keep.devId
	G.trash = {}; G.casualBackup = {}; G.bagSkin = 0
	for _ = 1, 8 do G.SpawnTrash(true) end
	if not G.customBg then G.GenBeach(0) end
	G.syncStatus = ""; G.form = G.FORM_NONE; G.syncEntry = ""
	G.SaveNow()
	G.Toast("已登出，進度還保存在帳號裡", 3000)
end
function G.AccountRedeem()
	if #G.syncEntry ~= 8 then G.Toast("連結碼是 8 位數字"); return end
	if G.syncBusy then return end
	G.syncBusy = true
	G.P_Http(G.REQ_ACC_REDEEM, "POST", "/api/account?a=redeem", G.syncEntry, false)
end
function G.AccountDone(req, status, body)
	G.syncBusy = false
	if status <= 0 then G.Toast("連不上伺服器，請檢查網路"); G.P_Beep(2); return end
	local b = string.gsub(body, "[\r\n]+$", "")
	if req == G.REQ_CODE then
		local S = G.S
		if status == 200 then
			local money, xp, note = string.match(b, "^(%-?%d+)\t(%-?%d+)\t?(.*)$")
			money = tonumber(money) or 0; xp = tonumber(xp) or 0
			S.money = S.money + money; if xp > 0 then G.AddXp(xp) end
			G.form = G.FORM_NONE; G.ov = G.OV_NONE; G.dirty = true; G.syncDirty = true; G.SaveNow()
			local msg = "兌換成功！"
			if money ~= 0 then msg = msg .. WF(" +$%d", money) end
			if xp ~= 0 then msg = msg .. WF(" +%d 經驗", xp) end
			if note and note ~= "" then msg = msg .. "　" .. note end
			G.P_Popup(msg); G.Toast(msg, 4000); G.P_Beep(1)
		elseif status == 404 then G.Toast("沒有這個兌換碼，檢查一下有沒有打錯"); G.P_Beep(2)
		elseif status == 409 then G.Toast("你已經兌換過這個兌換碼了"); G.P_Beep(2)
		elseif status == 410 then G.Toast("這個兌換碼已經過期或被兌換完了"); G.P_Beep(2)
		elseif status == 429 then G.Toast("試太多次了，請等一下再試"); G.P_Beep(2)
		else G.Toast(WF("兌換失敗（%d）", status)) end
		return
	end
	if req == G.REQ_ACC_REDEEM then
		local user, code = string.match(b, "^([a-z0-9_]+)\n(%d+)$")
		if status == 200 and user and #code == 12 then
			G.pendingAcct = user; G.pendingCode = code; G.linkAcct = true; G.syncBusy = true
			G.P_Http(G.REQ_LINK, "GET", "/api/sync?code=" .. code, "", false)
		elseif status == 404 then G.Toast("連結碼不對或已經過期，請重新拿一個"); G.P_Beep(2)
		else G.Toast(WF("連結失敗（%d）", status)) end
	end
end

-- ================================================================ 打掃阿姨（掛機用：每 1.5 分鐘 $5000，自動撿休閒模式沙灘上的垃圾）
G.AUNTIE_PRICE, G.AUNTIE_SEC, G.AUNTIE_MAX_SEC = 5000, 90, 3600
G.aunt = { x = 0, y = 0, on = false, flip = false, moving = false, busyUntil = 0 }
G.auntAcc = 0
function G.AuntieOn() return os.time() < G.S.auntieUntil end
function G.AuntieLeft() local l = G.S.auntieUntil - os.time(); return l > 0 and l or 0 end
function G.MinSec(t) return string.format("%d:%02d", floor(t / 60), t % 60) end
function G.AuntieHire()
	local S = G.S
	local now = os.time()
	local base = max(now, S.auntieUntil)
	if base + G.AUNTIE_SEC - now > G.AUNTIE_MAX_SEC then G.Toast("最多一次先請 1 小時"); G.P_Beep(2); return end
	if S.money < G.AUNTIE_PRICE then G.Toast(WF("錢不夠！需要 $%d", G.AUNTIE_PRICE)); G.P_Beep(2); return end
	S.money = S.money - G.AUNTIE_PRICE; S.auntieUntil = base + G.AUNTIE_SEC
	G.P_Beep(1); G.SaveNow()
	G.Toast("打掃阿姨上工了！她會在休閒模式的沙灘幫你撿垃圾", 3500)
end
function G.AuntiePick(t)
	local S = G.S
	local d = G.TD[t.type]
	local w, h = G.SprW(d.spr, t.lying), G.SprH(d.spr, t.lying)
	local cx, cy = t.x + w / 2, t.y + h / 2
	G.auntAcc = G.auntAcc + d.value * (G.Now() < G.goldenUntil and 2 or 1) * (1 + 0.1 * S.upValue)
	local r = floor(G.auntAcc)
	G.auntAcc = G.auntAcc - r
	if r > 0 then S.money = S.money + r; S.earned = S.earned + r; G.QuestEvent(G.Q_EARN, r); G.Float(cx, cy - 10, WF("+$%d", r), 0xffe25a, G.F_SMALL) end
	if t.type == G.T_MSG then S.msgBottles = S.msgBottles + 1 end
	G.Burst(cx, cy, 0xffffff, 4)
	S.found[t.type] = S.found[t.type] + 1; S.picked = S.picked + 1; S.globalPend = S.globalPend + 1
	G.QuestEvent(G.Q_PICK, 1); if d.rare then G.QuestEvent(G.Q_RARE, 1) end
	G.AddXp(d.xp); G.dirty = true; G.CheckAch()
end
function G.AuntieUpdate(fdt)
	local a = G.aunt
	if not a.on then a.on = true; a.x = G.CASUAL_MAX_X - 12; a.y = 132 end
	a.moving = false
	if G.Now() < a.busyUntil then return end
	local best, bd, tx, ty = -1, 1e9, 0, 0
	for i, t in ipairs(G.trash) do   -- 走去最近的垃圾
		local cx = t.x + G.SprW(G.TD[t.type].spr, t.lying) / 2
		local cy = t.y + G.SprH(G.TD[t.type].spr, t.lying)
		local dd = (cx - a.x) * (cx - a.x) + (cy - a.y) * (cy - a.y)
		if dd < bd then bd = dd; best = i; tx = cx; ty = cy end
	end
	if best < 0 then return end
	local dx, dy = tx - a.x, ty - a.y
	local dist = math.sqrt(dx * dx + dy * dy)
	local step = 40 * fdt
	if dist <= step + 2 then
		local t = table.remove(G.trash, best)
		G.AuntiePick(t); a.busyUntil = G.Now() + 400
		return
	end
	a.x = a.x + dx / dist * step; a.y = a.y + dy / dist * step; a.flip = dx < 0; a.moving = true
end

-- ================================================================ 商店
G.SHOP = { [0] = { name = "大垃圾袋", maxLv = 999 }, { name = "自動夾子", maxLv = 5 }, { name = "價值提升", maxLv = 10 }, { name = "幸運星", maxLv = 5 }, { name = "大掃把", maxLv = 4 }, { name = "攔截網", maxLv = 4 } }
G.NSHOP = 6
function G.ShopLv(i)
	local S = G.S
	local v = { [0] = idiv(S.capacity - G.BASE_CAP, G.UPGRADE_ADD), S.upAuto, S.upValue, S.upLuck, S.upSweep, S.upNet }
	return v[i]
end
function G.ShopPrice(i)
	local lv = G.ShopLv(i)
	if i == 0 then return G.UPGRADE_COST end
	if i == 1 then return 150 * 2 ^ lv end
	if i == 2 then return 100 + 100 * lv end
	if i == 3 then return 120 + 120 * lv end
	if i == 4 then return 200 + 200 * lv end
	return 150 + 150 * lv
end
function G.ShopDesc(i)
	local S = G.S
	if i == 0 then return WF("每袋 +6 格（目前每袋 %d 個）", S.capacity) end
	if i == 1 then return S.upAuto > 0 and WF("每 %d 秒自動撿一個（要有袋子）", max(4, 14 - 2 * S.upAuto)) or "每 12 秒自動幫你撿一個（要有袋子）" end
	if i == 2 then return WF("丟袋收入 +10%%（目前 +%d%%）", S.upValue * 10) end
	if i == 3 then return "稀有垃圾更常出現、螃蟹變少" end
	if i == 4 then return WF("點一下多撿周圍 %d 個", S.upSweep + 1) end
	return WF("垃圾漂流時間 +20 秒（目前 %d 秒）", floor(G.DriftMs() / 1000))
end
function G.AutoInterval() return max(4, 14 - 2 * G.S.upAuto) * 1000 end
function G.ShopLocked(i) return G.P_IsDemo() and i >= 2 end
function G.Buy(i)
	local S = G.S
	if G.ShopLocked(i) then G.ov = G.OV_NONE; G.DemoLocked(G.SHOP[i].name); return end
	if G.ShopLv(i) >= G.SHOP[i].maxLv then G.Toast("已經是最高等級"); return end
	local p = G.ShopPrice(i)
	if S.money < p then G.Toast(WF("錢不夠！需要 $%d", p)); G.P_Beep(2); return end
	S.money = S.money - p
	if i == 0 then S.capacity = S.capacity + G.UPGRADE_ADD
	elseif i == 1 then S.upAuto = S.upAuto + 1; G.nextAuto = G.Now() + G.AutoInterval()
	elseif i == 2 then S.upValue = S.upValue + 1
	elseif i == 3 then S.upLuck = S.upLuck + 1
	elseif i == 4 then S.upSweep = S.upSweep + 1
	else
		local o = G.DriftMs(); S.upNet = S.upNet + 1; local n = G.DriftMs()
		for _, t in ipairs(G.trash) do t.age = floor(t.age * n / o) end
	end
	G.Toast("購買成功：" .. G.SHOP[i].name)
	G.P_Beep(1)
	G.SaveNow()
end

-- ================================================================ 動作
G.FACTS = {
	[0] = "寶特瓶在海裡估計要好幾百年才會分解。", "海龜常把塑膠袋誤認成水母吃下去。", "海洋產生了地球上大約一半的氧氣。",
	"鋁罐可以一再回收，品質幾乎不會變差。", "玻璃瓶也可以一直回收再利用。", "海裡的塑膠會碎成很小的「塑膠微粒」。",
	"被丟掉的漁網叫「幽靈漁網」，會一直纏住海洋生物。", "太平洋上有一大片漂浮垃圾聚集區，叫「太平洋垃圾帶」。",
	"寄居蟹找不到殼時，有時會躲進瓶蓋或垃圾裡。", "海鳥會誤吃塑膠碎片，還會餵給小鳥。", "地球表面大約 71% 被海洋覆蓋。",
	"藍鯨是地球上已知最大的動物。", "珊瑚其實是動物，不是植物。", "海星可以長回斷掉的手臂。",
	"自備水壺和購物袋，就能少用很多一次性塑膠。", "菸蒂是淨灘時最常撿到的垃圾之一。", "海洋的平均深度大約 3,700 公尺。",
	"海豚睡覺時，一次只讓半邊大腦休息。", "紅樹林和海草床能吸收並儲存大量的碳。", "撿起一個垃圾，就少一個漂進大海。",
}
function G.GetBag()
	local S = G.S
	if S.hasBag then G.Toast("永遠只能有一個袋子喔！"); return end
	S.hasBag = true; S.bagCount = 0; S.bagValue = 0; G.dirty = true; G.bagShakeT = G.Now()
	G.Toast("拿到新的垃圾袋！點垃圾把它裝進去")
end
function G.Discard()
	local S = G.S
	if not S.hasBag or S.bagCount == 0 then G.Toast("袋子是空的，先撿點垃圾吧"); return end
	local full = S.bagCount >= S.capacity
	local mult = (1 + 0.1 * S.upValue + (S.bagSkin == 4 and 0.05 or 0)) * (full and 1.2 or 1)
	local reward = G.MoreOn() and S.bagValue or max(1, lround(S.bagValue * mult))   -- 超多模式：10 件 2 元，不加成
	S.money = S.money + reward; S.earned = S.earned + reward; S.discards = S.discards + 1
	S.hasBag = false; S.bagCount = 0; S.bagValue = 0
	G.P_Popup(WF("已丟棄，賺取%d元", reward))
	G.QuestEvent(G.Q_BAG, 1); G.QuestEvent(G.Q_EARN, reward)
	G.Float(G.BAG_CX - 10, 100, WF("+$%d", reward), 0xffe25a, G.F_BIG)
	if full then G.Toast("滿袋加成 +20%！" .. G.BagKey() .. "拿新袋子", 3500)
	else G.Toast(G.BagKey() .. "拿新袋子", 3000) end
	G.P_Beep(0)
	G.CheckAch()
	G.SaveNow()
end
function G.Collect(t, byAuto)
	local S = G.S
	local d = G.TD[t.type]
	local now = G.Now()
	local w, h = G.SprW(d.spr, t.lying), G.SprH(d.spr, t.lying)
	local cx, cy = t.x + w / 2, t.y + h / 2
	local golden = now < G.goldenUntil and G.mode == G.GM_CASUAL
	local fever = now < G.feverUntil
	local val = d.value * ((golden and 2 or 1) + (fever and 1 or 0))
	if G.mode == G.GM_CASUAL and G.MoreOn() then   -- 垃圾超多模式：每 10 件 2 元（每 5 件 1 元），沒有連擊、漂流瓶獎金、任務
		S.moreN = S.moreN + 1
		S.bagCount = S.bagCount + 1
		if S.moreN % 5 == 0 then S.bagValue = S.bagValue + 1 end
		if #G.flies < 40 then table.insert(G.flies, { type = t.type, lying = t.lying, flip = t.flip, sx = cx, sy = cy, t0 = now }) end
		if not byAuto and #G.parts < 400 then G.Burst(cx, cy, 0xffffff, 3) end
		if not byAuto and S.moreN % 4 == 0 then G.P_Beep(3) end
		if S.found[t.type] == 0 then G.Float(cx, cy - 14, "圖鑑新增：" .. d.name, 0x9fffb0, G.F_SMALL) end
		S.found[t.type] = S.found[t.type] + 1
		S.picked = S.picked + 1
		if S.moreN % 10 == 0 then S.globalPend = S.globalPend + 1; G.AddXp(1) end
		if S.bagCount >= S.capacity and not byAuto then G.Toast("裝滿了！拖到資源回收筒丟掉（現在丟也可以）", 3000) end
		G.dirty = true
		return
	end
	if not byAuto then
		G.combo = (now - G.lastPickT <= 1200) and G.combo + 1 or 1
		G.lastPickT = now
		if G.combo > S.bestCombo then S.bestCombo = G.combo end
		G.QuestEvent(G.Q_COMBO, G.combo)
		if G.combo % 15 == 0 then
			G.feverUntil = now + 8000; S.fevers = S.fevers + 1
			G.Toast("狂熱時間！8 秒內價值 x2", 2500); G.P_Beep(1)
		end
	end
	if G.mode == G.GM_CASUAL then
		S.bagCount = S.bagCount + 1; S.bagValue = S.bagValue + val
		table.insert(G.flies, { type = t.type, lying = t.lying, flip = t.flip, sx = cx, sy = cy, t0 = now })
		if not byAuto and G.combo >= 5 and G.combo % 5 == 0 then
			local b = idiv(G.combo, 5) * 2
			S.money = S.money + b; S.earned = S.earned + b
			G.Float(cx, cy - 10, WF("%d 連擊！+$%d", G.combo, b), 0xffe25a, G.F_HUD)
		end
		if S.bagCount >= S.capacity then G.Toast("裝滿了！拖到資源回收筒丟掉（現在丟也可以）", 3000) end
	else
		local pts = lround(val * (1 + G.combo / 10))
		G.score = G.score + pts; G.runPicked = G.runPicked + 1
		G.Float(cx, cy - 6, WF("+%d", pts), 0xffffff, G.F_SMALL)
	end
	if t.type == G.T_MSG then
		S.msgBottles = S.msgBottles + 1
		local bonus = 10
		S.money = S.money + bonus; S.earned = S.earned + bonus
		local fi = rand() % 20
		if G.FactCount() < 20 then
			local k = rand() % (20 - G.FactCount())
			for i = 0, 19 do
				if band(rshift(S.facts, i), 1) == 0 then
					if k == 0 then fi = i; break end
					k = k - 1
				end
			end
		end
		local isNew = band(rshift(S.facts, fi), 1) == 0
		S.facts = bor(S.facts, lshift(1, fi))
		G.P_Popup((isNew and "漂流瓶裡的新知識：" or "漂流瓶：") .. G.FACTS[fi] .. WF(" +$%d", bonus))
	end
	G.Burst(cx, cy, golden and 0xffe14d or 0xffffff, byAuto and 4 or 7)
	if not byAuto and t.type ~= G.T_MSG then G.P_Beep(3) end
	if S.found[t.type] == 0 then G.Float(cx, cy - 14, "圖鑑新增：" .. d.name, 0x9fffb0, G.F_SMALL) end
	S.found[t.type] = S.found[t.type] + 1
	G.QuestEvent(G.Q_PICK, 1)
	if d.rare then G.QuestEvent(G.Q_RARE, 1) end
	S.picked = S.picked + 1; S.globalPend = S.globalPend + 1
	G.AddXp(d.xp)
	G.dirty = true
	G.CheckAch()
end
-- 回傳垃圾在清單裡的索引（1 開始），沒有回傳 -1
function G.HitTrash(lx, ly)
	for i = #G.trash, 1, -1 do
		local t = G.trash[i]
		local w, h = G.SprW(G.TD[t.type].spr, t.lying), G.SprH(G.TD[t.type].spr, t.lying)
		if lx >= t.x - 1 and lx < t.x + w + 1 and ly >= t.y - 1 and ly < t.y + h + 1 then return i end
	end
	return -1
end
function G.CanCollect()
	local S = G.S
	if G.mode ~= G.GM_CASUAL then return true end
	if not S.hasBag then G.Toast("沒有垃圾袋！" .. G.BagKey() .. "拿一個"); G.P_Beep(2); return false end
	if S.bagCount >= S.capacity then G.Toast("袋子滿了！先拖去資源回收筒"); G.P_Beep(2); return false end
	return true
end
function G.PickAt(idx)
	local S = G.S
	if not G.CanCollect() then return end
	local t = table.remove(G.trash, idx)
	G.Collect(t, false)
	if S.upSweep > 0 then   -- 大掃把
		local extra = S.upSweep
		local cx, cy, r = t.x + 3, t.y + 3, 10 + 3 * S.upSweep
		local i = #G.trash
		while i >= 1 and extra > 0 do
			local o = G.trash[i]
			local dx, dy = o.x + 3 - cx, o.y + 3 - cy
			if dx * dx + dy * dy <= r * r then
				if G.mode == G.GM_CASUAL and S.bagCount >= S.capacity then break end
				table.remove(G.trash, i); G.Collect(o, true); extra = extra - 1
			end
			i = i - 1
		end
	end
end
function G.StartRun(m)
	if G.scene == G.SC_PLAY and G.mode ~= G.GM_CASUAL then
		-- 已經在挑戰中：休閒模式的沙灘已經備份過
	else
		G.casualBackup = G.trash
	end
	G.mode = m; G.scene = G.SC_PLAY; G.ov = G.OV_NONE
	G.trash = {}; G.crabs = {}; G.gulls = {}; G.flies = {}; G.floats = {}
	G.runT = 0; G.runSpawnAcc = 0; G.score = 0; G.runPicked = 0; G.combo = 0; G.paused = false
	G.nextCrabT = 5000; G.nextGullT = 8000
	G.holding = false; G.holdSel = false; G.sortRight = 0; G.sortWrong = 0; G.feverUntil = 0
	local init = m == G.GM_TA and 25 or (m == G.GM_SORT and 8 or 10)
	for _ = 1, init do G.SpawnTrash() end
	G.Toast(m == G.GM_TA and "限時 60 秒！盡量撿，連擊有加分" or (m == G.GM_SORT and "把垃圾拖進正確的回收桶（也可以先點垃圾再點桶子）" or "別讓沙灘被淹沒！垃圾到 50 個就輸了"), 3500)
end

return G
