--!nonstrict
-- 海灘撿瓶子：多人房間（從 C++ room.h / room_game.h 移植）
-- Roblox 版：開房的玩家就是房主（房間規則在他的裝置上跑），Roblox 伺服器只負責在同一台伺服器的玩家之間轉送訊息
local G = require(script.Parent.Logic)
local floor, max, min = math.floor, math.max, math.min
local WF = G.WF

local R = {}
R.MAX_PLAYERS, R.MAX_TRASH, R.SPAWN_MS, R.DRIFT_MS = 8, 50, 1500, 120000
R.EMPTY_CLOSE_MS, R.REJOIN_MS, R.VOTE_MS, R.TEAM_GOAL = 5000, 60000, 20000, 100
R.HOST_ID = "host"
G.Room = R

local function Split(s, maxParts)   -- 用空白切開，最後一段可以有空白
	local p, i = {}, 1
	while #p < maxParts - 1 do
		local j = string.find(s, " ", i, true)
		if not j then break end
		table.insert(p, string.sub(s, i, j - 1)); i = j + 1
	end
	table.insert(p, string.sub(s, i))
	return p
end
R.Split = Split

-- ---------------------------------------------------------------- 房主
local Host = {}; Host.__index = Host
function R.NewHost(roomName, hostName, now, seed)
	local h = setmetatable({ name = roomName, players = {}, trash = {}, out = {}, teamPicked = 0, closed = false, voting = false, background = false,
		voteStart = 0, emptySince = -1, nextSpawn = now, rnd = (seed or 1) % 2147483647, nextId = 1 }, Host)
	h.players[R.HOST_ID] = { id = R.HOST_ID, name = hostName, cx = 128, cy = 72, picked = 0, earned = 0, online = true, gone = 0, vote = -1 }
	for _ = 1, 8 do h:Spawn(now) end
	return h
end
function Host:Online() local n = 0; for _, p in pairs(self.players) do if p.online then n = n + 1 end end; return n end
function Host:Rand() self.rnd = (self.rnd * 1103515245 + 12345) % 2147483648; return self.rnd end
function Host:Send(to, msg, except)
	if to == "*" then for id, p in pairs(self.players) do if p.online and id ~= R.HOST_ID and id ~= except then table.insert(self.out, { to = id, msg = msg }) end end
	elseif to ~= R.HOST_ID then table.insert(self.out, { to = to, msg = msg }) end
end
function Host:Spawn(now)
	local t = { id = self.nextId, type = G.PickType(), x = 16 + self:Rand() % 224, y = 70 + self:Rand() % 60, born = now }
	self.nextId = self.nextId + 1
	table.insert(self.trash, t)
	self:Send("*", string.format("N %d %d %d %d", t.id, t.type, t.x, t.y))
end
function Host:Pick(pl, id)
	for i, t in ipairs(self.trash) do
		if t.id == id then
			local v = G.TD[t.type].value
			pl.picked = pl.picked + 1; pl.earned = pl.earned + v; self.teamPicked = self.teamPicked + 1
			table.remove(self.trash, i)
			self:Send("*", string.format("R %d %s %d", id, pl.id, v))
			self:Send("*", string.format("T %d %d", self.teamPicked, R.TEAM_GOAL))
			return true
		end
	end
	return false
end
function Host:Join(id, nm, now)
	nm = string.sub(nm, 1, 40)
	local p = self.players[id]
	if not p then
		local cnt = 0; for _ in pairs(self.players) do cnt = cnt + 1 end
		if self:Online() >= R.MAX_PLAYERS or cnt >= R.MAX_PLAYERS + 4 then self:Send(id, "Z"); return false end
		p = { id = id, name = nm, cx = 128, cy = 72, picked = 0, earned = 0, online = true, gone = 0, vote = -1 }
		self.players[id] = p
	else p.online = true; p.name = nm end
	self.emptySince = -1
	self:Send(id, "W " .. id .. " " .. self.name)
	for _, t in ipairs(self.trash) do self:Send(id, string.format("N %d %d %d %d", t.id, t.type, t.x, t.y)) end
	for oid, o in pairs(self.players) do
		if o.online and oid ~= id then
			self:Send(id, "J " .. oid .. " " .. o.name)
			self:Send(id, string.format("U %s %d %d", oid, o.cx, o.cy))
		end
	end
	self:Send(id, string.format("T %d %d", self.teamPicked, R.TEAM_GOAL))
	self:Send("*", "J " .. id .. " " .. p.name, id)
	if self.voting then p.vote = -1; self:SendVote() end
	return true
