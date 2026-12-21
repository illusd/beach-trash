--!nonstrict
--!native
-- 海灘撿瓶子：從 C++ core.h 移植（第 4 部分：所有畫面）
local G = require(script.Parent.Room)
local floor, max, min, abs, sin, cos, sqrt, fmod = math.floor, math.max, math.min, math.abs, math.sin, math.cos, math.sqrt, math.fmod
local band, bxor, rshift, lshift = bit32.band, bit32.bxor, bit32.rshift, bit32.lshift
local idiv, lround, tr = G.idiv, G.lround, G.tr
local WF = G.WF
local PSet, Blend, FillR, BlendR, Frame, Disc, Mix = G.PSet, G.Blend, G.FillR, G.BlendR, G.Frame, G.Disc, G.Mix
local Txt, TW, UIButton, UIIconButton, DrawSpr = G.Txt, G.TW, G.UIButton, G.UIIconButton, G.DrawSpr
local LW, LH = G.LW, G.LH
local F_SMALL, F_HUD, F_BIG, F_HUGE = G.F_SMALL, G.F_HUD, G.F_BIG, G.F_HUGE
local mul32 = G.mul32
local BAYER = { [0] = 0, 0.5, 0.75, 0.25 }

local function DrawWorld(c, t, frame, waves)
	table.move(G.bg.p, 1, LW * LH, 1, c.p)
	local now = G.Now()
	if not G.customBg then
		G.DrawCloud(c, fmod(120 + t * 1.2, LW + 60) - 30, 11, 1.0)
		G.DrawCloud(c, fmod(10 + t * 0.7, LW + 60) - 30, 25, 0.7)
		G.DrawCloud(c, fmod(210 + t * 0.9, LW + 60) - 30, 6, 0.6)
		local T = G.THEMES[G.themeIdx]
		for i = 0, 11 do
			local h = bxor(mul32(i, 2654435761), mul32(idiv(frame, 7), 40503))
			h = bxor(h, rshift(h, 15)); h = mul32(h, 2246822519); h = bxor(h, rshift(h, 13))
			local x = h % LW
			local y = 44 + rshift(h, 8) % 22
			local sp = T.sparkle
			if (idiv(frame, 3) + i) % 3 == 0 then PSet(c, x, y, sp); Blend(c, x - 1, y, sp, 0.4); Blend(c, x + 1, y, sp, 0.4) end
		end
		if waves then
			local tide = now < G.tideUntil and sin((G.tideUntil - now) / 1800 * 3.14159) * 7 or 0
			local shallow, foam = T.shallow, T.foam
			for x = 0, LW - 1 do
				local w = 1.6 * sin(t * 1.6 + x * 0.11) + 0.8 * sin(t * 0.9 - x * 0.04)
				local yw = 73 + lround(w + tide)
				for y = 66, yw - 1 do Blend(c, x, y, shallow, 0.8) end
				if ((x + idiv(frame, 2)) % 9) ~= 0 then PSet(c, x, yw - 1, foam) end
				Blend(c, x, yw, 0x8a6a3a, 0.18)
				local y2 = 62 + lround(1.2 * sin(t * 1.1 + x * 0.07 + 2))
				if ((idiv(x, 3) + idiv(frame, 5)) % 4) == 0 then Blend(c, x, y2, foam, 0.6) end
			end
		end
	end
end
G.DrawWorld = DrawWorld

