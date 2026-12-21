--!nonstrict
--!native
-- 海灘撿瓶子：從 C++ core.h 移植（第 1 部分：畫布、按鈕、精靈、袋子、回收桶、沙灘背景）
-- 跟 C++ 版一樣畫在 256x144 的像素畫布上；文字另外交給平台畫（Roblox 用 TextLabel）。
local G = {}
local floor, ceil, sqrt, sin, cos, abs = math.floor, math.ceil, math.sqrt, math.sin, math.cos, math.abs
local band, bor, bxor, lshift, rshift = bit32.band, bit32.bor, bit32.bxor, bit32.lshift, bit32.rshift

-- C 的 (int) 轉型：往 0 取整
local function tr(x) if x >= 0 then return floor(x) else return ceil(x) end end
G.tr = tr
-- C 的整數除法與取餘數（往 0 取整）
function G.idiv(a, b) return tr(a / b) end
function G.cmod(a, b) return a - tr(a / b) * b end
function G.lround(x) if x >= 0 then return floor(x + 0.5) else return -floor(-x + 0.5) end end
function G.clamp(v, a, b) if v < a then return a elseif v > b then return b end return v end

-- ================================================================ 設定
G.LW, G.LH = 256, 144
G.BEACH_MAX = 50
G.MORE_MAX, G.MORE_SPAWN_MS = 10000, 1   -- 兌換碼 MORE：垃圾超多模式（輸入 LESS 恢復）
G.CASUAL_SPAWN_MS, G.CASUAL_FAST_MS, G.CASUAL_FAST_BELOW, G.CASUAL_MIN_ON_ENTER = 1500, 600, 15, 12
G.BASE_CAP, G.UPGRADE_COST, G.UPGRADE_ADD = 50, 50, 6
G.BAG_CX, G.BAG_BOTTOM = 236, 140
G.BIN_X0, G.BIN_X1, G.BIN_BOTTOM = 202, 218, 140
G.CASUAL_MAX_X = 198
G.SEA_Y = 63
G.DRIFT_BASE_MS = 120000
G.LOAD_MS = 2600
G.TA_MS = 60000
G.FONT_PX = { [0] = 6.2, 8.0, 11.0, 17.0 }
G.F_SMALL, G.F_HUD, G.F_BIG, G.F_HUGE = 0, 1, 2, 3
local LW, LH = G.LW, G.LH

-- 跟 C++ 的 WF 一樣：只支援 %d %u %lld %.Nf %%
function G.WF(fmt, ...)
	local args = { ... }
	local ai = 0
	local out = {}
	local i, n = 1, #fmt
	while i <= n do
		local ch = string.sub(fmt, i, i)
		if ch ~= "%" then
			table.insert(out, ch)
			i = i + 1
		else
			i = i + 1
			local c2 = string.sub(fmt, i, i)
			if c2 == "%" then
				table.insert(out, "%")
				i = i + 1
			else
				local prec = -1
				if c2 == "." then
					i = i + 1
					prec = 0
					while true do
						local d = string.sub(fmt, i, i)
						if d >= "0" and d <= "9" and d ~= "" then prec = prec * 10 + tonumber(d); i = i + 1 else break end
					end
				end
				while string.sub(fmt, i, i) == "l" do i = i + 1 end
				local conv = string.sub(fmt, i, i)
				i = i + 1
				ai = ai + 1
				local v = args[ai] or 0
				if conv == "d" or conv == "u" then
					table.insert(out, string.format("%d", tr(v)))
				elseif conv == "f" then
					table.insert(out, string.format("%." .. (prec < 0 and 6 or prec) .. "f", v))
				end
			end
		end
	end
	return table.concat(out)
end

-- ================================================================ 畫布（像素是 0xRRGGBB 整數，索引從 0 開始：y*w+x）
-- canvas = { p = {...}, w = LW, h = LH }
function G.NewCanvas(w, h)
	local p = table.create(w * h, 0)
	return { p = p, w = w, h = h }
end

local function PSet(c, x, y, col)
	x = tr(x); y = tr(y)
	if x >= 0 and y >= 0 and x < c.w and y < c.h then c.p[y * c.w + x + 1] = band(col, 0xFFFFFF) end
end
G.PSet = PSet

local function Mix(a, b, t)
	if t < 0 then t = 0 end
	if t > 1 then t = 1 end
	local ar, ag, ab = band(rshift(a, 16), 255), band(rshift(a, 8), 255), band(a, 255)
	local br, bg, bb = band(rshift(b, 16), 255), band(rshift(b, 8), 255), band(b, 255)
	return floor(ar + (br - ar) * t) * 65536 + floor(ag + (bg - ag) * t) * 256 + floor(ab + (bb - ab) * t)
end
G.Mix = Mix

local function Blend(c, x, y, col, t)
	x = tr(x); y = tr(y)
	if x >= 0 and y >= 0 and x < c.w and y < c.h then
		local i = y * c.w + x + 1
		c.p[i] = Mix(c.p[i], col, t)
	end
end
G.Blend = Blend

local function FillR(c, x0, y0, x1, y1, col)
	x0 = tr(x0); y0 = tr(y0); x1 = tr(x1); y1 = tr(y1)
	if x0 < 0 then x0 = 0 end
	if y0 < 0 then y0 = 0 end
	if x1 > c.w then x1 = c.w end
	if y1 > c.h then y1 = c.h end
	col = band(col, 0xFFFFFF)
	local p, w = c.p, c.w
	for y = y0, y1 - 1 do
		local base = y * w + 1
		for x = x0, x1 - 1 do p[base + x] = col end
	end