end
function Host:Leave(id, now, bye)
	local p = self.players[id]
	if not p or id == R.HOST_ID or not p.online then return end
	p.online = false; p.gone = bye and (now - R.REJOIN_MS) or now; p.vote = -1
	self:Send("*", "L " .. id)
	if self.voting then self:CheckVote(now) end
	if self:Online() == 0 and self.emptySince < 0 then self.emptySince = now end
end
function Host:Votes()
	local y, n = 0, 0
	for _, p in pairs(self.players) do if p.online then if p.vote == 1 then y = y + 1 elseif p.vote == 0 then n = n + 1 end end end
	return y, n, self:Online()
end
function Host:SendVote() local y, n, t = self:Votes(); self:Send("*", string.format("Q %d %d %d", y, n, t)) end
function Host:CheckVote(now)
	local y, n, total = self:Votes()
	self:SendVote()
	if y * 2 > total or (total - n) * 2 <= total or y + n >= total then self:FinishVote(now) end
end
function Host:FinishVote(now)
	local y, _, total = self:Votes()
	self.voting = false
	for _, p in pairs(self.players) do p.vote = -1 end
	if y * 2 > total then self:Send("*", "K 1"); self:Close()
	else self:Send("*", "K 0"); self:ToBackground(now) end
end
function Host:Close() if not self.closed then self:Send("*", "Z"); self.closed = true end end
function Host:ToBackground(now)
	local h = self.players[R.HOST_ID]
	if not h.online then return end
	h.online = false; h.gone = now; self.background = true
	self:Send("*", "L " .. R.HOST_ID)
	if self:Online() == 0 then self.emptySince = now end
end
function Host:Return()
	local h = self.players[R.HOST_ID]
	if h.online then return end
	h.online = true; self.background = false; self.emptySince = -1
	self:Send("*", "J " .. R.HOST_ID .. " " .. h.name)
end
function Host:RequestClose(now)
	if self.closed or self.voting then return end
	if self:Online() <= 1 then self:Close(); return end
	self.voting = true; self.voteStart = now
	for _, p in pairs(self.players) do p.vote = -1 end
	self.players[R.HOST_ID].vote = 1
	self:CheckVote(now)
