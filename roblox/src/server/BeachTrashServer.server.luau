--!nonstrict
-- 海灘撿瓶子 Roblox 版：伺服器（DataStore 存檔 + 代理官網 API：同步碼、排行榜、全球計數）
local Players = game:GetService("Players")
local RS = game:GetService("ReplicatedStorage")
local HttpService = game:GetService("HttpService")
local TextService = game:GetService("TextService")
local DataStoreService = game:GetService("DataStoreService")

local BASE = "https://beachtrash.huhm.cc"
local folder = RS:WaitForChild("BeachTrash")
local remotes = Instance.new("Folder")
remotes.Name = "Remotes"
local RF_Load = Instance.new("RemoteFunction"); RF_Load.Name = "Load"; RF_Load.Parent = remotes
local RE_Save = Instance.new("RemoteEvent"); RE_Save.Name = "Save"; RE_Save.Parent = remotes
local RF_Http = Instance.new("RemoteFunction"); RF_Http.Name = "Http"; RF_Http.Parent = remotes
local RF_Filter = Instance.new("RemoteFunction"); RF_Filter.Name = "FilterName"; RF_Filter.Parent = remotes
remotes.Parent = folder

-- 這是單人 2D 遊戲，不需要角色
Players.CharacterAutoLoads = false

local store = nil
pcall(function() store = DataStoreService:GetDataStore("BeachTrash_v1") end)
local function Key(p) return "u" .. tostring(p.UserId) end

local saves = {}      -- [player] = { data = string, dirty = bool, push = bool, loaded = bool }
local function Get(p)
	local s = saves[p]
	if not s then s = { data = "", dirty = false, push = false, loaded = false }; saves[p] = s end
	return s
end

local function LoadFor(p)
	local s = Get(p)
	if s.loaded then return s.data end
	if store then
		for _ = 1, 3 do
			local ok, v = pcall(function() return store:GetAsync(Key(p)) end)
			if ok then
				s.data = type(v) == "string" and v or ""
				break
			end
			task.wait(1)
		end
	end
	s.loaded = true
	return s.data
end
RF_Load.OnServerInvoke = function(p) return LoadFor(p) end

local function WriteFor(p)
	local s = saves[p]
	if not s or not s.dirty or not store then return end
	local data = s.data
	local ok, err = pcall(function() store:SetAsync(Key(p), data, { p.UserId }) end)
	if ok then s.dirty = false else warn("[BeachTrash] 存檔失敗", err) end
end

RE_Save.OnServerEvent:Connect(function(p, data, push)
	if type(data) ~= "string" or #data > 200000 then return end
	local s = Get(p)
	s.data = data; s.dirty = true; s.push = push == true; s.loaded = true
end)

-- ---------------------------------------------------------------- 官網 API 代理
local ALLOWED = {
	{ "GET", "^/api/sync%?code=%d+$" }, { "PUT", "^/api/sync%?code=%d+$" }, { "PUT", "^/api/sync%?create=1&code=%d+$" },
	{ "GET", "^/api/rank%?board=%a+&dev=%d+$" }, { "POST", "^/api/rank%?board=%a+$" },
	{ "GET", "^/api/global$" }, { "POST", "^/api/global$" },
	{ "POST", "^/api/account%?a=redeem$" },
}
local function Allowed(method, path)
	for _, a in ipairs(ALLOWED) do if a[1] == method and string.match(path, a[2]) then return true end end
	return false
end
local function Request(method, path, body)
	local ok, res = pcall(function()
		return HttpService:RequestAsync({
			Url = BASE .. path, Method = method,
			Headers = { ["Content-Type"] = "text/plain; charset=utf-8" },
			Body = (method ~= "GET") and body or nil,
		})
	end)
	if not ok then warn("[BeachTrash] 連線失敗", path, res); return 0, "" end
	return res.StatusCode, res.Body or ""
end
local rate = {}   -- 每人每分鐘最多 60 次
-- ---------------------------------------------------------------- 文字過濾（Roblox 規定：給別人看的文字都要過濾）
local filterCache = {}   -- [名字] = { 過濾後, 時間 }
local function FilterFor(p, text)
	local c = filterCache[text]
	if c and os.clock() - c[2] < 300 then return c[1] end
	local ok, out = pcall(function()
		return TextService:FilterStringAsync(text, p.UserId, Enum.TextFilterContext.PublicChat):GetNonChatStringForBroadcastAsync()
	end)
	if not ok then return nil end
	filterCache[text] = { out, os.clock() }
	return out
end
RF_Filter.OnServerInvoke = function(p, text)
	if type(text) ~= "string" or #text == 0 or #text > 40 then return false end
	return FilterFor(p, text) == text
end
-- 排行榜上別人取的名字，顯示前先過濾
local function FilterRank(p, body)
	local out = {}
	for line in string.gmatch(body, "[^\n]+") do
		local rank, name, rest = string.match(line, "^(%d+)\t([^\t]*)\t(.*)$")
		if rank then
			local base, tag = string.match(name, "^(.-)(#%d+)$")
			local f = FilterFor(p, base or name)
			line = rank .. "\t" .. ((f or "???") .. (tag or "")) .. "\t" .. rest
		end
		table.insert(out, line)
	end
	return table.concat(out, "\n")
end
RF_Http.OnServerInvoke = function(p, method, path, body)
	if type(method) ~= "string" or type(path) ~= "string" or #path > 120 then return 0, "" end
	if body ~= nil and (type(body) ~= "string" or #body > 200000) then return 0, "" end
	if not Allowed(method, path) then return 0, "" end
	local now = os.clock()
	local r = rate[p]
	if not r or now - r.t0 > 60 then r = { t0 = now, n = 0 }; rate[p] = r end
	r.n = r.n + 1
	if r.n > 60 then return 429, "" end
	local st, resp = Request(method, path, body or "")
	if st == 200 and method == "GET" and string.sub(path, 1, 9) == "/api/rank" then resp = FilterRank(p, resp) end
	return st, resp
end

-- 離開時：寫 DataStore；有改動還沒上傳到雲端同步的話，替玩家上傳（跟 C++ 版關閉時的 Game_SyncFlush 一樣）
local function PushSync(s)
	if not s.push or s.data == "" then return end
	local code = string.match(s.data, "\nsync=(%d+)\n") or string.match(s.data, "^sync=(%d+)\n")
	local dev = string.match(s.data, "\ndevId=(%d+)\n") or "0"
	if not code or #code ~= 12 then return end
	local payload = string.format("%d\n%s\n", os.time(), dev) .. s.data
	Request("PUT", "/api/sync?code=" .. code, payload)
	s.push = false
end
Players.PlayerRemoving:Connect(function(p)
	local s = saves[p]
	if s then
		WriteFor(p)
		PushSync(s)
	end
	saves[p] = nil; rate[p] = nil
end)
game:BindToClose(function()
	for p, s in pairs(saves) do
		task.spawn(function() WriteFor(p); PushSync(s) end)
	end
	task.wait(3)
end)
task.spawn(function()
	while true do
		task.wait(30)
		for p in pairs(saves) do task.spawn(WriteFor, p) end
	end
end)
print("[BeachTrash] 伺服器就緒")