end
G.FillR = FillR

-- 整塊半透明：同一個顏色、同一個透明度，結果用表記起來（畫面上的顏色種類不多，快很多）
local blendCaches, blendCacheN = {}, 0
local function BlendR(c, x0, y0, x1, y1, col, a)
	x0 = tr(x0); y0 = tr(y0); x1 = tr(x1); y1 = tr(y1)
	if x0 < 0 then x0 = 0 end
	if y0 < 0 then y0 = 0 end
	if x1 > c.w then x1 = c.w end
	if y1 > c.h then y1 = c.h end
	if x0 >= x1 or y0 >= y1 then return end
	local key = col * 1024 + floor(a * 1000 + 0.5)
	local cache = blendCaches[key]
	if not cache then
		blendCacheN = blendCacheN + 1
		if blendCacheN > 64 then table.clear(blendCaches); blendCacheN = 1 end
		cache = {}
		blendCaches[key] = cache
	end
	local p, w = c.p, c.w
	for y = y0, y1 - 1 do
		local base = y * w + 1
		for x = x0, x1 - 1 do
			local i = base + x
			local v = p[i]
			local r = cache[v]
			if not r then r = Mix(v, col, a); cache[v] = r end
			p[i] = r
		end
	end
end
G.BlendR = BlendR

local function Frame(c, x0, y0, x1, y1, col)
	for x = x0, x1 - 1 do PSet(c, x, y0, col); PSet(c, x, y1 - 1, col) end
	for y = y0, y1 - 1 do PSet(c, x0, y, col); PSet(c, x1 - 1, y, col) end
end
G.Frame = Frame

local function Disc(c, cx, cy, r, col)
	for y = tr(cy - r - 1), tr(cy + r + 1) do
		for x = tr(cx - r - 1), tr(cx + r + 1) do
			local dx, dy = x + 0.5 - cx, y + 0.5 - cy
			if dx * dx + dy * dy <= r * r then PSet(c, x, y, col) end
		end
	end
end
G.Disc = Disc

function G.Panel(c, x0, y0, x1, y1, dark)
	dark = dark or 0.62
	BlendR(c, x0 + 1, y0 + 1, x1 - 1, y1 - 1, 0x0a1220, dark)
	Frame(c, x0, y0, x1, y1, 0x0e1620)
	for x = x0 + 1, x1 - 2 do Blend(c, x, y0 + 1, 0xffffff, 0.12) end
end

function G.WoodPanel(c, x0, y0, x1, y1)
	FillR(c, x0, y0, x1, y1, 0x1c2541)
	Frame(c, x0, y0, x1, y1, 0x0b0f1c)
	Frame(c, x0 + 1, y0 + 1, x1 - 1, y1 - 1, 0xffd23a)
	Frame(c, x0 + 2, y0 + 2, x1 - 2, y1 - 2, 0x0b0f1c)
	for x = x0 + 3, x1 - 4 do PSet(c, x, y0 + 3, 0x2c3a62) end
end

-- ================================================================ 文字指令 / 按鈕
G.texts = {}   -- { x0, y0, x1, y1, s, col, font, align }
function G.Txt(x0, y0, x1, y1, s, col, font, align)
	table.insert(G.texts, { x0 = x0, y0 = y0, x1 = x1, y1 = y1, s = s, col = col, font = font, align = align or 0 })
end
G.btns = {}
G.pressBtn = -1
G.mx, G.my, G.mouseIn = -100, -100, false
function G.Hover(x0, y0, x1, y1) return G.mouseIn and G.mx >= x0 and G.mx < x1 and G.my >= y0 and G.my < y1 end

function G.UIButton(c, x0, y0, x1, y1, label, id, base, enabled, font)
	if enabled == nil then enabled = true end
	font = font or G.F_SMALL
	local hov = enabled and G.Hover(x0, y0, x1, y1)
	local prs = hov and G.pressBtn == id
	local col = enabled and base or 0x6f7b88
	if hov then col = Mix(col, 0xffffff, 0.2) end
	if prs then col = Mix(col, 0, 0.25) end
	FillR(c, x0, y0, x1, y1, col)
	for x = x0 + 1, x1 - 2 do PSet(c, x, y0 + 1, Mix(col, 0xffffff, 0.35)); PSet(c, x, y1 - 2, Mix(col, 0, 0.35)) end
	Frame(c, x0, y0, x1, y1, 0x0e1620)
	local d = prs and 1 or 0
	G.Txt(x0, y0 + d, x1, y1 + d, label, enabled and 0xffffff or 0xd2d7de, font)
	if enabled then table.insert(G.btns, { x0 = x0, y0 = y0, x1 = x1, y1 = y1, id = id }) end
end

-- 圖示按鈕：0 選單 1 全螢幕 2 離開全螢幕 3 關閉 4 縮小 5 暫停
local FS_PTS = { {-4,-4},{-3,-4},{-2,-4},{-4,-3},{-4,-2}, {4,-4},{3,-4},{2,-4},{4,-3},{4,-2},
	{-4,4},{-3,4},{-2,4},{-4,3},{-4,2}, {4,4},{3,4},{2,4},{4,3},{4,2} }