end
function Host:OnMessage(from, line, now)
	if self.closed or line == "" or from == "" then return false end
	local c = string.sub(line, 1, 1)
	if c == "H" then return self:Join(from, #line > 2 and string.sub(line, 3) or "玩家", now) end
	local pl = self.players[from]
	if not pl or not pl.online then return false end
	local p = Split(line, 3)
	if c == "P" and p[2] then self:Pick(pl, tonumber(p[2]) or -1)
	elseif c == "C" and p[3] then
		pl.cx = max(0, min(255, tonumber(p[2]) or 0)); pl.cy = max(0, min(143, tonumber(p[3]) or 0))
		self:Send("*", string.format("U %s %d %d", pl.id, pl.cx, pl.cy), pl.id)
	elseif c == "V" and p[2] and self.voting then pl.vote = p[2] == "1" and 1 or 0; self:CheckVote(now)
	elseif c == "B" then self:Leave(from, now, true) end
	return true
end
function Host:Tick(now)
	if self.closed then return end
	while now >= self.nextSpawn do
		if #self.trash < R.MAX_TRASH then self:Spawn(self.nextSpawn) end
		self.nextSpawn = self.nextSpawn + R.SPAWN_MS
	end
	local i = 1
	while i <= #self.trash do
		if now - self.trash[i].born >= R.DRIFT_MS then self:Send("*", "G " .. self.trash[i].id); table.remove(self.trash, i) else i = i + 1 end
	end
	for id, p in pairs(self.players) do
		if not p.online and id ~= R.HOST_ID and now - p.gone >= R.REJOIN_MS then self.players[id] = nil end
	end
	if self.voting and now - self.voteStart >= R.VOTE_MS then self:FinishVote(now) end
	if self:Online() == 0 then
		if self.emptySince < 0 then self.emptySince = now elseif now - self.emptySince >= R.EMPTY_CLOSE_MS then self:Close() end
	else self.emptySince = -1 end
end
function Host:Take() local o = self.out; self.out = {}; return o end

-- ---------------------------------------------------------------- 玩家
local function NewClient()
	return { me = "", roomName = "", trash = {}, others = {}, teamPicked = 0, teamGoal = R.TEAM_GOAL, myPicked = 0, myEarned = 0,
		voteYes = 0, voteNo = 0, voteTotal = 0, lastVoteResult = -1, voting = false, closed = false }
end
local function ClientMsg(c, line)
	local k = string.sub(line, 1, 1)
	local p = Split(line, 5)
	if k == "W" and p[2] then c.me = p[2]; c.roomName = string.sub(line, 4 + #c.me); c.trash = {}
	elseif k == "N" and p[5] then local id = tonumber(p[2]); c.trash[id] = { id = id, type = tonumber(p[3]), x = tonumber(p[4]), y = tonumber(p[5]) }
	elseif k == "R" and p[4] then c.trash[tonumber(p[2])] = nil; if p[3] == c.me then c.myPicked = c.myPicked + 1; c.myEarned = c.myEarned + (tonumber(p[4]) or 0) end
	elseif k == "G" and p[2] then c.trash[tonumber(p[2])] = nil
	elseif k == "J" and p[2] then local q = Split(line, 3); local o = c.others[q[2]] or { cx = 128, cy = 72 }; o.id = q[2]; o.name = q[3] or ""; c.others[q[2]] = o
	elseif k == "L" and p[2] then c.others[p[2]] = nil
	elseif k == "U" and p[4] then local o = c.others[p[2]] or { name = "" }; o.id = p[2]; o.cx = tonumber(p[3]) or 0; o.cy = tonumber(p[4]) or 0; c.others[p[2]] = o
	elseif k == "T" and p[3] then c.teamPicked = tonumber(p[2]) or 0; c.teamGoal = tonumber(p[3]) or R.TEAM_GOAL
	elseif k == "Q" and p[4] then c.voting = true; c.voteYes = tonumber(p[2]); c.voteNo = tonumber(p[3]); c.voteTotal = tonumber(p[4])
	elseif k == "K" and p[2] then c.voting = false; c.lastVoteResult = tonumber(p[2])
	elseif k == "Z" then c.closed = true end
end

-- ---------------------------------------------------------------- 遊戲這邊（跟 C++ room_game.h 一樣）
G.RR_NONE, G.RR_HOST, G.RR_CLIENT = 0, 1, 2
G.roomRole = G.RR_NONE
G.rHost = nil
G.rCli = NewClient()
G.rCode, G.rPeer, G.rStatus, G.rEntry = "", "", "", ""
G.rEntering, G.rBusy, G.rPublic, G.rIVoted = false, false, true, false
G.rList = {}
G.rListT, G.rCurT, G.rBeatT, G.rCurX, G.rCurY, G.rLastPlayers, G.rSessPicked, G.rSessEarned = 0, 0, 0, -1, -1, -1, 0, 0
local lastCx, lastCy = -1, -1

local function MyPeer()
	if G.rPeer == "" then
		local a = "abcdefghijkmnpqrstuvwxyz23456789"
		local t = {}
		for i = 1, 10 do local k = math.random(1, 32); t[i] = string.sub(a, k, k) end
		G.rPeer = table.concat(t)
	end
	return G.rPeer
end
function G.InRoom() return G.roomRole ~= G.RR_NONE end
local function RoomCredit(tp, base, x, y)
	local S = G.S
	local d = G.TD[tp]; if not d then return end
	local v = G.lround(base * (1 + 0.1 * S.upValue))
	S.money = S.money + v; S.earned = S.earned + v; S.picked = S.picked + 1; S.globalPend = S.globalPend + 1
	if S.found[tp] == 0 then G.Float(x, y - 14, "圖鑑新增：" .. d.name, 0x9fffb0, G.F_SMALL) end
	S.found[tp] = S.found[tp] + 1
	G.QuestEvent(G.Q_PICK, 1); if d.rare then G.QuestEvent(G.Q_RARE, 1) end
	G.AddXp(d.xp)
	G.rSessPicked = G.rSessPicked + 1; G.rSessEarned = G.rSessEarned + v
	G.Float(x, y - 6, WF("+$%d", v), 0xffe25a, G.F_SMALL)
	G.Burst(x + 3, y + 3, 0xffffff, 6)
	G.P_Beep(3)
	G.dirty = true; G.CheckAch()
end
local function RoomReset()
	G.rHost = nil; G.rCli = NewClient()
	G.roomRole = G.RR_NONE; G.rCode = ""; G.rBusy = false; G.rIVoted = false; G.rLastPlayers = -1
end
local function RoomToTitle(msg)
	if G.scene == G.SC_ROOM then G.scene = G.SC_TITLE; G.ov = G.OV_NONE end
	if msg and msg ~= "" then G.Toast(msg, 3500) end
end
local function RoomEnterScene()
	G.scene = G.SC_ROOM; G.ov = G.OV_NONE; G.rSessPicked = 0; G.rSessEarned = 0
	if G.roomRole == G.RR_HOST and G.rHost then G.rHost:Return() end
end
local function RoomOpen(pub)
	if G.rBusy then return end
	local nm = string.match(G.Nick(), "^(.-)#") or G.Nick()
	G.rPublic = pub; G.rBusy = true; G.rStatus = "開房中…"
	G.P_Room("open\n" .. MyPeer() .. "\n" .. (pub and "1" or "0") .. "\n" .. nm .. "的房間")
end
local function RoomJoin(code)
	if G.rBusy or #code ~= 6 then return end
	G.rBusy = true; G.rCode = code; G.rStatus = "連線到房主中…"
	G.P_Room("join\n" .. MyPeer() .. "\n" .. code)
end
local function RoomLeave()
	if G.roomRole == G.RR_CLIENT then
		G.P_Room("send\nhost\nB"); G.P_Room("leave")
		RoomReset(); RoomToTitle("已離開房間")
	elseif G.roomRole == G.RR_HOST and G.rHost then
		G.rHost:ToBackground(G.Now())
		RoomToTitle("房間 " .. G.rCode .. " 會在背景繼續開著")
	end
end
local function RoomVote(yes)
	if G.roomRole == G.RR_CLIENT then G.P_Room("send\nhost\nV " .. (yes and "1" or "0")); G.rIVoted = true
	elseif G.rHost and G.rHost.voting then
		G.rHost.players[R.HOST_ID].vote = yes and 1 or 0; G.rHost:CheckVote(G.Now()); G.rIVoted = true
	end
end
function G.RoomTrashList()
	local L = {}
	if G.roomRole == G.RR_HOST and G.rHost then for _, t in ipairs(G.rHost.trash) do table.insert(L, t) end
	else for _, t in pairs(G.rCli.trash) do table.insert(L, t) end end
	table.sort(L, function(a, b) return a.y + G.TD[a.type].spr.h < b.y + G.TD[b.type].spr.h end)
	return L
end
function G.RoomClick(lx, ly)
	local L = G.RoomTrashList()
	for i = #L, 1, -1 do
		local t = L[i]
		local s = G.TD[t.type].spr
		if lx >= t.x - 1 and lx < t.x + s.w + 1 and ly >= t.y - 1 and ly < t.y + s.h + 1 then
			if G.roomRole == G.RR_HOST then
				if G.rHost:Pick(G.rHost.players[R.HOST_ID], t.id) then RoomCredit(t.type, G.TD[t.type].value, t.x, t.y) end
			else G.P_Room("send\nhost\nP " .. t.id) end
			return
		end
	end
end
function G.RoomMouseMove(lx, ly)
	if G.scene ~= G.SC_ROOM then return end
	G.rCurX = floor(lx); G.rCurY = floor(ly)
end
local function ClientLine(line)
	local tp, x, y, earned = -1, 0, 0, G.rCli.myEarned
	if string.sub(line, 1, 1) == "R" then
		local id = tonumber(string.match(line, "^R (%d+)"))
		local t = id and G.rCli.trash[id]
		if t then tp, x, y = t.type, t.x, t.y end
	end
	local wasClosed = G.rCli.closed
	ClientMsg(G.rCli, line)
	if G.rCli.myEarned > earned and tp >= 0 then RoomCredit(tp, G.rCli.myEarned - earned, x, y) end
	local k = string.sub(line, 1, 1)
	if k == "K" then G.rIVoted = false; G.Toast(line == "K 1" and "投票通過，房間要關了" or "投票沒通過，房間繼續開著", 3000) end
	if k == "J" then local q = Split(line, 3); if q[2] ~= G.rCli.me and q[3] then G.Toast(q[3] .. " 加入了房間", 1800) end end
	if not wasClosed and G.rCli.closed then G.P_Room("leave"); RoomReset(); RoomToTitle("房間已關閉") end
end
function G.Game_RoomEvent(ev)
	local head, rest = string.match(ev, "^([^\n]*)\n?(.*)$")
	if head == "list" then
		G.rList = {}
		for line in string.gmatch(rest, "[^\n]+") do
			local code, name, pl, mx = string.match(line, "^(%d+)\t([^\t]*)\t(%d+)\t(%d+)$")
			if code then table.insert(G.rList, { code = code, name = name, players = tonumber(pl), max = tonumber(mx) }) end
		end
		if not G.InRoom() and not G.rBusy then G.rStatus = #G.rList == 0 and "這台伺服器現在沒有公開房間，自己開一間吧！" or "" end
	elseif string.sub(head, 1, 6) == "opened" then
		G.rCode = string.sub(head, 8)
		G.rHost = R.NewHost(G.Nick(), G.Nick(), G.Now(), math.random(1, 2000000000))
		G.rHost:Take()
		G.roomRole = G.RR_HOST; G.rBusy = false; G.rStatus = ""
		RoomEnterScene()
		G.Toast("房間開好了！房號 " .. G.rCode .. (G.rPublic and "（公開）" or "（私人，告訴同一台伺服器的朋友房號）"), 4000)
		G.P_Beep(1)
	elseif head == "joined" then
		G.roomRole = G.RR_CLIENT; G.rBusy = false; G.rStatus = ""; G.rCli = NewClient()
		G.P_Room("send\nhost\nH " .. G.Nick())
		RoomEnterScene()
	elseif string.sub(head, 1, 3) == "msg" then
		local from = string.sub(head, 5)
		for line in string.gmatch(rest, "[^\n]+") do
			if G.roomRole == G.RR_HOST and G.rHost then G.rHost:OnMessage(from, line, G.Now())
			elseif G.roomRole == G.RR_CLIENT then ClientLine(line) end
		end
	elseif string.sub(head, 1, 4) == "drop" then
		if G.rHost then G.rHost:Leave(string.sub(head, 6), G.Now(), false) end
	elseif head == "lost" then
		if G.roomRole == G.RR_CLIENT then RoomReset(); RoomToTitle("和房主斷線了，房間可能已經關閉") end
	elseif string.sub(head, 1, 5) == "error" then
		G.rBusy = false
		G.rStatus = #head > 6 and string.sub(head, 7) or "連線失敗"
		if G.ov ~= G.OV_ROOM then G.Toast(G.rStatus, 3500) end
	end
end
function G.RoomUpdate()
	local now = G.Now()
	if G.ov == G.OV_ROOM and not G.InRoom() and not G.rBusy and now - G.rListT > 8000 then G.rListT = now; G.P_Room("list") end
	if G.roomRole == G.RR_HOST and G.rHost then
		local h = G.rHost
		if G.scene == G.SC_ROOM and G.rCurX >= 0 and now - G.rCurT > 120 then
			G.rCurT = now
			local me = h.players[R.HOST_ID]
			if me.cx ~= G.rCurX or me.cy ~= G.rCurY then me.cx = G.rCurX; me.cy = G.rCurY; h:Send("*", string.format("U %s %d %d", R.HOST_ID, me.cx, me.cy)) end
		end
		h:Tick(now)
		local batch, order = {}, {}
		for _, o in ipairs(h:Take()) do
			if not batch[o.to] then batch[o.to] = {}; table.insert(order, o.to) end
			table.insert(batch[o.to], o.msg)
		end
		for _, to in ipairs(order) do G.P_Room("send\n" .. to .. "\n" .. table.concat(batch[to], "\n")) end
		local n = h:Online()
		if n ~= G.rLastPlayers or now - G.rBeatT > 5000 then G.rLastPlayers = n; G.rBeatT = now; G.P_Room("players\n" .. n) end
		if h.closed then G.P_Room("close"); RoomReset(); RoomToTitle("房間已關閉")
		else
			if not h.voting and G.rIVoted then G.rIVoted = false end
			if h.background and G.scene == G.SC_ROOM then RoomToTitle("投票沒通過，房間 " .. G.rCode .. " 在背景繼續開著") end
		end
	elseif G.roomRole == G.RR_CLIENT and G.scene == G.SC_ROOM and G.rCurX >= 0 and now - G.rCurT > 150 then
		if G.rCurX ~= lastCx or G.rCurY ~= lastCy then
			lastCx, lastCy = G.rCurX, G.rCurY; G.rCurT = now
			G.P_Room(string.format("send\nhost\nC %d %d", lastCx, lastCy))
		end
	end
end
function G.RoomOnButton(id)
	if id == G.B_ROOM then
		G.ov = G.OV_ROOM; G.rEntering = false; G.rEntry = ""
		if not G.InRoom() then G.rStatus = "載入房間中…"; G.P_Room("list"); G.rListT = G.Now() end
	elseif id == G.B_ROOM_OPEN then RoomOpen(true)
	elseif id == G.B_ROOM_OPENPRIV then RoomOpen(false)
	elseif id == G.B_ROOM_CODE then G.rEntering = true; G.rEntry = ""; G.rStatus = ""
	elseif id == G.B_ROOM_BACK then G.rEntering = false
	elseif id == G.B_ROOM_REFRESH then G.rListT = G.Now(); G.rStatus = "重新整理中…"; G.P_Room("list")
	elseif id == G.B_ROOM_RETURN then RoomEnterScene()
	elseif id == G.B_ROOM_CLOSE then if G.rHost then G.rHost:RequestClose(G.Now()); G.rIVoted = true end
	elseif id == G.B_ROOM_LEAVE then RoomLeave()
	elseif id == G.B_ROOM_YES then RoomVote(true)
	elseif id == G.B_ROOM_NO then RoomVote(false)
	elseif id == G.B_RKDEL then G.rEntry = string.sub(G.rEntry, 1, -2)
	elseif id == G.B_RKGO then RoomJoin(G.rEntry)
	elseif id >= G.B_RK0 and id <= G.B_RK0 + 9 then if #G.rEntry < 6 then G.rEntry = G.rEntry .. tostring(id - G.B_RK0) end
	elseif id >= G.B_RJ0 and id < G.B_RJ0 + 4 then local r = G.rList[id - G.B_RJ0 + 1]; if r then RoomJoin(r.code) end
	else return false end
	return true
end
function G.RoomKey(key)
	if G.ov ~= G.OV_ROOM or not G.rEntering then return false end
	if key >= 48 and key <= 57 then if #G.rEntry < 6 then G.rEntry = G.rEntry .. string.char(key) end; return true end
	if key == 8 then G.rEntry = string.sub(G.rEntry, 1, -2); return true end
	if key == 13 then RoomJoin(G.rEntry); return true end
	if key == 27 then G.rEntering = false; return true end
	return false
end

return G