-- 垃圾超多模式：一萬個垃圾每幀都畫太慢，改成「快取的沙灘圖層」
--   沙灘（第 MORE_ROW 行以下）連同垃圾先畫在備用圖層上，每幀只畫一部分（約 300 個），畫完一輪才換上來
--   每幀用 table.move 把整塊沙灘複製到畫面（引擎內建，很快）；重疊得很密，所以最多挑約 1500 個來畫就看起來滿滿的
local MORE_ROW = 85
local MORE_PER_FRAME, MORE_DRAW_MAX = 300, 1500
local moreFront, moreBack, moreList, moreIdx, moreStep = nil, nil, nil, 0, 1
local function MoreTrash(c)
	local W = LW
	local first, count = MORE_ROW * W + 1, (G.LH - MORE_ROW) * W
	if not moreBack then
		moreBack = G.NewCanvas(LW, G.LH); moreFront = G.NewCanvas(LW, G.LH)
		table.move(G.bg.p, first, first + count - 1, first, moreFront.p)
	end
	if not moreList then   -- 開始畫新的一輪：先鋪上乾淨的沙灘
		table.move(G.bg.p, first, first + count - 1, first, moreBack.p)
		moreList = table.clone(G.trash); moreIdx = 1
		moreStep = max(1, math.ceil(#moreList / MORE_DRAW_MAX))
	end
	local drawn = 0
	while moreIdx <= #moreList and drawn < MORE_PER_FRAME do
		local t = moreList[moreIdx]
		moreIdx = moreIdx + moreStep
		local s = G.TD[t.type].spr
		local w, h = G.SprW(s, t.lying), G.SprH(s, t.lying)
		if t.y + h > MORE_ROW then
			for x = 1, w do Blend(moreBack, t.x + x, t.y + h, 0x6b4a1e, 0.35) end
			DrawSpr(moreBack, s, t.x, t.y, t.lying, t.flip)
			drawn = drawn + 1
		end
	end
	if moreIdx > #moreList then moreFront, moreBack = moreBack, moreFront; moreList = nil end
	table.move(moreFront.p, first, first + count - 1, first, c.p)
	-- 快要流進海裡、在快取上面那一小段的垃圾直接畫
	local step = max(1, math.ceil(#G.trash / MORE_DRAW_MAX))
	for i = 1, #G.trash, step do
		local t = G.trash[i]
		if t.y >= MORE_ROW then break end   -- 清單照深度排好，後面都在沙灘上
		local s = G.TD[t.type].spr
		DrawSpr(c, s, t.x, t.y, t.lying, t.flip)
	end
end

local function DrawTrashLayer(c, frame)
	local now = G.Now()
	local golden = now < G.goldenUntil and G.mode == G.GM_CASUAL and G.scene == G.SC_PLAY
	if G.xmas then
		for k = 0, 45 do
			local sx, sy, w = (k * 71 + 13) % LW, 68 + (k * 37) % 72, 2 + k % 3
			for d = 0, w - 1 do Blend(c, sx + d, sy, 0xffffff, 0.55) end
			Blend(c, sx + 1, sy - 1, 0xffffff, 0.35)
		end
	end
	local blink = (idiv(now, 220) % 2) == 1
	local life = G.DriftMs()
	local list = G.trash
	if G.MoreOn() and #list > 400 then MoreTrash(c); list = {} end
	for idx, t in ipairs(list) do
		local i = idx - 1
		local s = G.TD[t.type].spr
		local w, h = G.SprW(s, t.lying), G.SprH(s, t.lying)
		for x = 1, w do Blend(c, t.x + x, t.y + h, 0x6b4a1e, 0.35) end
		local warn = G.scene == G.SC_PLAY and G.mode ~= G.GM_SURV and t.age + 15000 > life and blink
		DrawSpr(c, s, t.x, t.y, t.lying, t.flip, 1, warn and 0xff2020 or 0xffd23a, warn and 0.5 or (golden and 0.3 or 0))
		if (G.TD[t.type].rare or golden) and ((idiv(frame, 4) + i * 3) % 9) == 0 then
			local sx, sy = t.x + (i * 7) % max(1, w), t.y + (i * 5) % max(1, h)
			PSet(c, sx, sy - 1, 0xffffff); PSet(c, sx - 1, sy, 0xffffff); PSet(c, sx + 1, sy, 0xffffff); PSet(c, sx, sy + 1, 0xffffff)
		end
	end
	if G.scene == G.SC_PLAY and G.mode == G.GM_CASUAL then
		for _, p in ipairs(G.specials) do
			local vis, fx, fy = G.SpecialPos(p, now)
			if vis then
				local x, y = tr(fx), tr(fy)
				if p.kind == G.SPC_DOLPHIN then
					DrawSpr(c, G.SP_DOLPHIN, x, y, false, p.dir < 0)
					local u = fmod(now - p.t0, 1600) / 1600
					if u < 0.2 or u > 0.8 then for k = -3, 3 do PSet(c, x + 6 + k * 2, 59 - band(k, 1), 0xffffff) end end
				elseif p.kind == G.SPC_STAR then
					for k = 1, 15 do Blend(c, x + k, y - idiv(k * 2, 5), 0xfff3b0, 1 - k / 16) end
					FillR(c, x - 1, y - 1, x + 2, y + 2, 0xfff6c8)
					PSet(c, x, y - 2, 0xffffff); PSet(c, x, y + 2, 0xffffff); PSet(c, x - 2, y, 0xffffff); PSet(c, x + 2, y, 0xffffff)
				else
					local sp = p.kind == G.SPC_BARREL and G.SP_BARREL or G.SP_GIFT
					local sh = 0
					if p.kind == G.SPC_BARREL and (now - p.t0) % 600 < 80 and p.hits > 0 then sh = (idiv(now, 40) % 2 == 1) and 1 or -1 end
					for k = 0, sp.w - 1 do Blend(c, x + k, y + sp.h, 0x6b4a1e, 0.35) end
					DrawSpr(c, sp, x + sh, y)
					if p.kind == G.SPC_BARREL and p.hits > 0 then
						for k = 0, 7 do PSet(c, x - 3 + k * 2, y - 3, k < p.hits and 0xffd23a or 0x45526a) end
					end
					if band(idiv(frame, 5), 7) == 0 then PSet(c, x + sp.w, y - 1, 0xffffff); PSet(c, x + sp.w - 1, y - 2, 0xffffff) end
				end
			end
		end
	end
	local tre = G.treasure
	if tre.on and G.scene == G.SC_PLAY and G.mode == G.GM_CASUAL then
		local x, y, k = tr(tre.x), tr(tre.y), min(4, tre.hits)
		for d = -k, k do for e = 0, idiv(k, 2) do Blend(c, x + d, y + 3 + e, 0x8a6a3a, 0.5) end end
		local xc = (idiv(now, 300) % 2 == 1) and 0xd62828 or 0xff5a5a
		for d = -2, 2 do PSet(c, x + d, y + d, xc); PSet(c, x + d, y - d, xc); PSet(c, x + d + 1, y + d, xc); PSet(c, x + d + 1, y - d, xc) end
		if band(idiv(frame, 5), 3) == 0 then PSet(c, x + 4, y - 5, 0xffffff); PSet(c, x + 3, y - 4, 0xffffff); PSet(c, x + 5, y - 4, 0xffffff) end
	end
	local tu = G.turtle
	if tu.on and G.scene == G.SC_PLAY and G.mode == G.GM_CASUAL then
		local tx, ty = tr(tu.x), tr(tu.y) - 4
		DrawSpr(c, G.SP_TURTLE[band(idiv(frame, 6), 1)], tx, ty)
		if tu.stuckMs > 0 then
			local bc = (idiv(now, 250) % 2 == 1) and 0xff5a5a or 0xffffff
			FillR(c, tx + 8, ty - 6, tx + 9, ty - 2, bc); PSet(c, tx + 8, ty - 1, bc)
		end
	end
	for _, cr in ipairs(G.crabs) do
		for x = 1, 10 do Blend(c, tr(cr.x) + x, tr(cr.y) + 7, 0x6b4a1e, 0.3) end
		DrawSpr(c, G.SP_CRAB[band(idiv(frame, cr.flee and 2 or 5), 1)], tr(cr.x), tr(cr.y))
	end
	local a = G.aunt
	if a.on and G.AuntieOn() and G.mode == G.GM_CASUAL and (G.scene == G.SC_PLAY or G.scene == G.SC_TITLE) then
		local ax, ay = tr(a.x), tr(a.y)
		for x = -4, 4 do Blend(c, ax + x, ay, 0x6b4a1e, 0.35) end
		local fr = now < a.busyUntil and 1 or (a.moving and idiv(now, 160) % 2 or 0)
		DrawSpr(c, G.SP_AUNTIE[fr], ax - 6, ay - 16, false, a.flip)
	end
end
G.DrawTrashLayer = DrawTrashLayer

local function DrawSnow(c)
	if not G.xmas then return end
	local t = G.Now() / 1000
	for k = 0, 59 do
		local sp = 8 + (k % 4) * 4
		local y = tr(fmod(k * 29 + t * sp, LH + 4)) - 2
		local x = tr(fmod(k * 53 + sin(t * 0.8 + k) * 4 + t * 3, LW))
		PSet(c, x, y, 0xffffff)
		if k % 3 == 0 then Blend(c, x + 1, y, 0xffffff, 0.6); Blend(c, x, y + 1, 0xffffff, 0.6) end
	end
end
local function DrawFX(c)
	DrawSnow(c)
	local now = G.Now()
	for _, p in ipairs(G.parts) do
		local a = 1 - (now - p.t0) / p.life
		if a > 0.6 then PSet(c, tr(p.x), tr(p.y), p.col) else Blend(c, tr(p.x), tr(p.y), p.col, a / 0.6) end
	end
	for _, g in ipairs(G.gulls) do
		DrawSpr(c, G.SP_GULL[idiv(now, 180) % 2], tr(g.x), tr(g.y + sin(now / 300 + g.born) * 2), false, g.dir < 0)
	end
	for _, f in ipairs(G.floats) do
		local u = (now - f.t0) / 1300
		local y = f.y - u * 14
		local w = G.MeasureW(f.font, f.s) + 4
		Txt(f.x - w / 2, y - 6, f.x + w / 2, y + 6, f.s, f.col, f.font)
	end
end

local function TopBar(c, shopBtn)
	local S = G.S
	G.Panel(c, 0, 0, LW, 14, 0.55)
	DrawSpr(c, G.SP_COIN, 3, 3)
	local m = WF("$ %d", S.money)
	local mw = TW(F_HUD, m)
	Txt(13, 0, 13 + mw + 2, 14, m, 0xffe25a, F_HUD, 1)
	local lx = 13 + mw + 8
	local lv = WF("Lv.%d", S.level)
	local lw = TW(F_SMALL, lv)
	Txt(lx, 0, lx + lw + 2, 14, lv, 0xa0e8ff, F_SMALL, 1)
	local bx, bw = lx + lw + 4, 34
	FillR(c, bx, 5, bx + bw, 9, 0x0b1220)
	local fillw = tr(bw * S.xp / G.XpNeed(S.level))
	FillR(c, bx, 5, bx + fillw, 9, 0x4fc3f7)
	for x = bx, bx + fillw - 1 do PSet(c, x, 5, 0xa0e8ff) end
	Frame(c, bx - 1, 4, bx + bw + 1, 10, 0x0e1620)
	Txt(bx + bw + 5, 0, bx + bw + 50, 14, G.TitleFor(S.level), 0xffd23a, F_SMALL, 1)
	local r = LW - 2
	UIIconButton(c, r - 14, 1, r, 13, 0, G.B_MENU, 0x45526a); r = r - 16
	if G.scene == G.SC_PLAY then UIIconButton(c, r - 14, 1, r, 13, 5, G.B_PAUSE, 0x3a7bd5); r = r - 16 end
	if shopBtn then
		local w = TW(F_SMALL, "商店") + 10
		UIButton(c, r - w, 1, r, 13, "商店", G.B_SHOP, 0xe08a1e); r = r - w - 2
	end
end
local function BottomMsg(c, msg, col, cx)
	local tw = TW(F_SMALL, msg) + 10
	local l = max(2, cx - idiv(tw, 2))
	local r = min(LW - 2, l + tw)
	G.Panel(c, l, LH - 15, r, LH - 3)
	Txt(l, LH - 15, r, LH - 3, msg, col, F_SMALL)
end
local function Tooltip(c)
	if G.scene ~= G.SC_PLAY or G.ov ~= G.OV_NONE or G.drag ~= G.DR_NONE or not G.mouseIn then return end
	local i = G.HitTrash(G.mx, G.my)
	if i < 1 then return end
	local d = G.TD[G.trash[i].type]
	local golden = G.Now() < G.goldenUntil and G.mode == G.GM_CASUAL
	local s = G.mode == G.GM_SORT and d.name or (d.name .. WF("  $%d", d.value * (golden and 2 or 1)))
	local w = TW(F_SMALL, s) + 8
	local x = min(tr(G.mx) + 6, LW - w - 2)
	local y = max(16, tr(G.my) - 14)
	G.Panel(c, x, y, x + w, y + 11, 0.75)
	Txt(x, y, x + w, y + 11, s, d.rare and 0xffe25a or 0xffffff, F_SMALL)
end

local STEPS = { [0] = "鋪沙灘中", "倒海水中", "撒垃圾中", "叫醒螃蟹中", "準備好了！" }
local TIPS = { [0] = "小提示：垃圾 2 分鐘沒撿會流進海裡扣錢！", "小提示：海鷗飛過時點牠，會送你錢", "小提示：袋子不用裝滿也能丟，但滿袋多 20%", "小提示：每天都有 3 個每日任務" }
local loadBg = nil
local function RenderLoading(c, now)
	local e = min(1, (now - G.loadT0) / G.LOAD_MS)
	local p = e < 0.85 and e / 0.85 or 1
	p = 1 - (1 - p) * (1 - p)
	if not loadBg then   -- 漸層背景只算一次
		loadBg = table.create(LW * LH, 0)
		for y = 0, LH - 1 do
			local t = y / LH
			for x = 0, LW - 1 do
				local q = floor(t * 8 + BAYER[band(x, 1) + band(y, 1) * 2]) / 8
				loadBg[y * LW + x + 1] = Mix(0x0d1b2a, 0x1f4e79, q)
			end
		end
	end
	table.move(loadBg, 1, LW * LH, 1, c.p)
	for i = 0, 39 do
		local x, y = (i * 73) % LW, (i * 37) % 60
		if (idiv(now, 250) + i) % 5 ~= 0 then PSet(c, x, y, 0xcfe8ff) end
	end
	local t = now / 1000
	for x = 0, LW - 1 do
		local y0 = 122 + lround(2 * sin(t * 2 + x * 0.08))
		for y = y0, LH - 1 do PSet(c, x, y, y == y0 and 0xbfeaf7 or Mix(0x2d78c4, 0x0d3b66, (y - y0) / 20)) end
	end
	-- 瓶子裝水動畫
	local s = G.TD[0].spr
	local k = 4
	local bx, by = LW / 2 - s.w * k / 2, 46
	local level = tr((1 - p) * s.h * k)
	for y = 0, s.h * k - 1 do
		for x = 0, s.w * k - 1 do
			local v = G.SprPx(s, false, false, floor(x / k), floor(y / k))
			if v then
				if y < level then
					local gr = floor((rshift(v, 16) % 256 + rshift(v, 8) % 256 + v % 256) / 3)
					v = Mix(v, gr * 0x010101, 0.7); v = Mix(v, 0x0d1b2a, 0.35)
				elseif v == 0xbfeaf7 or v == 0xffffff then
					v = (y - level < 2) and 0xe6fbff or 0x4fb3e8
				end
				PSet(c, bx + x, by + y, v)
			end
		end
	end
	local px0, px1, py = 64, 192, 108
	FillR(c, px0, py, px1, py + 6, 0x0b1220)
	local fw = tr((px1 - px0) * p)
	for x = px0, px0 + fw - 1 do
		for y = py, py + 5 do
			PSet(c, x, y, (G.cmod(idiv(x - tr(t * 20), 3) + y, 4) < 2) and 0x4fc3f7 or 0x2a9fd6)
		end
	end
	Frame(c, px0 - 1, py - 1, px1 + 1, py + 7, 0xffd23a)
	Txt(0, 10, LW, 32, "海灘撿瓶子", 0xffe25a, F_HUGE)
	Txt(0, 31, LW, 42, "BEACH CLEANUP", 0xa0e8ff, F_SMALL)
	local si = min(4, tr(p * 5))
	local dots = string.rep(".", 1 + idiv(now, 300) % 3)
	Txt(0, 115, LW, 125, WF("%d%%  ", tr(p * 100)) .. STEPS[si] .. (si < 4 and dots or ""), 0xffffff, F_SMALL)
	Txt(0, 130, LW, 141, TIPS[idiv(now, 1300) % 4], 0xcfe8ff, F_SMALL)
end

local function ModeCard(c, x0, y0, x1, y1, id, name, d1, d2, best, accent, icon)
	local hov = G.Hover(x0, y0, x1, y1)
	local prs = hov and G.pressBtn == id
	local d = prs and 1 or 0
	FillR(c, x0, y0 + d, x1, y1 + d, hov and Mix(0x1c2541, accent, 0.25) or 0x1c2541)
	Frame(c, x0, y0 + d, x1, y1 + d, 0x0b0f1c)
	Frame(c, x0 + 1, y0 + 1 + d, x1 - 1, y1 - 1 + d, hov and 0xffe14d or accent)
	FillR(c, x0 + 2, y0 + 2 + d, x1 - 2, y0 + 5 + d, accent)
	local cx = idiv(x0 + x1, 2)
	if icon == 0 then DrawSpr(c, G.TD[0].spr, cx - 6, y0 + 8 + d, false, false, 2)
	elseif icon == 3 then
		for i = 0, 2 do
			local bc = G.CAT_COL[i]
			FillR(c, cx - 13 + i * 9, y0 + 14 + d, cx - 6 + i * 9, y0 + 28 + d, bc)
			FillR(c, cx - 14 + i * 9, y0 + 12 + d, cx - 5 + i * 9, y0 + 14 + d, Mix(bc, 0, 0.3))
		end
	elseif icon == 1 then -- 時鐘
		Disc(c, cx, y0 + 21 + d, 9, 0xffffff); Disc(c, cx, y0 + 21 + d, 7.5, 0xfff4dc)
		for k = 0, 5 do PSet(c, cx, y0 + 21 + d - k, 0x222222) end
		for k = 0, 3 do PSet(c, cx + k, y0 + 21 + d, 0xd62828) end
	else DrawSpr(c, G.TD[G.T_TIRE].spr, cx - 10, y0 + 11 + d, false, false, 2) end
	Txt(x0, y0 + 33 + d, x1, y0 + 45 + d, name, 0xffffff, F_HUD)
	Txt(x0, y0 + 45 + d, x1, y0 + 53 + d, d1, 0xcfe8ff, F_SMALL)
	Txt(x0, y0 + 53 + d, x1, y0 + 61 + d, d2, 0xcfe8ff, F_SMALL)
	Txt(x0, y0 + 62 + d, x1, y0 + 71 + d, best, 0xffe25a, F_SMALL)
	table.insert(G.btns, { x0 = x0, y0 = y0, x1 = x1, y1 = y1, id = id })
end
local function RenderTitle(c, t, frame)
	local S = G.S
	DrawWorld(c, t, frame, true)
	DrawTrashLayer(c, frame)
	DrawSnow(c)
	BlendR(c, 0, 0, LW, LH, 0x07101c, 0.45)
	TopBar(c, true)
	Txt(0, 15, LW, 36, "海灘撿瓶子", 0xffe25a, F_HUGE)
	if G.globalTotal >= 0 then
		local v = G.globalTotal + S.globalPend
		local goal = G.NextGoal(v)
		Txt(0, 33, LW, 42, "全球玩家一起撿了 " .. G.Commas(v) .. " 個垃圾　目標 " .. G.Commas(goal), 0xcfe8ff, F_SMALL)
		local bw2 = 120
		local bx2 = idiv(LW - bw2, 2)
		local prev = 0
		local p = 1000
		while p < goal do
			for _, m in ipairs({ 1, 2, 5 }) do if p * m < goal then prev = p * m end end
			p = p * 10
		end
		local fw = tr(bw2 * (v - prev) / max(1, goal - prev))
		FillR(c, bx2, 42, bx2 + bw2, 45, 0x0b1220); FillR(c, bx2, 42, bx2 + max(0, min(bw2, fw)), 45, 0x2e9e4f); Frame(c, bx2 - 1, 41, bx2 + bw2 + 1, 46, 0x0e1620)
	else
		Txt(0, 34, LW, 44, G.xmas and "聖誕快樂！沙灘下雪了，還會沖上聖誕禮物" or "把沙灘撿乾淨，順便賺點零用錢！", 0xffffff, F_SMALL)
	end
	local cw, gap = 58, 4
	local x = idiv(LW - cw * 4 - gap * 3, 2)
	local y0, y1 = 47, 120
	ModeCard(c, x, y0, x + cw, y1, G.B_M_CASUAL, "休閒模式", "裝袋換錢", "別讓垃圾漂回海", WF("沙灘上 %d 個", #G.trash), 0x2e9e4f, 0)
	x = x + cw + gap
	ModeCard(c, x, y0, x + cw, y1, G.B_M_TA, "限時挑戰", "60 秒狂撿", "連擊越高越多", WF("最高 %d 分", S.bestTA), 0xe08a1e, 1)
	x = x + cw + gap
	ModeCard(c, x, y0, x + cw, y1, G.B_M_SORT, "分類挑戰", "丟進對的桶子", "分錯會扣分", WF("最高 %d 分", S.bestSort), 0x1e9aa8, 3)
	x = x + cw + gap
	ModeCard(c, x, y0, x + cw, y1, G.B_M_SURV, "生存模式", "垃圾越來越快", "滿 50 個就輸", WF("最久 %d 秒", S.bestSurvSec), 0xd64545, 2)
	if G.WheelReady() then
		local wc = (idiv(G.Now(), 400) % 2 == 1) and 0xd4a017 or 0xe08a1e
		UIButton(c, 3, 16, 58, 28, "今日轉盤！", G.B_WHEEL, wc)
	end
	if G.InRoom() then UIButton(c, LW - 58, 16, LW - 3, 28, "回到房間", G.B_ROOM_RETURN, idiv(G.Now(), 500) % 2 == 1 and 0x9a6ce0 or 0x7a5cd6)
	else UIButton(c, LW - 58, 16, LW - 3, 28, "多人房間", G.B_ROOM, 0x7a5cd6) end
	local bw = 38
	local bx = idiv(LW - bw * 6 - 15, 2)
	G.EnsureQuests()
	local qleft = 3 - (band(S.qDone, 1) + band(rshift(S.qDone, 1), 1) + band(rshift(S.qDone, 2), 1))
	UIButton(c, bx, 125, bx + bw, 139, "商店", G.B_SHOP, 0xe08a1e); bx = bx + bw + 3
	UIButton(c, bx, 125, bx + bw, 139, qleft > 0 and WF("任務 %d", qleft) or "任務", G.B_QUESTS, 0x2e9e4f); bx = bx + bw + 3
	UIButton(c, bx, 125, bx + bw, 139, WF("圖鑑%d", G.BookCount()), G.B_BOOK, 0x1e9aa8); bx = bx + bw + 3
	UIButton(c, bx, 125, bx + bw, 139, "成就", G.B_STATS, 0x7a5cd6); bx = bx + bw + 3
	UIButton(c, bx, 125, bx + bw, 139, "排行", G.B_RANK, 0xd64545); bx = bx + bw + 3
	UIButton(c, bx, 125, bx + bw, 139, "說明", G.B_HELP, 0x3a7bd5)
end

local SORT_EX = { [0] = 0, 1, 4, 7 }
local function RenderPlay(c, t, frame)
	local S = G.S
	local now = G.Now()
	DrawWorld(c, t, frame, true)
	local storm = now < G.stormUntil and G.mode == G.GM_CASUAL
	if storm then BlendR(c, 0, 0, LW, LH, 0x1a2438, 0.3) end
	DrawTrashLayer(c, frame)
	if storm then
		for i = 0, 79 do
			local x = (i * 37 + frame * 2) % (LW + 30) - 15
			local y = (i * 53 + frame * 7) % LH
			for k = 0, 3 do Blend(c, x - k, y + k * 2, 0xbfd8ff, 0.55) end
		end
	end
	local msg, msgCol = "", 0xffffff
	if G.mode == G.GM_CASUAL then
		G.DrawBin(c, G.BIN_X0, G.BIN_X1, G.BIN_BOTTOM, G.drag == G.DR_BAG_GAME and G.OverGameBin(G.mx, G.my))
		local full = S.hasBag and S.bagCount >= S.capacity
		if S.hasBag and G.drag ~= G.DR_BAG_GAME then
			local fill = S.bagCount / S.capacity
			local wob = 0
			if full then
				local ph = idiv(now, 100) % 25
				if ph < 4 then wob = (ph % 2 == 1) and 1 or -1 end
			end
			if now - G.bagShakeT < 160 then wob = (idiv(now, 40) % 2 == 1) and 1 or -1 end
			for x = G.BAG_CX - 12, G.BAG_CX + 12 do Blend(c, x, G.BAG_BOTTOM, 0x6b4a1e, 0.35) end
			G.bagTop = G.DrawBag(c, G.BAG_CX, G.BAG_BOTTOM, fill, full, false, wob)
		elseif not S.hasBag then
			local x0, x1, y0, y1 = G.BAG_CX - 13, G.BAG_CX + 13, G.BAG_BOTTOM - 26, G.BAG_BOTTOM
			for x = x0, x1 - 1 do
				if idiv(x + idiv(frame, 4), 2) % 2 == 0 then Blend(c, x, y0, 0xffffff, 0.8); Blend(c, x, y1 - 1, 0xffffff, 0.8) end
			end
			for y = y0, y1 - 1 do
				if idiv(y + idiv(frame, 4), 2) % 2 == 0 then Blend(c, x0, y, 0xffffff, 0.8); Blend(c, x1 - 1, y, 0xffffff, 0.8) end
			end
			G.bagTop = y0
		end
		local i = 1
		while i <= #G.flies do
			local f = G.flies[i]
			local u = (now - f.t0) / 350
			if u >= 1 then
				table.remove(G.flies, i); G.bagShakeT = now
			else
				local e = u * u * (3 - 2 * u)
				local tx, ty = G.BAG_CX, G.bagTop + 3
				local x = f.sx + (tx - f.sx) * e
				local y = f.sy + (ty - f.sy) * e - sin(u * 3.14159) * 24
				local s = G.TD[f.type].spr
				DrawSpr(c, s, tr(x - G.SprW(s, f.lying) / 2), tr(y - G.SprH(s, f.lying) / 2), f.lying, f.flip)
				i = i + 1
			end
		end
		DrawFX(c)
		if G.drag == G.DR_BAG_GAME then G.DrawBag(c, tr(G.dragX), tr(G.dragY) + 12, S.bagCount / S.capacity, true, G.OverGameBin(G.mx, G.my), 0) end
		TopBar(c, true)
		-- 沙灘數量
		local bc = WF("沙灘 %d/%d", #G.trash, G.BeachMax())
		local bw = TW(F_SMALL, bc) + 8
		G.Panel(c, 2, 16, 2 + bw, 26)
		Txt(2, 16, 2 + bw, 26, bc, #G.trash >= G.BeachMax() and 0xff8080 or 0xffffff, F_SMALL)
		local by = 16
		local function banner(gs, c1, c2)
			local gw = TW(F_SMALL, gs) + 10
			local gx = idiv(LW - gw, 2)
			FillR(c, gx, by, gx + gw, by + 11, (idiv(now, 250) % 2 == 1) and c1 or c2)
			Frame(c, gx, by, gx + gw, by + 11, 0x0e1620)
			Txt(gx, by, gx + gw, by + 11, gs, 0xffffff, F_SMALL)
			by = by + 12
		end
		if now < G.goldenUntil then banner(WF("黃金時刻 x2　%d 秒", floor((G.goldenUntil - now) / 1000) + 1), 0xb8860b, 0xd4a017) end
		if now < G.stormUntil then banner(WF("暴風雨 漂流 x2　%d 秒", floor((G.stormUntil - now) / 1000) + 1), 0x34507a, 0x4a6a9a) end
		if now < G.feverUntil then banner(WF("狂熱時間 x2　%d 秒", floor((G.feverUntil - now) / 1000) + 1), 0xb03a3a, 0xe0603a) end
		if G.AuntieOn() then banner("打掃阿姨工作中　" .. G.MinSec(G.AuntieLeft()), 0x7a3f8a, 0x9a55aa) end
		if G.turtle.on then
			banner(G.turtle.stuckMs > 0 and WF("小海龜被擋住了！%d 秒", tr(12 - G.turtle.stuckMs / 1000)) or "小海龜回家中", 0x2e7d32, 0x3f9f45)
		end
		if G.combo >= 3 and now - G.lastPickT < 1300 then
			Txt(0, by + 1, LW, by + 14, WF("%d 連擊！", G.combo), (idiv(now, 120) % 2 == 1) and 0xffe25a or 0xff9a1f, F_BIG)
		end
		-- 袋子資訊
		local cnt = S.hasBag and WF("%d/%d  $%d", S.bagCount, S.capacity, S.bagValue) or "沒有袋子"
		if G.drag ~= G.DR_BAG_GAME then
			local cw = TW(F_SMALL, cnt) + 6
			local cl = min(G.BAG_CX - idiv(cw, 2), LW - 2 - cw)
			local ct = G.bagTop - 12
			G.Panel(c, cl, ct, cl + cw, ct + 10)
			local cc = full and ((idiv(now, 300) % 2 == 1) and 0xff5a5a or 0xffe25a) or (S.hasBag and 0xffffff or 0xb4e6ff)
			Txt(cl, ct, cl + cw, ct + 10, cnt, cc, F_SMALL)
		end
		if not S.hasBag then UIButton(c, G.BAG_CX - 17, G.BAG_BOTTOM - 20, G.BAG_CX + 17, G.BAG_BOTTOM - 5, "拿袋子", G.B_GETBAG, 0x2e9e4f) end
		if now < G.toastUntil then msg = G.toast
		elseif full then
			msg = "裝滿了！把袋子拖進綠色回收桶"
			msgCol = (idiv(now, 400) % 2 == 1) and 0xffe25a or 0xffffff
		end
		if msg ~= "" then BottomMsg(c, msg, msgCol, 100) end
	else
		if G.mode == G.GM_SORT then
			local hb = G.holding and G.SortBinAt(G.mx, G.my) or -1
			for i = 0, 3 do
				local bx, w, top = 14 + i * 58, 50, 112
				local col = G.CAT_COL[i]
				if hb == i then Frame(c, bx - 2, top - 2, bx + w + 2, 143, 0xffe14d) end
				FillR(c, bx, top + 4, bx + w, 142, col)
				for x = bx, bx + w - 1 do PSet(c, x, top + 5, Mix(col, 0xffffff, 0.35)); PSet(c, x, 141, Mix(col, 0, 0.4)) end
				FillR(c, bx - 2, top, bx + w + 2, top + 5, Mix(col, 0, 0.25))
				Frame(c, bx - 2, top, bx + w + 2, top + 5, 0x0e1620); Frame(c, bx, top + 4, bx + w, 143, 0x0e1620)
				Txt(bx, top + 6, bx + w, top + 20, G.CAT_NAME[i], 0xffffff, F_HUD)
				local es = G.TD[SORT_EX[i]].spr
				DrawSpr(c, es, bx + idiv(w, 2) - idiv(G.SprW(es, true), 2), top + 21, true)
			end
			if G.holding then
				local h0 = G.held
				local sp = G.TD[h0.type].spr
				local w, h = G.SprW(sp, h0.lying), G.SprH(sp, h0.lying)
				if G.holdSel then
					Frame(c, h0.x - 2, h0.y - 2, h0.x + w + 2, h0.y + h + 2, (idiv(G.Now(), 200) % 2 == 1) and 0xffe14d or 0xffffff)
					DrawSpr(c, sp, h0.x, h0.y, h0.lying, h0.flip)
				else
					DrawSpr(c, sp, tr(G.heldX) - idiv(w, 2), tr(G.heldY) - idiv(h, 2), h0.lying, h0.flip, 1)
				end
			end
		end
		DrawFX(c)
		if now < G.feverUntil then
			local fc = (idiv(now, 150) % 2 == 1) and 0xff5a3a or 0xffd23a
			Frame(c, 0, 0, LW, LH, fc); Frame(c, 1, 1, LW - 1, LH - 1, fc)
		end
		G.Panel(c, 0, 0, LW, 15, 0.55)
		Txt(4, 0, 100, 15, WF("分數 %d", G.score), 0xffe25a, F_HUD, 1)
		local mid, midCol = "", 0xffffff
		if G.mode == G.GM_TA or G.mode == G.GM_SORT then   -- 限時、分類都是倒數 60 秒
			local left = floor((G.TA_MS - min(G.runT, G.TA_MS) + 999) / 1000)
			mid = WF("%d 秒", left)
			if left <= 10 then midCol = (idiv(now, 250) % 2 == 1) and 0xff5a5a or 0xffffff end
		else
			mid = WF("%d 秒", floor(G.runT / 1000))
		end
		Txt(0, -1, LW, 16, mid, midCol, F_BIG)
		local r = LW - 2
		local pw = TW(F_SMALL, "暫停") + 10
		UIButton(c, r - pw, 1, r, 14, "暫停", G.B_PAUSE, 0x3a7bd5)
		if G.mode == G.GM_SURV then   -- 危險條
			local n = #G.trash
			local f = n / G.BEACH_MAX
			FillR(c, 60, 17, 196, 22, 0x0b1220)
			local col = f < 0.6 and 0x4fc46d or (f < 0.85 and 0xffb020 or ((idiv(now, 200) % 2 == 1) and 0xff3030 or 0xff8080))
			FillR(c, 60, 17, 60 + tr(136 * f), 22, col)
			Frame(c, 59, 16, 197, 23, 0x0e1620)
			Txt(0, 22, LW, 31, WF("沙灘垃圾 %d/50", n), 0xffffff, F_SMALL)
		end
		if now < G.feverUntil then
			Txt(0, 15, LW, 27, WF("狂熱時間 x2　%d 秒", floor((G.feverUntil - now) / 1000) + 1), (idiv(now, 200) % 2 == 1) and 0xff7a3a or 0xffe25a, F_HUD)
		end
		if G.combo >= 3 and now - G.lastPickT < 1300 then
			Txt(0, 30, LW, 43, G.mode == G.GM_SORT and WF("%d 連續正確！", G.combo) or WF("%d 連擊！ x%.1f", G.combo, 1 + G.combo / 10), 0xffe25a, F_HUD)
		end
		if G.mode == G.GM_SORT then Txt(160, 0, 205, 15, WF("對 %d／錯 %d", G.sortRight, G.sortWrong), 0xcfe8ff, F_SMALL, 1) end
		if now < G.toastUntil then
			if G.mode == G.GM_SORT then
				local tw = TW(F_SMALL, G.toast) + 10
				local l = max(2, idiv(LW, 2) - idiv(tw, 2))
				G.Panel(c, l, 96, l + tw, 108)
				Txt(l, 96, l + tw, 108, G.toast, 0xffffff, F_SMALL)
			else
				BottomMsg(c, G.toast, 0xffffff, idiv(LW, 2))
			end
		end
	end
	Tooltip(c)
end

local function RenderResult(c, t, frame)
	local S = G.S
	DrawWorld(c, t, frame, true)
	DrawTrashLayer(c, frame)
	BlendR(c, 0, 0, LW, LH, 0x07101c, 0.5)
	local x0, x1, y0, y1 = 58, 198, 20, 126
	G.WoodPanel(c, x0, y0, x1, y1)
	Txt(x0, y0 + 5, x1, y0 + 22, G.mode == G.GM_SURV and "沙灘被淹沒了！" or "時間到！", 0xffe25a, F_BIG)
	local lines = {}
	if G.mode == G.GM_TA then
		lines = { WF("分數：%d", G.score), WF("撿了 %d 個", G.runPicked), WF("最高紀錄：%d", S.bestTA) }
	elseif G.mode == G.GM_SORT then
		lines = { WF("分數：%d", G.score), WF("分對 %d 個，分錯 %d 個", G.sortRight, G.sortWrong), WF("最高紀錄：%d", S.bestSort) }
	else
		lines = { WF("撐了 %d 秒", floor(G.runT / 1000)), WF("撿了 %d 個", G.runPicked), WF("最久紀錄：%d 秒", S.bestSurvSec) }
	end
	local y = y0 + 26
	for _, l in ipairs(lines) do Txt(x0, y, x1, y + 11, l, 0xffffff, F_HUD); y = y + 12 end
	if G.newBest then Txt(x0, y, x1, y + 10, "★ 新紀錄！", (idiv(G.Now(), 300) % 2 == 1) and 0xffe25a or 0xff9a1f, F_SMALL) end
	DrawSpr(c, G.SP_COIN, x0 + 40, y + 12)
	Txt(x0 + 50, y + 10, x1 - 20, y + 22, WF("獎勵 +$%d", G.runReward), 0xffe25a, F_HUD, 1)
	local bw = 44
	UIButton(c, x0 + 8, y1 - 19, x0 + 8 + bw, y1 - 6, "再玩一次", G.B_AGAIN, 0x2e9e4f)
	UIButton(c, x1 - 8 - bw, y1 - 19, x1 - 8, y1 - 6, "回首頁", G.B_TITLE, 0x3a7bd5)
	UIButton(c, idiv(x0 + x1, 2) - 16, y1 - 19, idiv(x0 + x1, 2) + 16, y1 - 6, "排行", G.B_RANK, 0x7a5cd6)
end

local function OverlayFrame(c, x0, y0, x1, y1, title)
	table.clear(G.btns); table.clear(G.texts)   -- 視窗打開時只顯示、只能按裡面的東西
	BlendR(c, 0, 0, LW, LH, 0x05080f, 0.55)
	G.WoodPanel(c, x0, y0, x1, y1)
	Txt(x0, y0 + 3, x1, y0 + 17, title, 0xffe25a, F_BIG)
	UIIconButton(c, x1 - 17, y0 + 4, x1 - 5, y0 + 16, 3, G.B_CLOSE, 0xb03a3a)
end

local function RenderShop(c)
	local S = G.S
	local x0, x1, y0, y1 = 14, LW - 14, 3, LH - 3
	OverlayFrame(c, x0, y0, x1, y1, "")   -- 標題放左邊，中間留給分頁按鈕
	Txt(x0 + 8, y0 + 3, x0 + 42, y0 + 17, "商店", 0xffe25a, F_BIG, 1)
	DrawSpr(c, G.SP_COIN, x0 + 45, y0 + 7)
	Txt(x0 + 55, y0 + 3, x1 - 130, y0 + 17, WF("$ %d", S.money), 0xffe25a, F_HUD, 1)
	UIButton(c, x1 - 128, y0 + 4, x1 - 94, y0 + 16, "升級", G.B_TAB0, G.shopTab == 0 and 0xe08a1e or 0x45526a)
	UIButton(c, x1 - 92, y0 + 4, x1 - 58, y0 + 16, "外觀", G.B_TAB1, G.shopTab == 1 and 0xe08a1e or 0x45526a)
	UIButton(c, x1 - 56, y0 + 4, x1 - 22, y0 + 16, "阿姨", G.B_TAB2, G.shopTab == 2 and 0xe08a1e or 0x45526a)
	if G.shopTab == 2 then
		local on = G.AuntieOn()
		local bx0, by0, bx1, by1 = x0 + 8, y0 + 22, x0 + 66, y0 + 94
		FillR(c, bx0, by0, bx1, by1, 0x283458); Frame(c, bx0, by0, bx1, by1, on and 0xffd23a or 0x0b0f1c)
		DrawSpr(c, G.SP_AUNTIE[on and idiv(G.Now(), 300) % 2 or 0], idiv(bx0 + bx1, 2) - 18, by0 + 6, false, false, 3)
		Txt(bx0, by1 - 14, bx1, by1 - 3, "打掃阿姨", 0xffffff, F_SMALL)
		local tx, tr2, y = x0 + 74, x1 - 8, y0 + 22
		Txt(tx, y, tr2, y + 12, WF("每 1.5 分鐘 $%d", G.AUNTIE_PRICE), 0xffe25a, F_HUD, 1); y = y + 15
		for _, l in ipairs({ "掛機（AFK）時幫你自動撿沙灘上的垃圾", "撿到的垃圾直接換成錢，不用垃圾袋", "價值提升和黃金時刻也有加成", "只在休閒模式的沙灘工作", "可以連續請，最多先請 1 小時" }) do
			Txt(tx, y, tr2, y + 10, l, 0xcfe8ff, F_SMALL, 1); y = y + 10
		end
		local left = G.AuntieLeft()
		Txt(tx, y + 2, tr2, y + 13, left > 0 and ("工作中，還剩 " .. G.MinSec(left)) or "目前沒有請阿姨", left > 0 and 0x9fffb0 or 0x8a96b0, F_SMALL, 1)
		UIButton(c, tx, y + 16, tr2, y + 32, left > 0 and WF("再多請 1.5 分鐘　$%d", G.AUNTIE_PRICE) or WF("請阿姨 1.5 分鐘　$%d", G.AUNTIE_PRICE), G.B_AUNTIE, 0x2e9e4f,
			S.money >= G.AUNTIE_PRICE and left + G.AUNTIE_SEC <= G.AUNTIE_MAX_SEC, F_SMALL)
		return
	end
	if G.shopTab == 1 then
		local y = y0 + 21
		Txt(x0 + 8, y, x1 - 8, y + 10, "袋子顏色（黃金袋子：丟袋收入 +5%）", 0xffffff, F_SMALL, 1)
		y = y + 11
		local cw = idiv(x1 - x0 - 12, 5)
		for k = 0, 4 do
			local cx0 = x0 + 6 + k * cw
			local cx1 = cx0 + cw - 2
			FillR(c, cx0, y, cx1, y + 50, S.bagSkin == k and 0x3a4a72 or 0x283458)
			Frame(c, cx0, y, cx1, y + 50, S.bagSkin == k and 0xffd23a or 0x0b0f1c)
			local old, oldX = G.bagSkin, G.xmas
			G.bagSkin = k; G.xmas = false   -- 聖誕帽會蓋到上面那行字，外觀預覽不戴
			G.DrawBag(c, idiv(cx0 + cx1, 2), y + 24, 0.55, true, false, 0)
			G.bagSkin = old; G.xmas = oldX
			Txt(cx0, y + 24, cx1, y + 33, G.SKINS[k].name, 0xffffff, F_SMALL)
			local own = band(S.skinsOwned, lshift(1, k)) ~= 0
			local lab = S.bagSkin == k and "使用中" or (own and "使用" or WF("$%d", G.SKINS[k].price))
			UIButton(c, cx0 + 3, y + 35, cx1 - 3, y + 47, lab, G.B_SKIN0 + k, S.bagSkin == k and 0xe08a1e or (own and 0x3a7bd5 or 0x2e9e4f),
				S.bagSkin ~= k and (own or S.money >= G.SKINS[k].price))
		end
		y = y + 56
		Txt(x0 + 8, y, x1 - 8, y + 10, "沙灘主題（目前：" .. G.THEMES[S.theme].name .. "）", 0xffffff, F_SMALL, 1)
		y = y + 12
		local tw = idiv(x1 - x0 - 16, 3)
		for t = 0, 2 do
			local own = band(S.themesOwned, lshift(1, t)) ~= 0
			local lab = G.THEMES[t].name .. (S.theme == t and "・使用中" or (own and "" or WF(" $%d", G.THEMES[t].price)))
			local col = S.theme == t and 0xe08a1e or (own and 0x3a7bd5 or 0x7a5cd6)
			UIButton(c, x0 + 8 + t * (tw + 2), y, x0 + 8 + t * (tw + 2) + tw, y + 15, lab, G.B_TH0 + t, col, own or S.money >= G.THEMES[t].price)
		end
		return
	end
	local y = y0 + 20
	for i = 0, G.NSHOP - 1 do
		local rh = 19
		FillR(c, x0 + 5, y, x1 - 5, y + rh - 2, (i % 2 == 1) and 0x232d4d or 0x283458)
		Frame(c, x0 + 5, y, x1 - 5, y + rh - 2, 0x0b0f1c)
		local ix, iy = x0 + 9, y + 1
		if i == 0 then
			local oldX = G.xmas
			G.xmas = false   -- 小圖示不戴聖誕帽，免得蓋到上一列
			G.DrawBag(c, ix + 7, iy + 16, 0.15, false, false, 0)
			G.xmas = oldX
		elseif i == 1 then
			FillR(c, ix + 6, iy + 1, ix + 8, iy + 13, 0x9aa4ad); FillR(c, ix + 3, iy + 12, ix + 11, iy + 14, 0x9aa4ad)
			PSet(c, ix + 3, iy + 15, 0x9aa4ad); PSet(c, ix + 10, iy + 15, 0x9aa4ad)
		elseif i == 2 then DrawSpr(c, G.SP_COIN, ix + 3, iy + 4)
		elseif i == 3 then DrawSpr(c, G.SP_STAR, ix + 4, iy + 5, false, false, 1)
		elseif i == 4 then
			for k = 0, 10 do PSet(c, ix + 2 + k, iy + 2 + k, 0x8b5a2b) end
			FillR(c, ix + 9, iy + 11, ix + 15, iy + 16, 0xf2c230)
		else
			for a = 0, 14 do for b = 0, 14 do if a % 4 == 0 or b % 4 == 0 then PSet(c, ix + a, iy + 1 + b, 0x2e8b7a) end end end
			FillR(c, ix + 12, iy + 1, ix + 15, iy + 4, 0xff7a1a)
		end
		local lv = G.ShopLv(i)
		local nm = G.SHOP[i].name .. (G.SHOP[i].maxLv < 999 and WF("  Lv.%d/%d", lv, G.SHOP[i].maxLv) or WF("  已買 %d 次", lv))
		Txt(x0 + 27, y + 1, x1 - 60, y + 10, nm, 0xffffff, F_SMALL, 1)
		Txt(x0 + 27, y + 9, x1 - 60, y + 18, G.ShopDesc(i), 0xb8c8e8, F_SMALL, 1)
		local maxed = lv >= G.SHOP[i].maxLv
		local p = G.ShopPrice(i)
		UIButton(c, x1 - 55, y + 2, x1 - 9, y + 15, maxed and "已滿級" or WF("$%d", p), G.B_BUY0 + i, 0x2e9e4f, not maxed and S.money >= p)
		y = y + rh
	end
end

local STAT_TABS = { [0] = "統計", "成就 1", "成就 2" }
local function RenderStats(c)
	local S = G.S
	local x0, x1, y0, y1 = 8, LW - 8, 2, LH - 2
	local got = 0
	for i = 0, G.NACH - 1 do got = got + band(rshift(S.ach, i), 1) end
	OverlayFrame(c, x0, y0, x1, y1, "")
	for i = 0, 2 do
		UIButton(c, idiv(LW, 2) - 56 + i * 38, y0 + 4, idiv(LW, 2) - 20 + i * 38, y0 + 16, STAT_TABS[i], G.B_STAB0 + i, G.statTab == i and 0xe08a1e or 0x45526a)
	end
	Txt(x0 + 8, y0 + 4, x0 + 70, y0 + 16, WF("成就 %d/%d", got, G.NACH), 0xffe25a, F_SMALL, 1)
	if G.statTab == 0 then
		local st = {
			WF("等級 Lv.%d（%d/%d）", S.level, S.xp, G.XpNeed(S.level)), "稱號：" .. G.TitleFor(S.level), WF("累計撿垃圾：%d", S.picked),
			WF("丟掉袋數：%d", S.discards), WF("累計收入：$%d", S.earned), WF("最高連擊：%d", S.bestCombo),
			WF("漂流瓶：%d", S.msgBottles), WF("海洋知識：%d/20", G.FactCount()), WF("海鷗禮物：%d", S.gulls),
			WF("連續登入：%d 天", S.streak), WF("流進海裡：%d 個", S.lost), WF("最久零流失：%d 秒", S.bestNoLoss),
			WF("限時最高：%d 分", S.bestTA), WF("生存最久：%d 秒", S.bestSurvSec), WF("分類最高：%d 分", S.bestSort),
			WF("小海龜 %d／寶箱 %d", S.turtles, S.chests), WF("海豚 %d／流星 %d", S.dolphins, S.stars), WF("油桶 %d／禮物 %d", S.barrels, S.gifts),
			WF("狂熱時間：%d 次", S.fevers), WF("圖鑑：%d/%d", G.BookCount(), G.NT), "排行榜名字：" .. G.Nick(),
			G.globalTotal >= 0 and ("全球一起撿：" .. G.Commas(G.globalTotal + S.globalPend)) or "全球一起撿：連線中",
		}
		local y = y0 + 20
		local half = idiv(#st + 1, 2)
		for i = 0, #st - 1 do
			local col, row = idiv(i, half), i % half
			local cx = x0 + 8 + col * 118
			Txt(cx, y + row * 10.5, cx + 116, y + row * 10.5 + 10, st[i + 1], 0xffffff, F_SMALL, 1)
		end
		return
	end
	local from = G.statTab == 1 and 0 or 18
	local to = G.statTab == 1 and min(G.NACH, 18) or G.NACH
	local y, half = y0 + 19, 9
	for i = from, to - 1 do
		local g = band(S.ach, lshift(1, i)) ~= 0
		local col, row = idiv(i - from, half), (i - from) % half
		local ax, ay = x0 + 7 + col * 119, y + row * 13
		local a = G.ACH[i + 1]
		DrawSpr(c, G.SP_STAR, ax, ay + 2, false, false, 1, 0x555c6a, g and 0 or 0.85)
		Txt(ax + 7, ay, ax + 117, ay + 7, a[1] .. WF("（$%d）", a[3]), g and 0xffe25a or 0x8a96b0, F_SMALL, 1)
		Txt(ax + 7, ay + 6, ax + 117, ay + 13, a[2], g and 0xcfe8ff or 0x6f7b95, F_SMALL, 1)
	end
end

local HELP = {
	"・每 1.5 秒沖上一個垃圾（最多 50 個）；2 分鐘沒撿會流進海扣 $1",
	"・點右下角「拿袋子」（永遠只有一個），點垃圾裝進袋子",
	"・把袋子拖到綠色回收桶丟掉換錢，不用裝滿也能丟",
	"・裝滿再丟多 20%；連擊、漂流瓶、黃金時刻都有獎勵",
	"・海鷗飛過點牠有禮物；螃蟹不是垃圾，點到會扣錢",
	"・每日任務、每日轉盤、線上排行榜；連擊 15 進入狂熱時間",
	"・海豚、流星（夜晚）、油桶（點 8 下）、聖誕禮物（12 月）都有獎勵",
	"・商店：擴充袋子、自動夾子、價值、幸運星、大掃把、攔截網",
	"・右上角：暫停、設定（雲端同步）；視窗按右上角 X 關閉",
	"・小海龜要回家（先撿牠前面的垃圾）、寶藏記號點 5 下挖寶",
}
local function RenderHelp(c)
	local x0, x1, y0, y1 = 10, LW - 10, 6, LH - 6
	OverlayFrame(c, x0, y0, x1, y1, "玩法說明")
	local y = y0 + 21
	for _, s in ipairs(HELP) do Txt(x0 + 8, y, x1 - 6, y + 11, s, 0xffffff, F_SMALL, 1); y = y + 11 end
end
local function RenderPause(c)
	local x0, x1, y0, y1 = 78, 178, 40, 104
	OverlayFrame(c, x0, y0, x1, y1, "暫停")
	UIButton(c, x0 + 12, y0 + 22, x1 - 12, y0 + 36, "繼續", G.B_RESUME, 0x2e9e4f, true, F_HUD)
	UIButton(c, x0 + 12, y0 + 40, x1 - 12, y0 + 54, G.mode == G.GM_CASUAL and "回首頁" or "放棄回首頁", G.B_QUITRUN, 0xb03a3a, true, F_HUD)
end

local function RenderQuests(c)
	local S = G.S
	local x0, x1, y0, y1 = 30, LW - 30, 14, LH - 12
	OverlayFrame(c, x0, y0, x1, y1, "每日任務")
	G.EnsureQuests()
	local y = y0 + 22
	for i = 0, 2 do
		local q = S.qType[i]
		local done = band(S.qDone, lshift(1, i)) ~= 0
		FillR(c, x0 + 6, y, x1 - 6, y + 26, done and 0x1f4a33 or 0x283458)
		Frame(c, x0 + 6, y, x1 - 6, y + 26, 0x0b0f1c)
		Txt(x0 + 11, y + 2, x1 - 60, y + 12, G.QText(q), done and 0x9fffb0 or 0xffffff, F_HUD, 1)
		local bx0, bx1, by = x0 + 11, x1 - 66, y + 16
		FillR(c, bx0, by, bx1, by + 5, 0x0b1220)
		local fw = tr((bx1 - bx0) * min(1, S.qProg[i] / G.QD[q].target))
		FillR(c, bx0, by, bx0 + fw, by + 5, done and 0x4fc46d or 0x4fc3f7)
		Frame(c, bx0 - 1, by - 1, bx1 + 1, by + 6, 0x0e1620)
		Txt(bx1 + 2, by - 3, bx1 + 30, by + 8, WF("%d/%d", S.qProg[i], G.QD[q].target), 0xcfe8ff, F_SMALL, 1)
		DrawSpr(c, G.SP_COIN, x1 - 34, y + 9)
		Txt(x1 - 25, y, x1 - 8, y + 26, done and "完成" or WF("%d", G.QD[q].reward), done and 0x9fffb0 or 0xffe25a, F_SMALL, 1)
		y = y + 29
	end
	Txt(x0, y1 - 16, x1, y1 - 5, WF("每天 0 點換新任務　連續登入 %d 天", S.streak), 0xb8c8e8, F_SMALL)
end
local function RenderBook(c)
	local S = G.S
	local x0, x1, y0, y1 = 8, LW - 8, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "")
	UIButton(c, idiv(LW, 2) - 52, y0 + 4, idiv(LW, 2) - 2, y0 + 16, WF("垃圾 %d/%d", G.BookCount(), G.NT), G.B_BTAB0, G.bookTab == 0 and 0xe08a1e or 0x45526a)
	UIButton(c, idiv(LW, 2) + 2, y0 + 4, idiv(LW, 2) + 52, y0 + 16, WF("知識 %d/20", G.FactCount()), G.B_BTAB1, G.bookTab == 1 and 0xe08a1e or 0x45526a)
	if G.bookTab == 1 then
		local y = y0 + 20
		for k = 0, 9 do
			local i = G.factPage * 10 + k
			local got = band(rshift(S.facts, i), 1) ~= 0
			FillR(c, x0 + 6, y + k * 10, x1 - 6, y + k * 10 + 9, (k % 2 == 1) and 0x232d4d or 0x283458)
			Txt(x0 + 9, y + k * 10, x0 + 24, y + k * 10 + 9, WF("%d", i + 1), got and 0xffe25a or 0x6f7b95, F_SMALL, 1)
			Txt(x0 + 24, y + k * 10, x1 - 8, y + k * 10 + 9, got and G.FACTS[i] or "？？？（撿到漂流瓶就會解鎖）", got and 0xffffff or 0x6f7b95, F_SMALL, 1)
		end
		UIButton(c, x0 + 8, y1 - 16, x0 + 58, y1 - 4, "上一頁", G.B_FPREV, 0x3a7bd5, G.factPage > 0)
		Txt(x0 + 60, y1 - 16, x1 - 60, y1 - 4, WF("%d / 2 頁　漂流瓶裡會有新的知識", G.factPage + 1), 0xcfe8ff, F_SMALL)
		UIButton(c, x1 - 58, y1 - 16, x1 - 8, y1 - 4, "下一頁", G.B_FNEXT, 0x3a7bd5, G.factPage < 1)
		return
	end
	local cw, ch = 38, 56
	local gx, gy = idiv(LW - cw * 6, 2), y0 + 20
	for i = 0, G.NT - 1 do
		local cx0, cy0 = gx + (i % 6) * cw, gy + idiv(i, 6) * ch
		local got = S.found[i] > 0
		local d = G.TD[i]
		FillR(c, cx0 + 1, cy0, cx0 + cw - 1, cy0 + ch - 2, d.rare and 0x3a2f1a or 0x283458)
		Frame(c, cx0 + 1, cy0, cx0 + cw - 1, cy0 + ch - 2, d.rare and 0xb8860b or 0x0b0f1c)
		local s = d.spr
		local k = (s.w <= 9 and s.h <= 14) and 2 or 1
		if s.h * k > 30 then k = 1 end
		local sx = cx0 + idiv(cw, 2) - idiv(s.w * k, 2)
		local sy = cy0 + 4 + idiv(30 - s.h * k, 2)
		DrawSpr(c, s, sx, sy, false, false, k, 0x111827, got and 0 or 0.92)
		Txt(cx0, cy0 + 34, cx0 + cw, cy0 + 43, got and d.name or "？？？", got and 0xffffff or 0x8a96b0, F_SMALL)
		Txt(cx0, cy0 + 43, cx0 + cw, cy0 + 52, got and WF("$%d・x%d", d.value, S.found[i]) or "未發現", got and 0xffe25a or 0x6f7b95, F_SMALL)
	end
end
local function RenderSettings(c)
	local S = G.S
	local x0, x1, y0, y1 = 24, LW - 24, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "設定")
	local y = y0 + 20
	local col = 0
	local hw = idiv(x1 - x0 - 15, 2)
	local function tog(label, on, id)
		local cx0 = x0 + 6 + col * (hw + 3)
		local cx1 = cx0 + hw
		FillR(c, cx0, y, cx1, y + 16, 0x283458); Frame(c, cx0, y, cx1, y + 16, 0x0b0f1c)
		Txt(cx0 + 5, y, cx1 - 28, y + 16, label, 0xffffff, F_SMALL, 1)
		UIButton(c, cx1 - 26, y + 2, cx1 - 3, y + 14, on and "開" or "關", id, on and 0x2e9e4f or 0x6f7b88)
		col = col + 1
		if col == 2 then col = 0; y = y + 18 end
	end
	tog("音效", not S.mute, G.B_SND)
	tog("背景音樂", not S.musicOff, G.B_MUSIC)
	tog("直接進休閒模式", S.autoCasual, G.B_AUTOC)
	tog("主題跟著時間", S.themeAuto, G.B_THAUTO)
	if col ~= 0 then col = 0; y = y + 18 end
	-- 主題
	FillR(c, x0 + 6, y, x1 - 6, y + 34, 0x283458); Frame(c, x0 + 6, y, x1 - 6, y + 34, 0x0b0f1c)
	Txt(x0 + 11, y, x1 - 10, y + 13, "沙灘主題（目前：" .. G.THEMES[S.theme].name .. "）", 0xffffff, F_SMALL, 1)
	local tw = idiv(x1 - x0 - 24, 3)
	for t = 0, 2 do
		local own = band(S.themesOwned, lshift(1, t)) ~= 0
		local lab = G.THEMES[t].name .. (S.theme == t and "・使用中" or (own and "" or WF(" $%d", G.THEMES[t].price)))
		local bcol = S.theme == t and 0xe08a1e or (own and 0x3a7bd5 or 0x7a5cd6)
		UIButton(c, x0 + 11 + t * (tw + 2), y + 15, x0 + 11 + t * (tw + 2) + tw, y + 30, lab, G.B_TH0 + t, bcol, own or S.money >= G.THEMES[t].price)
	end
	y = y + 37
	local bw2 = idiv(x1 - x0 - 15, 2)
	UIButton(c, x0 + 6, y, x0 + 6 + bw2, y + 14, S.acct == "" and "帳號：未登入" or ("帳號：" .. S.acct), G.B_SYNC, 0x1e9aa8)
	UIButton(c, x1 - 6 - bw2, y, x1 - 6, y + 14, "兌換碼", G.B_CODE, 0xe08a1e)
end

-- 自己取名字：Roblox 版用 Roblox 的文字框打字（中文也可以），位置在 G.textBoxRect
G.textBoxRect = nil
local function RenderForm(c)
	local x0, x1, y0, y1 = 30, LW - 30, 14, LH - 14
	local isCode = G.form == G.FORM_CODE
	OverlayFrame(c, x0, y0, x1, y1, isCode and "兌換碼" or "自己取名字")
	local fy, bx0, bx1 = y0 + 24, x0 + 40, x1 - 10
	Txt(x0 + 8, fy, bx0 - 2, fy + 14, isCode and "兌換碼" or "名字", 0xcfe8ff, F_SMALL, 1)
	FillR(c, bx0, fy, bx1, fy + 14, 0x0b1220); Frame(c, bx0, fy, bx1, fy + 14, 0xffd23a)
	G.textBoxRect = { bx0 + 2, fy + 1, bx1 - 2, fy + 13 }
	local y = fy + 20
	local lines = isCode and { "點上面的框輸入官方公布的兌換碼", "英文會自動變大寫，每個兌換碼每人只能用一次", G.S.acct == "" and "登入帳號後，獎勵會存進帳號" or "獎勵會存進你的帳號" }
		or { "點上面的框打字：中文、英文、數字都可以", "最多 8 個字，後面會自動加上 #編號", "名字會經過 Roblox 的文字過濾" }
	for _, l in ipairs(lines) do
		Txt(x0, y, x1, y + 10, l, 0xb8c8e8, F_SMALL); y = y + 11
	end
	UIButton(c, x0 + 10, y1 - 22, x0 + 66, y1 - 7, "返回", G.B_FORM_BACK, 0x45526a, true, F_HUD)
	UIButton(c, x1 - 66, y1 - 22, x1 - 10, y1 - 7, isCode and "兌換" or "確定", G.B_FORM_OK, 0x2e9e4f, not G.syncBusy, F_HUD)
	if G.syncBusy then Txt(x0 + 66, y1 - 22, x1 - 66, y1 - 7, isCode and "兌換中…" or "檢查中…", 0xffffff, F_SMALL) end
end
local KEY_IDS, KEY_LAB
local function RenderSync(c)   -- 帳號（Roblox 版：輸入電腦／手機／網頁版給的 8 位連結碼）
	local S = G.S
	if G.form == G.FORM_CODE then RenderForm(c); return end
	local x0, x1, y0, y1 = 20, LW - 20, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "帳號")
	if S.acct ~= "" then
		Txt(x0, y0 + 20, x1, y0 + 36, "帳號：" .. S.acct, 0xffe25a, F_BIG)
		local st = G.syncStatus == "" and "等待同步…" or G.syncStatus
		if G.syncOkAt ~= 0 and st == "已同步" then st = WF("進度已存到雲端（%d 秒前）", floor((G.Now() - G.syncOkAt) / 1000)) end
		Txt(x0, y0 + 38, x1, y0 + 48, st, 0x9fffb0, F_SMALL)
		Txt(x0, y0 + 52, x1, y0 + 62, "電腦、手機、網頁、Roblox 都用這個帳號的進度", 0xb8c8e8, F_SMALL)
		UIButton(c, x0 + 30, y0 + 68, x1 - 30, y0 + 82, "立即同步", G.B_SYNC_NOW, 0x2e9e4f, not G.syncBusy, F_SMALL)
		UIButton(c, x0 + 60, y1 - 20, x1 - 60, y1 - 6, "登出", G.B_ACC_OUT, 0xb03a3a, not G.syncBusy, F_SMALL)
		return
	end
	if not KEY_IDS then
		KEY_IDS = { G.B_KEY1, G.B_KEY2, G.B_KEY3, G.B_KEY4, G.B_KEY5, G.B_KEY6, G.B_KEY7, G.B_KEY8, G.B_KEY9, G.B_KEYDEL, G.B_KEY0, G.B_ACC_REDEEM }
		KEY_LAB = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "刪除", "0", "登入" }
	end
	Txt(x0, y0 + 17, x1, y0 + 26, "在電腦／手機／網頁版登入帳號，按「連結 Roblox」", 0xffffff, F_SMALL)
	Txt(x0, y0 + 26, x1, y0 + 35, "把拿到的 8 位連結碼輸入這裡，就會用同一份進度", 0xb8c8e8, F_SMALL)
	local e = G.syncEntry .. string.rep("_", 8 - #G.syncEntry)
	FillR(c, x0 + 56, y0 + 37, x1 - 56, y0 + 51, 0x0b1220); Frame(c, x0 + 56, y0 + 37, x1 - 56, y0 + 51, 0xffd23a)
	Txt(x0, y0 + 37, x1, y0 + 51, G.CodeW(e), 0xffe25a, F_BIG)
	local kw, kh = 30, 14
	local kx, ky = idiv(LW - kw * 3 - 8, 2), y0 + 55
	for i = 0, 11 do
		local bx, by = kx + (i % 3) * (kw + 4), ky + idiv(i, 3) * (kh + 3)
		local col = i == 9 and 0xb03a3a or (i == 11 and 0x2e9e4f or 0x3a7bd5)
		UIButton(c, bx, by, bx + kw, by + kh, KEY_LAB[i + 1], KEY_IDS[i + 1], col, i ~= 11 or (#G.syncEntry == 8 and not G.syncBusy), F_HUD)
	end
	if G.syncBusy then Txt(x0, y1 - 14, x1, y1 - 4, "連線中…", 0xffffff, F_SMALL) end
end
local function RenderWheel(c)
	local x0, x1, y0, y1 = 40, LW - 40, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "每日幸運轉盤")
	local cx, cy, R = LW / 2, 72, 40
	local ang0 = G.wheelAngle
	for y = tr(cy - R - 1), tr(cy + R + 1) do
		for x = tr(cx - R - 1), tr(cx + R + 1) do
			local dx, dy = x + 0.5 - cx, y + 0.5 - cy
			local r = sqrt(dx * dx + dy * dy)
			if r <= R + 1 then
				if r > R - 1 then
					PSet(c, x, y, 0x0b0f1c)
				else
					local ang = math.atan2(dx, -dy) * 57.29578
					if ang < 0 then ang = ang + 360 end
					local rel = fmod(ang - ang0 + 3600, 360)
					local seg = tr(rel / 45) % 8
					local col = G.WHEEL[seg].col
					if fmod(rel, 45) < 1.2 then col = 0xffffff end
					if r < 6 then col = r < 4 and 0xffd23a or 0x0b0f1c end
					PSet(c, x, y, ((x + y) % 2 == 1 and r > R - 4) and Mix(col, 0xffffff, 0.25) or col)
				end
			end
		end
	end
	for i = 0, 7 do
		local a = (ang0 + i * 45 + 22.5) / 57.29578
		local tx, ty = cx + sin(a) * R * 0.64, cy - cos(a) * R * 0.64
		Txt(tx - 16, ty - 5, tx + 16, ty + 5, G.WHEEL[i].label, 0xffffff, F_SMALL)
	end
	for k = 0, 5 do FillR(c, tr(cx) - 3 + idiv(k, 2), tr(cy - R - 6 + k), tr(cx) + 4 - idiv(k, 2), tr(cy - R - 5 + k), 0xffd23a) end
	FillR(c, tr(cx) - 1, tr(cy - R - 7), tr(cx) + 2, tr(cy - R - 6), 0x0b0f1c)
	if G.wheelSpinning then Txt(x0, y1 - 20, x1, y1 - 6, "轉呀轉…", 0xffe25a, F_HUD)
	elseif G.WheelReady() then UIButton(c, tr(cx) - 30, y1 - 21, tr(cx) + 30, y1 - 6, "轉！", G.B_SPIN, 0xe08a1e, true, F_HUD)
	else
		Txt(x0, y1 - 20, x1, y1 - 6, G.wheelPrize >= 0 and ("抽到 " .. G.WHEEL[G.wheelPrize].label .. "！明天再來") or "今天已經轉過了，明天再來", 0xcfe8ff, F_SMALL)
	end
end
local RANK_TABS = { [0] = "限時", "生存", "分類" }
local function RenderRank(c)
	local S = G.S
	local x0, x1, y0, y1 = 10, LW - 10, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "線上排行榜")
	for i = 0, 2 do
		UIButton(c, x0 + 8 + i * 40, y0 + 19, x0 + 46 + i * 40, y0 + 31, RANK_TABS[i], G.B_RB0 + i, G.rankBoard == i and 0xe08a1e or 0x45526a)
	end
	local unit = G.rankBoard == 1 and " 秒" or " 分"
	local y = y0 + 34
	if G.rankStatus ~= "" then Txt(x0, y + 30, x1, y + 42, G.rankStatus, 0xcfe8ff, F_SMALL) end
	for i = 1, min(8, #G.rankRows) do
		local r = G.rankRows[i]
		local ry = y + (i - 1) * 10
		FillR(c, x0 + 6, ry, x1 - 6, ry + 9, r.me and 0x4a3a10 or ((i % 2 == 0) and 0x232d4d or 0x283458))
		local rc = r.rank == 1 and 0xffd23a or (r.rank == 2 and 0xd8dee3 or (r.rank == 3 and 0xe0a060 or 0xffffff))
		Txt(x0 + 8, ry, x0 + 30, ry + 9, WF("%d", r.rank), rc, F_SMALL)
		Txt(x0 + 34, ry, x1 - 60, ry + 9, r.name, r.me and 0xffe25a or 0xffffff, F_SMALL, 1)
		Txt(x1 - 60, ry, x1 - 10, ry + 9, WF("%d", r.score) .. unit, 0xffe25a, F_SMALL, 2)
	end
	local my = y1 - 17
	local best = G.rankBoard == 0 and S.bestTA or (G.rankBoard == 1 and S.bestSurvSec or S.bestSort)
	local me = "我：" .. G.Nick() .. WF("　最佳 %d", best) .. unit .. (G.myRank > 0 and WF("　第 %d 名", G.myRank) or "")
	Txt(x0 + 8, my, x1 - 50, my + 12, me, 0xcfe8ff, F_SMALL, 1)
	UIButton(c, x1 - 48, my, x1 - 8, my + 12, "換名字", G.B_NICK, 0x7a5cd6)
end
local function RenderNick(c)
	if G.form == G.FORM_NAME then RenderForm(c); return end
	local x0, x1, y0, y1 = 10, LW - 10, 4, LH - 4
	OverlayFrame(c, x0, y0, x1, y1, "選一個名字")
	local bw, gap = 54, 3
	local bx0 = idiv(LW - bw * 4 - gap * 3, 2)
	Txt(x0 + 8, y0 + 17, x1 - 8, y0 + 26, "形容詞", 0xcfe8ff, F_SMALL, 1)
	for i = 0, 7 do
		local bx, by = bx0 + (i % 4) * (bw + gap), y0 + 27 + idiv(i, 4) * 14
		UIButton(c, bx, by, bx + bw, by + 12, G.NICK_A[i], G.B_NA0 + i, G.pickA == i and 0xe08a1e or 0x45526a)
	end
	Txt(x0 + 8, y0 + 55, x1 - 8, y0 + 64, "動物", 0xcfe8ff, F_SMALL, 1)
	for i = 0, 7 do
		local bx, by = bx0 + (i % 4) * (bw + gap), y0 + 65 + idiv(i, 4) * 14
		UIButton(c, bx, by, bx + bw, by + 12, G.NICK_B[i], G.B_NB0 + i, G.pickB == i and 0xe08a1e or 0x45526a)
	end
	local nm = G.NICK_A[G.pickA] .. G.NICK_B[G.pickB] .. WF("#%d", G.RankId() % 1000)
	Txt(x0, y0 + 94, x1, y0 + 108, nm, 0xffe25a, F_HUD)
	UIButton(c, idiv(LW, 2) - 98, y1 - 18, idiv(LW, 2) - 36, y1 - 5, "隨機", G.B_NRAND, 0x7a5cd6)
	UIButton(c, idiv(LW, 2) - 31, y1 - 18, idiv(LW, 2) + 31, y1 - 5, "自己取名字", G.B_NCUSTOM, 0xe08a1e)
	UIButton(c, idiv(LW, 2) + 36, y1 - 18, idiv(LW, 2) + 98, y1 - 5, "就用這個", G.B_NOK, 0x2e9e4f)
end

-- 手機版（Roblox 版也是）沒有獨立的彈出視窗，在遊戲畫面上方顯示
local cpopQ, cpop, cpopT0, cpopOn = {}, "", 0, false
function G.CorePopup(s) table.insert(cpopQ, s) end
local function ulen(s) return utf8.len(s) or #s end
local function usub(s, i, j)   -- 以字元為單位（從 0 開始，不含 j）
	local a = utf8.offset(s, i + 1) or (#s + 1)
	local b = j and (utf8.offset(s, j + 1) or (#s + 1)) or (#s + 1)
	return string.sub(s, a, b - 1)
end
local BREAKS = { ["："] = true, ["，"] = true, ["。"] = true, ["！"] = true }
local function RenderCorePopup(c)
	local now = G.Now()
	if not cpopOn and #cpopQ > 0 then cpop = table.remove(cpopQ, 1); cpopT0 = now; cpopOn = true end
	if not cpopOn then return end
	local e = now - cpopT0
	-- 太長就拆成兩行（盡量在「：」「，」斷開），兩行的多停一下讓人讀完
	local l1, l2 = cpop, ""
	local maxw = LW - 40
	if TW(F_HUD, cpop) > maxw then
		local n = ulen(cpop)
		local cut, best = idiv(n, 2), -1
		for i = 1, n - 2 do
			if TW(F_HUD, usub(cpop, 0, i)) > maxw then break end
			local ch = usub(cpop, i - 1, i)
			if BREAKS[ch] then best = i end
			cut = i
		end
		if best > 0 and TW(F_HUD, usub(cpop, best)) <= maxw then cut = best end
		l1 = usub(cpop, 0, cut); l2 = usub(cpop, cut)
	end
	local dur = l2 == "" and 2300 or 4200
	if e > dur then cpopOn = false; return end
	local w = max(TW(F_HUD, l1), l2 == "" and 0 or TW(F_HUD, l2)) + 30
	local h = l2 == "" and 20 or 32
	local x0 = idiv(LW - w, 2)
	local slide = e < 150 and tr((150 - e) / 10) or (e > dur - 250 and tr((e - (dur - 250)) / 12) or 0)
	local y0 = (G.ov ~= G.OV_NONE and 2 or 34) - slide
	local i = 1
	while i <= #G.texts do   -- 蓋掉下面的字
		local t = G.texts[i]
		if t.x1 > x0 and t.x0 < x0 + w and t.y1 > y0 and t.y0 < y0 + h then table.remove(G.texts, i) else i = i + 1 end
	end
	G.WoodPanel(c, x0, y0, x0 + w, y0 + h)
	DrawSpr(c, G.SP_COIN, x0 + 7, y0 + 6)
	if l2 == "" then
		Txt(x0 + 18, y0, x0 + w - 4, y0 + h, l1, 0xffffff, F_HUD)
	else
		Txt(x0 + 18, y0 + 3, x0 + w - 4, y0 + 16, l1, 0xffffff, F_HUD, 1)
		Txt(x0 + 18, y0 + 15, x0 + w - 4, y0 + 28, l2, 0xffffff, F_HUD, 1)
	end
end

-- ================================================================ 多人房間（跟 C++ room_render.h 一樣）
local ROOM_COLS = { 0xffd23a, 0x4fc3f7, 0xff7aa8, 0x7be08a, 0xc79bff, 0xffa14a, 0xffffff, 0x9be8e0 }
local function RoomCol(id) local h = 0; for i = 1, #id do h = (h * 31 + string.byte(id, i)) % 4294967296 end; return ROOM_COLS[h % 8 + 1] end
local function RenderRoomLobby(c)
	local x0, x1, y0, y1 = 20, LW - 20, 6, LH - 6
	OverlayFrame(c, x0, y0, x1, y1, "多人房間")
	local y = y0 + 22
	if G.InRoom() then
		local n = G.rHost and G.rHost:Online() or 1
		if not G.rHost then for _ in pairs(G.rCli.others) do n = n + 1 end end
		Txt(x0, y, x1, y + 14, "你的房間 " .. G.rCode .. " 還開著", 0xffe25a, F_HUD)
		Txt(x0, y + 14, x1, y + 26, WF("房裡現在 %d 人", n), 0xcfe8ff, F_SMALL)
		local bw = 70; local bx = idiv(x0 + x1, 2) - bw - 4
		UIButton(c, bx, y + 34, bx + bw, y + 50, "回到房間", G.B_ROOM_RETURN, 0x2e9e4f, true, F_HUD)
		if G.roomRole == G.RR_HOST then UIButton(c, bx + bw + 8, y + 34, bx + 2 * bw + 8, y + 50, "關閉房間", G.B_ROOM_CLOSE, 0xb03a3a, true, F_HUD)
		else UIButton(c, bx + bw + 8, y + 34, bx + 2 * bw + 8, y + 50, "離開房間", G.B_ROOM_LEAVE, 0xb03a3a, true, F_HUD) end
		if G.roomRole == G.RR_HOST then
			Txt(x0 + 8, y + 58, x1 - 8, y + 68, "房間開在你這邊，離開 Roblox 房間就會關閉", 0xa9b8c8, F_SMALL)
			Txt(x0 + 8, y + 69, x1 - 8, y + 79, "關閉房間要大家投票，超過一半同意才會關", 0xa9b8c8, F_SMALL)
		end
		return
	end
	if G.rEntering then
		Txt(x0, y, x1, y + 12, "輸入同一台伺服器朋友的 6 位數房號", 0xcfe8ff, F_SMALL)
		local shown = {}
		for i = 1, 6 do shown[i] = i <= #G.rEntry and string.sub(G.rEntry, i, i) or "_" end
		local mx = idiv(x0 + x1, 2)
		FillR(c, mx - 40, y + 13, mx + 40, y + 28, 0x0b1220); Frame(c, mx - 41, y + 12, mx + 41, y + 29, 0xffd23a)
		Txt(x0, y + 13, x1, y + 28, table.concat(shown, " "), 0xffe25a, F_BIG)
		local kw, kh, gap = 34, 13, 3
		local kx0, ky = mx - idiv(kw * 3 + gap * 2, 2), y + 33
		for k = 0, 8 do
			local kx, kyy = kx0 + (k % 3) * (kw + gap), ky + idiv(k, 3) * (kh + gap)
			UIButton(c, kx, kyy, kx + kw, kyy + kh, tostring(k + 1), G.B_RK0 + 1 + k, 0x3a7bd5, true, F_HUD)
		end
		local ry = ky + 3 * (kh + gap)
		UIButton(c, kx0, ry, kx0 + kw, ry + kh, "刪除", G.B_RKDEL, 0xb03a3a)
		UIButton(c, kx0 + kw + gap, ry, kx0 + 2 * kw + gap, ry + kh, "0", G.B_RK0, 0x3a7bd5, true, F_HUD)
		UIButton(c, kx0 + 2 * (kw + gap), ry, kx0 + 3 * kw + 2 * gap, ry + kh, "加入", G.B_RKGO, 0x2e9e4f, #G.rEntry == 6 and not G.rBusy)
		UIButton(c, x0 + 8, y1 - 18, x0 + 50, y1 - 5, "返回", G.B_ROOM_BACK, 0x45526a)
		if G.rStatus ~= "" then Txt(x0 + 52, y1 - 18, x1 - 8, y1 - 5, G.rStatus, 0xffb0b0, F_SMALL) end
		return
	end
	local bw, gap = 64, 4
	local bx = idiv(x0 + x1, 2) - idiv(bw * 3 + gap * 2, 2)
	UIButton(c, bx, y, bx + bw, y + 15, "開公開房間", G.B_ROOM_OPEN, 0x2e9e4f, not G.rBusy); bx = bx + bw + gap
	UIButton(c, bx, y, bx + bw, y + 15, "開私人房間", G.B_ROOM_OPENPRIV, 0x7a5cd6, not G.rBusy); bx = bx + bw + gap
	UIButton(c, bx, y, bx + bw, y + 15, "輸入房號", G.B_ROOM_CODE, 0x3a7bd5, not G.rBusy)
	y = y + 20
	Txt(x0 + 8, y, x1 - 60, y + 11, "這台伺服器的公開房間", 0xffe25a, F_SMALL, 1)
	UIButton(c, x1 - 58, y - 1, x1 - 8, y + 11, "重新整理", G.B_ROOM_REFRESH, 0x45526a, not G.rBusy)
	y = y + 13
	for i = 1, 4 do
		local ry = y + (i - 1) * 16
		G.Panel(c, x0 + 8, ry, x1 - 8, ry + 14, 0.35)
		local r = G.rList[i]
		if r then
			Txt(x0 + 12, ry, x1 - 100, ry + 14, r.name, 0xffffff, F_SMALL, 1)
			Txt(x1 - 100, ry, x1 - 50, ry + 14, WF("%d/%d 人", r.players, r.max), 0xcfe8ff, F_SMALL)
			UIButton(c, x1 - 46, ry + 1, x1 - 10, ry + 13, "加入", G.B_RJ0 + i - 1, 0x2e9e4f, not G.rBusy)
		end
	end
	y = y + 4 * 16 + 2
	Txt(x0 + 8, y, x1 - 8, y + 12, G.rStatus ~= "" and G.rStatus or "最多 8 人一起撿，撿到的錢算自己的", G.rStatus == "" and 0xa9b8c8 or 0xffe25a, F_SMALL)
end
local function RenderRoom(c, t, frame)
	local S = G.S
	DrawWorld(c, t, frame, true)
	for i, tr2 in ipairs(G.RoomTrashList()) do
		local s = G.TD[tr2.type].spr
		for x = 1, s.w do Blend(c, tr2.x + x, tr2.y + s.h, 0x6b4a1e, 0.35) end
		DrawSpr(c, s, tr2.x, tr2.y, false, tr2.id % 2 == 1)
		if G.TD[tr2.type].rare and (idiv(frame, 4) + i * 3) % 9 == 0 then PSet(c, tr2.x + idiv(s.w, 2), tr2.y - 1, 0xffffff) end
	end
	local function cursor(id, name, cx, cy)
		local col = RoomCol(id)
		for k = 0, 4 do PSet(c, cx, cy + k, col); if k < 4 then PSet(c, cx + k, cy + k, col) end end
		PSet(c, cx + 1, cy + 2, col); PSet(c, cx + 1, cy + 3, col); PSet(c, cx + 2, cy + 3, col)
		local nw = TW(F_SMALL, name) + 2
		if cx + 4 + nw > LW - 2 then Txt(cx - nw - 1, cy + 3, cx - 1, cy + 11, name, col, F_SMALL, 1)
		else Txt(cx + 4, cy + 3, cx + 4 + nw, cy + 11, name, col, F_SMALL, 1) end
	end
	if G.roomRole == G.RR_HOST and G.rHost then
		for id, p in pairs(G.rHost.players) do if id ~= G.Room.HOST_ID and p.online then cursor(id, p.name, p.cx, p.cy) end end
	else
		for id, o in pairs(G.rCli.others) do if id ~= G.rCli.me then cursor(id, o.name or "", o.cx or 0, o.cy or 0) end end
	end
	DrawFX(c)
	G.Panel(c, 0, 0, LW, 14, 0.55)
	DrawSpr(c, G.SP_COIN, 3, 3)
	local m = WF("$ %d", S.money); local mw = TW(F_HUD, m)
	Txt(13, 0, 13 + mw + 2, 14, m, 0xffe25a, F_HUD, 1)
	local n = G.rHost and G.rHost:Online() or 1
	if not G.rHost then for _ in pairs(G.rCli.others) do n = n + 1 end end
	Txt(mw + 20, 0, mw + 120, 14, "房號 " .. G.rCode .. WF("　%d 人", n), 0xcfe8ff, F_SMALL, 1)
	if G.roomRole == G.RR_HOST then
		UIButton(c, LW - 98, 1, LW - 50, 13, "回主畫面", G.B_ROOM_LEAVE, 0x45526a)
		UIButton(c, LW - 48, 1, LW - 2, 13, "關閉房間", G.B_ROOM_CLOSE, 0xb03a3a, not (G.rHost and G.rHost.voting))
	else UIButton(c, LW - 48, 1, LW - 2, 13, "離開", G.B_ROOM_LEAVE, 0xb03a3a) end
	local tp = G.rHost and G.rHost.teamPicked or G.rCli.teamPicked
	local tg = G.rHost and G.Room.TEAM_GOAL or G.rCli.teamGoal
	local bw, by = 90, 17
	local bx = idiv(LW - bw, 2)
	G.Panel(c, bx - 4, by - 1, bx + bw + 4, by + 17, 0.5)
	Txt(bx, by, bx + bw, by + 9, WF("大家一起撿 %d / %d", tp, tg), tp >= tg and 0x9fffb0 or 0xffffff, F_SMALL)
	FillR(c, bx, by + 11, bx + bw, by + 14, 0x0b1220)
	FillR(c, bx, by + 11, bx + min(bw, idiv(bw * tp, max(1, tg))), by + 14, 0x2e9e4f)
	BottomMsg(c, WF("我這次撿了 %d 個，賺了 $%d", G.rSessPicked, G.rSessEarned), 0xffe25a, idiv(LW, 2))
	local voting = G.rHost and G.rHost.voting or (not G.rHost and G.rCli.voting)
	if voting then
		local yv, nv, tot
		if G.rHost then yv, nv, tot = G.rHost:Votes() else yv, nv, tot = G.rCli.voteYes, G.rCli.voteNo, G.rCli.voteTotal end
		local px0, px1, py0, py1 = 58, LW - 58, 44, 100
		G.WoodPanel(c, px0, py0, px1, py1)
		Txt(px0, py0 + 4, px1, py0 + 18, "房主想關閉房間", 0xffe25a, F_HUD)
		Txt(px0, py0 + 18, px1, py0 + 30, WF("同意 %d　不同意 %d　（共 %d 人，要超過一半）", yv, nv, tot), 0xffffff, F_SMALL)
		if not G.rIVoted then
			UIButton(c, px0 + 12, py0 + 34, px0 + 62, py0 + 50, "同意關閉", G.B_ROOM_YES, 0xb03a3a)
			UIButton(c, px1 - 62, py0 + 34, px1 - 12, py0 + 50, "繼續玩", G.B_ROOM_NO, 0x2e9e4f)
		else Txt(px0, py0 + 34, px1, py0 + 50, "已投票，等其他人…", 0xa9b8c8, F_SMALL) end
	end
end

function G.Game_Render(c)
	table.clear(G.texts); table.clear(G.btns)
	G.textBoxRect = nil
	local now = G.Now()
	local t = (now - G.t0) / 1000
	local frame = tr(t * 25)
	local sc = G.scene
	if sc == G.SC_LOADING then RenderLoading(c, now)
	elseif sc == G.SC_TITLE then RenderTitle(c, t, frame); DrawFX(c)
	elseif sc == G.SC_PLAY then RenderPlay(c, t, frame)
	elseif sc == G.SC_RESULT then RenderResult(c, t, frame)
	elseif sc == G.SC_ROOM then RenderRoom(c, t, frame) end
	local ov = G.ov
	if ov == G.OV_SHOP then RenderShop(c)
	elseif ov == G.OV_STATS then RenderStats(c)
	elseif ov == G.OV_HELP then RenderHelp(c)
	elseif ov == G.OV_PAUSE then RenderPause(c)
	elseif ov == G.OV_QUESTS then RenderQuests(c)
	elseif ov == G.OV_BOOK then RenderBook(c)
	elseif ov == G.OV_SETTINGS then RenderSettings(c)
	elseif ov == G.OV_SYNC then RenderSync(c)
	elseif ov == G.OV_WHEEL then RenderWheel(c)
	elseif ov == G.OV_RANK then RenderRank(c)
	elseif ov == G.OV_NICK then RenderNick(c)
	elseif ov == G.OV_ROOM then RenderRoomLobby(c) end
	RenderCorePopup(c)
	Frame(c, 0, 0, LW, LH, 0x13202e)
end

return G