function G.UIIconButton(c, x0, y0, x1, y1, icon, id, base)
	G.UIButton(c, x0, y0, x1, y1, "", id, base)
	local prs = G.Hover(x0, y0, x1, y1) and G.pressBtn == id
	local cx, cy = G.idiv(x0 + x1, 2), G.idiv(y0 + y1, 2) + (prs and 1 or 0)
	local w = 0xffffff
	if icon == 0 then
		for k = -1, 1 do for x = cx - 3, cx + 3 do PSet(c, x, cy + k * 3, w) end end
	elseif icon == 1 or icon == 2 then
		for _, p in ipairs(FS_PTS) do
			local px, py = p[1], p[2]
			if icon == 2 then
				px = px > 0 and 6 - px or -6 - px; py = py > 0 and 6 - py or -6 - py
				px = px > 0 and px - 1 or px + 1; py = py > 0 and py - 1 or py + 1
			end
			PSet(c, cx + px, cy + py, w)
		end
	elseif icon == 3 then
		for k = -3, 3 do PSet(c, cx + k, cy + k, w); PSet(c, cx + k, cy - k, w); PSet(c, cx + k + 1, cy + k, w); PSet(c, cx + k + 1, cy - k, w) end
	elseif icon == 4 then
		for x = cx - 3, cx + 3 do PSet(c, x, cy + 2, w); PSet(c, x, cy + 3, w) end
	elseif icon == 5 then
		for y = cy - 3, cy + 3 do PSet(c, cx - 2, y, w); PSet(c, cx - 3, y, w); PSet(c, cx + 2, y, w); PSet(c, cx + 3, y, w) end
	end
end

function G.HitBtn(x, y)
	for i = #G.btns, 1, -1 do
		local b = G.btns[i]
		if x >= b.x0 and x < b.x1 and y >= b.y0 and y < b.y1 then return b.id end
	end
	return -1
end
-- 文字寬度（邏輯像素），由平台提供 MeasureW
function G.TW(font, s) return ceil(G.MeasureW(font, s)) end

-- ================================================================ 像素精靈
-- spr = { rows = {...}, w, h, pal = { [char] = color } }；顏色加上 0x1000000 代表「不是透明」
local function Spr(rows, pal)
	local p = {}
	for ch, col in pairs(pal) do p[ch] = col end
	local parsed = {}
	for i, r in ipairs(rows) do
		parsed[i] = {}
		for j = 1, #r do parsed[i][j] = string.sub(r, j, j) end
	end
	return { rows = parsed, w = #rows[1], h = #rows, pal = p }
end
G.Spr = Spr
function G.SprW(s, lying) return lying and s.h or s.w end
function G.SprH(s, lying) return lying and s.w or s.h end
local function SprPx(s, lying, flip, x, y)
	local w = lying and s.h or s.w
	if flip then x = w - 1 - x end
	local sx, sy
	if lying then sx, sy = y, s.h - 1 - x else sx, sy = x, y end
	return s.pal[s.rows[sy + 1][sx + 1]]
end
G.SprPx = SprPx
function G.DrawSpr(c, s, x0, y0, lying, flip, k, tint, ta)
	k = k or 1
	ta = ta or 0
	local w, h = lying and s.h or s.w, lying and s.w or s.h
	x0 = tr(x0); y0 = tr(y0)
	for y = 0, h * k - 1 do
		for x = 0, w * k - 1 do
			local v = SprPx(s, lying, flip, floor(x / k), floor(y / k))
			if v then PSet(c, x0 + x, y0 + y, ta > 0 and Mix(v, tint, ta) or v) end
		end
	end
end

local S_WATER = { "..BB..", "..BB..", ".oWLo.", ".oLLo.", "oWLLLo", "oWLLLo", "oRRRRo", "oRWWRo", "oRRRRo", "oWLLLo", "oLLLLo", "oWLLLo", "oLLLLo", ".oooo." }
local S_COLA = { "..RR..", "..RR..", ".oDDo.", ".oDDo.", "oDHDDo", "oDHDDo", "oRRRRo", "oRWWRo", "oRRRRo", "oDHDDo", "oDDDDo", "oDHDDo", "oDDDDo", ".oooo." }
local S_BEER = { "..YY..", "..YY..", "..LL..", "..HL..", ".oHLo.", "oLLLLo", "oHLLLo", "oCCCCo", "oCYYCo", "oCCCCo", "oHLLLo", "oLLLLo", "oHLLLo", "oLLLLo", ".oooo." }
local S_JUICE = { "..GG..", ".oGGo.", "oHLLLo", "oLLLLo", "oHLLLo", "oCCCCo", "oCRCCo", "oCCCCo", "oHLLLo", "oLLLLo", "oLLLLo", ".oooo." }
local S_CAN = { ".sss.", "sSSSs", "oRRRo", "oRWRo", "oRRRo", "oRRRo", "sSSSs", ".sss." }
local S_PBAG = { ".W...W...", ".Ww.wW...", "..WWWWw..", ".wWWWWWw.", "wWWHWWWWw", "wWWWWWWw.", ".wwwwww.." }
local S_CUP = { "...p..", "...p..", "..p...", "oooooo", "oWWWWo", ".oGGo.", ".oGGo.", ".oWWo.", ".oWWo.", "..oo.." }
local S_FLIP = { ".ooooooo.", "oBBkBBBBo", "oBBBBkBBo", ".ooooooo." }
local S_NET = { "..g.g.gF..", ".g.g.g.gF.", "g.g.g.g.g.", ".g.g.g.g.g", "..g.g.g.g.", "...g.g.g.." }
local S_CHIPS = { "yyyyyyy", "oRRRRRo", "oRYYRRo", "oRYYRRo", "oRRRRRo", "oRRRRRo", "yyyyyyy" }
local S_TIRE = { "...kkkk...", ".kkKKKKkk.", ".kKkkkkKk.", "kKk....kKk", "kKk....kKk", "kKk....kKk", "kKk....kKk", ".kKkkkkKk.", ".kkKKKKkk.", "...kkkk..." }
local S_MSG = { "..kk..", "..CC..", ".oCCo.", "oCPPCo", "oCPPCo", "oCPPCo", "oCPPCo", "oCCCCo", ".oooo." }
local S_COIN = { "..oooo..", ".oYYYYo.", "oYWYYYDo", "oYWYYYDo", "oYYYYYDo", "oYYYYDDo", ".oDDDDo.", "..oooo.." }
local S_CRAB_A = { "R.R.....R.R", ".RR.....RR.", "..RkRRRkR..", ".RRRRRRRRR.", "RRDDDDDDDRR", ".R.R...R.R.", "R...R.R...R" }
local S_CRAB_B = { "R.R.....R.R", ".RR.....RR.", "..RkRRRkR..", ".RRRRRRRRR.", "RRDDDDDDDRR", ".R..R.R..R.", "..R.....R.." }
local S_GULL_A = { "g........g.", ".g......g..", "..gWWWWg...", "...WWWWWWo.", "....gg....." }
local S_GULL_B = { "...........", "...........", "..WWWWWWWo.", ".g.WWWWg...", "g.......g.." }
local S_STAR = { "..Y..", ".YYY.", "YYWYY", ".YYY.", "Y...Y" }
local S_TURTLE_A = { "..hhh..", "..hhh..", "f.SSS.f", ".SsSsS.", ".SSsSS.", ".SsSsS.", "f.SSS.f", "...t..." }
local S_TURTLE_B = { "..hhh..", "..hhh..", ".fSSSf.", ".SsSsS.", ".SSsSS.", ".SsSsS.", ".fSSSf.", "...t..." }
local S_DOLPHIN = { "......d.....", "...dddd....d", ".dddbbbdd.dd", "ddWdbbbbddd.", ".llllllll...", "...l........" }
local S_BARREL = { ".ooooooo.", "oBBBBBBBo", "obbbbbbbo", "oBBBBBBBo", "oBBYYYBBo", "oBBYBBBBo", "oBBYYBBBo", "oBBBBBBBo", "obbbbbbbo", "oBBBBBBBo", ".ooooooo." }
local S_GIFT = { "..Y...Y..", "...YYY...", "oRRRYRRRo", "oRRRYRRRo", "oYYYYYYYo", "oRRRYRRRo", "oRRRYRRRo", "oRRRYRRRo", "ooooooooo" }
local S_CHEST = { ".oooooooo.", "oBBBBBBBBo", "oBbBBBBbBo", "oooooYoooo", "oBBBBYBBBo", "oBbBBBBbBo", "oBBBBBBBBo", "oooooooooo" }

G.NT = 12
G.T_MSG, G.T_TIRE = 11, 10
-- TD[0..11]（跟 C++ 一樣從 0 開始）
G.TD = {}
do
	local sprs = {
		Spr(S_WATER, { B = 0x1e5bd6, o = 0x3f86a8, L = 0xbfeaf7, W = 0xffffff, R = 0xe23b3b }),
		Spr(S_COLA, { R = 0xd62828, D = 0x5a1f0e, H = 0x9a4a2a, W = 0xffffff, o = 0x2a0c04 }),
		Spr(S_BEER, { Y = 0xf2c230, L = 0x2f9a3a, H = 0x8fe39a, C = 0xf4ead0, o = 0x145a1e }),
		Spr(S_JUICE, { G = 0x2fb84a, L = 0xff9a1f, H = 0xffd08a, C = 0xfff4dc, R = 0xff5a5a, o = 0xa8500a }),
		Spr(S_CAN, { s = 0x8a949d, S = 0xd8dee3, o = 0x7a1010, R = 0xd83a3a, W = 0xffffff }),
		Spr(S_PBAG, { W = 0xf4f6f8, w = 0xa9b4bf, H = 0xffffff }),
		Spr(S_CUP, { p = 0xff5fa2, o = 0x8a7a6a, W = 0xffffff, G = 0x3aa35a }),
		Spr(S_FLIP, { o = 0x1f3b6b, B = 0x3d7fe0, k = 0xffffff }),
		Spr(S_NET, { g = 0x2e8b7a, F = 0xff7a1a }),
		Spr(S_CHIPS, { y = 0xd0d0d0, R = 0xffb020, Y = 0xff4040, o = 0xa06000 }),
		Spr(S_TIRE, { k = 0x1c1c1c, K = 0x474747 }),
		Spr(S_MSG, { k = 0x8b5a2b, C = 0xa8e0d0, P = 0xf3e2b0, o = 0x4e9a8a }),
	}
	local val = { 1, 1, 2, 1, 1, 1, 1, 2, 3, 1, 5, 4 }
	local wgt = { 14, 12, 8, 10, 12, 10, 9, 6, 4, 9, 2, 1 }
	local xp = { 1, 1, 1, 1, 1, 1, 1, 2, 2, 1, 3, 5 }
	local rot = { true, true, true, true, true, false, true, false, false, false, false, true }
	local nm = { "寶特瓶", "可樂瓶", "啤酒瓶", "果汁瓶", "鋁罐", "塑膠袋", "飲料杯", "拖鞋", "漁網", "零食袋", "舊輪胎", "漂流瓶" }
	for i = 0, 11 do
		G.TD[i] = { spr = sprs[i + 1], value = val[i + 1], weight = wgt[i + 1], xp = xp[i + 1], rot = rot[i + 1], name = nm[i + 1], rare = i >= 10 }
	end
end
G.SP_COIN = Spr(S_COIN, { o = 0x8a5a00, Y = 0xffd23a, W = 0xfff6b0, D = 0xe0a000 })
G.SP_CRAB = { [0] = Spr(S_CRAB_A, { R = 0xe2492f, D = 0x9c2a17, k = 0x111111 }), Spr(S_CRAB_B, { R = 0xe2492f, D = 0x9c2a17, k = 0x111111 }) }
G.SP_GULL = { [0] = Spr(S_GULL_A, { g = 0x6f7c8a, W = 0xffffff, o = 0xffa726 }), Spr(S_GULL_B, { g = 0x6f7c8a, W = 0xffffff, o = 0xffa726 }) }
G.SP_STAR = Spr(S_STAR, { Y = 0xffd23a, W = 0xffffff })
G.SP_TURTLE = { [0] = Spr(S_TURTLE_A, { h = 0x8fd48a, f = 0x8fd48a, t = 0x8fd48a, S = 0x3f8f4a, s = 0x26602f }),
	Spr(S_TURTLE_B, { h = 0x8fd48a, f = 0x8fd48a, t = 0x8fd48a, S = 0x3f8f4a, s = 0x26602f }) }
G.SP_DOLPHIN = Spr(S_DOLPHIN, { d = 0x55606e, b = 0x8a97a6, l = 0xeef3f7, W = 0x0b0f1c })
G.SP_BARREL = Spr(S_BARREL, { o = 0x0e1a2e, B = 0x2f5fa8, b = 0x1f4078, Y = 0xffd23a })
G.SP_GIFT = Spr(S_GIFT, { o = 0x5a0f0f, R = 0xd62828, Y = 0xffd23a })
-- 打掃阿姨（12x16，兩張走路圖）
local S_AUNTIE_A = { "....hh......", "...hHhh.....", "..hhhhhh....", "..hsssss....", "..hskssk....", "...ssmss....", "....ss......", "..rraaarr..b", ".rraaAaarr.b", ".s.aaAaa.ssb", "...aaAaa...b", "...aaaaa...b", "...pp.pp...b", "...pp.pp..yy", "...ff.ff.yyy", ".........YyY" }
local S_AUNTIE_B = { "....hh......", "...hHhh.....", "..hhhhhh....", "..hsssss....", "..hskssk....", "...ssmss....", "....ss......", "..rraaarr...", ".rraaAaarr..", ".s.aaAaa.s..", "...aaAaa..sb", "...aaaaa..b.", "...pp..pp.b.", "..pp...ppb..", "..ff....yyy.", "........YyY." }
G.SP_AUNTIE = { [0] = Spr(S_AUNTIE_A, { h = 0x5a3d2b, H = 0x8a6450, s = 0xf0c09a, k = 0x221a14, m = 0xc0604a, r = 0xd8506e, a = 0xf6f2e8, A = 0xd2cbbb, p = 0x3c4f7a, f = 0x2a2420, b = 0x9a6a35, y = 0xe8c35a, Y = 0xb8902a }), Spr(S_AUNTIE_B, { h = 0x5a3d2b, H = 0x8a6450, s = 0xf0c09a, k = 0x221a14, m = 0xc0604a, r = 0xd8506e, a = 0xf6f2e8, A = 0xd2cbbb, p = 0x3c4f7a, f = 0x2a2420, b = 0x9a6a35, y = 0xe8c35a, Y = 0xb8902a }) }
G.SP_CHEST = Spr(S_CHEST, { o = 0x4a2a10, B = 0xa0612b, b = 0xc98a4a, Y = 0xffd23a })

-- ================================================================ 垃圾袋 / 回收桶
G.SKINS = {
	[0] = { name = "黑色", price = 0, outline = 0x0b0d10, body = 0x262b33, shade = 0x1a1e24, hi = 0x46505c, rim = 0x59636f },
	{ name = "海洋藍", price = 80, outline = 0x0b1a33, body = 0x2a5fb0, shade = 0x1f4688, hi = 0x5c8fe0, rim = 0x7aa6ee },
	{ name = "森林綠", price = 80, outline = 0x0b2410, body = 0x2f8a3e, shade = 0x23682f, hi = 0x5cc46c, rim = 0x7ad38a },
	{ name = "櫻花粉", price = 120, outline = 0x3a0f22, body = 0xe07aa8, shade = 0xb8577f, hi = 0xffb3d1, rim = 0xffc7dd },
	{ name = "黃金", price = 300, outline = 0x3a2800, body = 0xd4a017, shade = 0xa87c0a, hi = 0xffe066, rim = 0xfff0a0 },
}
G.bagSkin = 0
G.xmas = false

local BAG_EAR = { {-4,-6},{-3,-6},{-3,-5},{-2,-5},{-2,-4}, {3,-6},{2,-6},{2,-5},{1,-5},{1,-4} }
local BAG_CAPS = { 0x1e5bd6, 0x2fb84a, 0xd62828 }
local BAG_OFF = { {-4, -3}, {0, -4}, {3, -3} }
-- 回傳袋子頂端的 y（給 outTop 用）
function G.DrawBag(c, cx, bottom, fill, tied, glow, wob)
	local K = G.SKINS[G.bagSkin]
	local GW, GH = 40, 40
	local m = table.create(GW * GH, 0)
	local function get(gx, gy) return m[gy * GW + gx + 1] end
	local function set(gx, gy, v) if gx >= 0 and gy >= 0 and gx < GW and gy < GH then m[gy * GW + gx + 1] = v end end
	local ox, oy = cx - GW / 2, bottom - GH
	local w, h = 14 + G.lround(fill * 10), 10 + G.lround(fill * 14)
	local a, b = w / 2, h / 2
	local yc, xc = GH - b, GW / 2 + wob
	for gy = 0, GH - 1 do
		for gx = 0, GW - 1 do
			local dx, dy = (gx + 0.5 - xc) / a, (gy + 0.5 - yc) / b
			if abs(dx) ^ 2.4 + abs(dy) ^ 2.4 <= 1 then m[gy * GW + gx + 1] = 1 end
		end
	end
	local top = GH
	for gy = 0, GH - 1 do
		if top ~= GH then break end
		for gx = 0, GW - 1 do if get(gx, gy) ~= 0 then top = gy; break end end
	end
	local ix = tr(xc)
	if tied then
		for gy = top - 3, top do for gx = ix - 2, ix + 1 do if gy >= 0 then set(gx, gy, 1) end end end
		for _, e in ipairs(BAG_EAR) do local gy, gx = top + e[2], ix + e[1]; if gy >= 0 then set(gx, gy, 1) end end
	else
		local rw = tr(w * 0.32)
		for gx = ix - rw, ix + rw do if top - 1 >= 0 then set(gx, top - 1, 2) end end
	end
	local function inm(gx, gy) return gx >= 0 and gy >= 0 and gx < GW and gy < GH and m[gy * GW + gx + 1] ~= 0 end
	for gy = 0, GH - 1 do
		for gx = 0, GW - 1 do
			local v = m[gy * GW + gx + 1]
			if v == 0 then
				if glow and (inm(gx - 1, gy) or inm(gx + 1, gy) or inm(gx, gy - 1) or inm(gx, gy + 1)) then PSet(c, ox + gx, oy + gy, 0xffe14d) end
			else
				local edge = not inm(gx - 1, gy) or not inm(gx + 1, gy) or not inm(gx, gy - 1) or not inm(gx, gy + 1)
				local col
				if v == 2 then col = edge and K.outline or K.rim
				elseif edge then col = K.outline
				else
					local rx, ry = (gx + 0.5 - xc) / a, (gy + 0.5 - yc) / b
					col = K.body
					if rx > 0.35 then col = K.shade end
					if rx < -0.25 and rx > -0.62 and ry < 0.3 and ry > -0.75 and ((gx + gy) % 3 ~= 0) then col = K.hi end
					if gy % 5 == 0 and abs(rx) < 0.5 and ((gx + G.idiv(gy, 5)) % 4 == 0) then col = K.shade end
				end
				PSet(c, ox + gx, oy + gy, col)
			end
		end
	end
	if not tied and fill > 0.04 then
		local n = fill > 0.5 and 3 or (fill > 0.2 and 2 or 1)
		for i = 1, n do FillR(c, ox + ix + BAG_OFF[i][1], oy + top + BAG_OFF[i][2], ox + ix + BAG_OFF[i][1] + 2, oy + top - 1, BAG_CAPS[i]) end
	end
	if G.xmas then   -- 聖誕帽
		local hx, hy = ox + ix, oy + top - (tied and 5 or 1)
		for k = 0, 6 do
			local l, r = hx - 4 + k, hx + 4 - G.idiv(k, 3)
			if k == 6 then r = l + 1 end
			FillR(c, l, hy - 2 - k, r + 1, hy - 1 - k, k == 0 and 0xa01818 or 0xd62828)
		end
		FillR(c, hx - 5, hy - 2, hx + 6, hy, 0xffffff)
		for x = hx - 5, hx + 5 do PSet(c, x, hy - 1, 0xdfe7ee) end
		FillR(c, hx + 2, hy - 10, hx + 4, hy - 8, 0xffffff)
	end
	return oy + top - (tied and 6 or 1) - (G.xmas and 9 or 0)
end

local BIN_TRI = { {0,-4},{-1,-3},{1,-3},{-2,-2},{2,-2},{-3,-1},{3,-1},{-3,0},{3,0},{-4,1},{4,1},{-4,2},{-3,2},{-2,2},{-1,2},{1,2},{2,2},{3,2},{4,2} }
function G.DrawBin(c, x0, x1, bottom, glow)
	local h = 20
	local top = bottom - h
	if glow then Frame(c, x0 - 2, top - 4, x1 + 2, bottom + 1, 0xffe14d) end
	for y = top + 3, bottom - 1 do
		local inset = G.idiv(y - top, 7)
		for x = x0 + inset, x1 - inset - 1 do
			local col = 0x2e9e4f
			if x == x0 + inset or x == x1 - inset - 1 or y == bottom - 1 then col = 0x0f3d1d
			elseif x < x0 + inset + 3 then col = 0x4fc46d
			elseif x > x1 - inset - 4 then col = 0x22803c end
			PSet(c, x, y, col)
		end
	end
	FillR(c, x0 - 1, top, x1 + 1, top + 3, 0x22803c)
	Frame(c, x0 - 1, top, x1 + 1, top + 3, 0x0f3d1d)
	FillR(c, G.idiv(x0 + x1, 2) - 2, top - 2, G.idiv(x0 + x1, 2) + 2, top, 0x0f3d1d)
	local cx, cy = G.idiv(x0 + x1, 2), top + 11
	for _, p in ipairs(BIN_TRI) do PSet(c, cx + p[1], cy + p[2], 0xffffff) end
end

-- ================================================================ 沙灘背景
G.bg = G.NewCanvas(LW, LH)
local rngState = 1
-- 跟 C++ 一樣的 xorshift32，背景每個像素都一樣
local function Rnd()
	local g = rngState
	g = bxor(g, lshift(g, 13))
	g = bxor(g, rshift(g, 17))
	g = bxor(g, lshift(g, 5))
	rngState = g
	return g
end
G.Rnd = Rnd
local BAYER = { [0] = 0, 0.5, 0.75, 0.25 }
G.customBg = false

G.THEMES = {
	[0] = { name = "白天", price = 0, skyTop = 0x4aa8f0, skyBot = 0xc4e9ff, seaTop = 0x2d78c4, seaBot = 0x5fc3e3, horizon = 0x2a6db5, wetTop = 0xcfa968, wetBot = 0xe9cb8f, sand = 0xf0d39a, sandDark = 0xe3c07f, sandLight = 0xf9e6bd, ripple = 0xd9b57a, cloud = 0xffffff, cloudShade = 0xdcedf9, shallow = 0x7fd6ea, foam = 0xffffff, sparkle = 0xffffff, palmDark = 0 },
	{ name = "夕陽", price = 300, skyTop = 0x4b3a8c, skyBot = 0xffa86a, seaTop = 0x3b4a86, seaBot = 0xd98a6e, horizon = 0x2d3570, wetTop = 0xb98a5c, wetBot = 0xd8a878, sand = 0xe8b888, sandDark = 0xd9a070, sandLight = 0xf5cfa0, ripple = 0xc99060, cloud = 0xffd2b8, cloudShade = 0xf0a890, shallow = 0xf0b090, foam = 0xfff0e0, sparkle = 0xffe0a0, palmDark = 0.3 },
	{ name = "夜晚", price = 500, skyTop = 0x050a1e, skyBot = 0x1f3166, seaTop = 0x0b1e44, seaBot = 0x1f4a7a, horizon = 0x081633, wetTop = 0x5d5646, wetBot = 0x7a705a, sand = 0x8f8366, sandDark = 0x7d7258, sandLight = 0xa69a7c, ripple = 0x7a6e54, cloud = 0x3a4870, cloudShade = 0x2c3858, shallow = 0x2e5f8a, foam = 0xbfd8ff, sparkle = 0x9fc0ff, palmDark = 0.55 },
}
G.themeIdx = 0

local PALM_ANGS = { 168, 140, 108, 72, 38, 8, -14, 196 }
local PALM_LENS = { 24, 22, 18, 19, 23, 26, 21, 19 }
local function DrawPalm(c, dk)
	local function P(x, y, col) PSet(c, x, y, Mix(col, 0x0a1020, dk)) end
	local bx, by, tx, ty = 9, 141, 0, 0
	for i = 0, 180 do
		local t = i / 180
		local x, y = bx + 3 * t + 11 * t * t, by - 86 * t
		local wdt = t < 0.5 and 4 or 3
		local seg = band(G.idiv(tr(y), 3), 1)
		for k = 0, wdt - 1 do
			local col = seg ~= 0 and 0x8b5a2b or 0x7a4c22
			if k == 0 then col = 0x5e3a1a end
			if k == wdt - 1 then col = seg ~= 0 and 0xa8743e or 0x996633 end
			P(tr(x) + k, tr(y), col)
		end
		tx, ty = x + 1.5, y
	end
	for f = 1, 8 do
		local a = PALM_ANGS[f] * 3.14159 / 180
		local dx, dy = cos(a), -sin(a) * 0.65
		for k = 0, tr(PALM_LENS[f]) - 1 do
			local x, y = tx + dx * k, ty + dy * k + 0.03 * k * k
			P(tr(x), tr(y), 0x2e7d32); P(tr(x), tr(y) + 1, 0x2e7d32)
			if k > 2 and (k % 2 == 0) then
				local ll = k < PALM_LENS[f] - 4 and 3 or 2
				for j = 1, ll do P(tr(x) - (dx > 0 and G.idiv(j, 2) or -G.idiv(j, 2)), tr(y) + 1 + j, j == ll and 0x7cc576 or 0x43a047) end
			end
		end
	end
	Disc(c, tx - 1.5, ty + 3, 1.8, Mix(0x6d4c2f, 0x0a1020, dk))
	Disc(c, tx + 2.0, ty + 3.5, 1.8, Mix(0x5a3d24, 0x0a1020, dk))
	Disc(c, tx + 0.3, ty + 5.5, 1.8, Mix(0x6d4c2f, 0x0a1020, dk))
end

local STARFISH = { {0,-2},{0,-1},{-2,0},{-1,0},{0,0},{1,0},{2,0},{-1,1},{1,1},{-2,2},{2,2} }
function G.GenBeach(theme)
	G.themeIdx = theme
	local T = G.THEMES[theme]
	local c = G.bg
	local p = c.p
	rngState = 20261208
	for y = 0, LH - 1 do
		for x = 0, LW - 1 do
			local d = BAYER[band(x, 1) + band(y, 1) * 2]
			local col
			if y < 42 then
				local t = y / 41
				col = Mix(T.skyTop, T.skyBot, floor(t * 6 + d) / 6)
			elseif y < 70 then
				local t = (y - 42) / 27
				col = Mix(T.seaTop, T.seaBot, floor(t * 5 + d) / 5)
				if y == 42 then col = T.horizon end
			elseif y < 78 then
				local t = (y - 70) / 7
				col = Mix(T.wetTop, T.wetBot, floor(t * 3 + d) / 3)
			else
				col = T.sand
				local r = Rnd() % 100
				if r < 9 then col = T.sandDark elseif r < 13 then col = T.sandLight end
			end
			p[y * LW + x + 1] = col
		end
	end
	if theme == 2 then   -- 星星 + 月亮
		for _ = 1, 70 do
			local x = Rnd() % LW
			local y = Rnd() % 38
			PSet(c, x, y, band(Rnd(), 3) ~= 0 and 0x8fa4d8 or 0xffffff)
		end
		Disc(c, 206, 26, 7, 0xf4f1d0)
		PSet(c, 203, 25, 0xd8d3a8); PSet(c, 205, 29, 0xd8d3a8); PSet(c, 208, 23, 0xd8d3a8); PSet(c, 209, 28, 0xd8d3a8)
		for y = 46, 67, 2 do
			local w = 3 + G.idiv(y - 46, 4)
			for k = -w, w, 2 do Blend(c, 206 + k + (y % 4), y, 0xf4f1d0, 0.35) end
		end
	elseif theme == 1 then   -- 夕陽沉到海平面
		for y = 24, 41 do
			for x = 110, 145 do
				local dx, dy = x + 0.5 - 128, y + 0.5 - 42
				local r = sqrt(dx * dx + dy * dy)
				if r < 12 then PSet(c, x, y, r < 9 and 0xffd27a or 0xff8a4a)
				elseif r < 16 and band(x + y, 1) ~= 0 then Blend(c, x, y, 0xffb070, 0.4) end
			end
		end
		for y = 44, 69, 2 do
			local w = 10 - G.idiv(y - 44, 4)
			for k = -w, w do if G.cmod(k + y, 3) ~= 0 then Blend(c, 128 + k, y, 0xffc070, 0.55) end end
		end
	else
		for y = 2, 33 do
			for x = 22, 57 do
				local dx, dy = x + 0.5 - 40, y + 0.5 - 17
				local r = sqrt(dx * dx + dy * dy)
				if r < 6.5 then PSet(c, x, y, 0xfff7c2)
				elseif r < 8.5 then PSet(c, x, y, 0xffe066)
				elseif r < 11 and band(x + y, 1) ~= 0 then Blend(c, x, y, 0xfff0a0, 0.35) end
			end
		end
	end
	for x = 168, 215 do
		local hgt = tr(6 * sin((x - 168) / 48 * 3.14159))
		for y = 42 - hgt, 41 do PSet(c, x, y, Mix(y == 42 - hgt and 0x4f9e66 or 0x3a7f52, T.skyTop, T.palmDark)) end
	end
	for _ = 1, 30 do
		local x = Rnd() % LW
		local y = 45 + Rnd() % 22
		local l = 2 + Rnd() % 4
		for k = 0, l - 1 do Blend(c, x + k, y, T.sparkle, 0.35) end
	end
	for y = 84, LH - 1, 7 do
		for x = 0, LW - 1 do
			local yy = y + G.lround(1.2 * sin(x * 0.09 + y))
			if (G.idiv(x, 2) % 5) ~= 0 then Blend(c, x, yy, T.ripple, 0.35) end
		end
	end
	for _ = 1, 8 do
		local x = 70 + Rnd() % 170
		local y = 82 + Rnd() % 55
		local a, b2, e = Mix(0xf6b8c6, 0x0a1020, T.palmDark), Mix(0xffffff, 0x0a1020, T.palmDark), Mix(0xe08aa0, 0x0a1020, T.palmDark)
		PSet(c, x, y, a); PSet(c, x + 1, y, b2); PSet(c, x + 2, y, a)
		PSet(c, x, y + 1, e); PSet(c, x + 1, y + 1, a); PSet(c, x + 2, y + 1, e)
	end
	for _ = 1, 2 do
		local x = 90 + Rnd() % 100
		local y = 90 + Rnd() % 40
		for _, q in ipairs(STARFISH) do PSet(c, x + q[1], y + q[2], Mix(0xff8a3d, 0x0a1020, T.palmDark)) end
	end
	DrawPalm(c, T.palmDark)
end

local CLOUD = { {0,0,5}, {6,-3,6}, {12,0,5}, {6,2,5}, {-4,2,3}, {16,2,3} }
function G.DrawCloud(c, cx, cy, s)
	local T = G.THEMES[G.themeIdx]
	for _, k in ipairs(CLOUD) do
		local x0, y0, r = cx + k[1] * s, cy + k[2] * s, k[3] * s
		for y = tr(y0 - r), tr(y0 + r) do
			if y < 41 then
				for x = tr(x0 - r), tr(x0 + r) do
					local dx, dy = x + 0.5 - x0, y + 0.5 - y0
					if dx * dx + dy * dy <= r * r then PSet(c, x, y, (y > cy + 3 * s) and T.cloudShade or T.cloud) end
				end
			end
		end
	end
end

return G
