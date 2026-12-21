--!nonstrict
--!native
-- 海灘撿瓶子 Roblox 版：平台層（跟 C++ 的 win/android/web 一樣，只負責畫面、文字、輸入、聲音、存檔）
local Players = game:GetService("Players")
local RS = game:GetService("ReplicatedStorage")
local RunService = game:GetService("RunService")
local UIS = game:GetService("UserInputService")
local TextService = game:GetService("TextService")
local AssetService = game:GetService("AssetService")
local SoundService = game:GetService("SoundService")
local StarterGui = game:GetService("StarterGui")
local TweenService = game:GetService("TweenService")

local player = Players.LocalPlayer
local folder = RS:WaitForChild("BeachTrash")
local G = require(folder:WaitForChild("Game"):WaitForChild("Render"))
local AUDIO = require(folder:WaitForChild("Audio"))
local remotes = folder:WaitForChild("Remotes")
local RF_Load = remotes:WaitForChild("Load")
local RE_Save = remotes:WaitForChild("Save")
local RF_Http = remotes:WaitForChild("Http")
local RF_Filter = remotes:WaitForChild("FilterName")
local RE_Room = remotes:WaitForChild("Room")

local floor, max, min = math.floor, math.max, math.min
local band, rshift, lshift, bor = bit32.band, bit32.rshift, bit32.lshift, bit32.bor
local LW, LH = G.LW, G.LH

-- 只留 Roblox 左上角的系統選單，其他內建介面（聊天、玩家列表…）都關掉，畫面跟 C++ 版一樣
pcall(function() StarterGui:SetCoreGuiEnabled(Enum.CoreGuiType.All, false) end)

-- ================================================================ 平台函式
local T0 = os.clock()
function G.Now() return floor((os.clock() - T0) * 1000) + 1000 end
function G.P_IsMobile() return true end      -- 介面用手機版（有「拿袋子」按鈕、遊戲內回收桶）
function G.P_IsWeb() return false end
function G.P_IsDemo() return false end
function G.P_Fullscreen() return true end
function G.P_CanExit() return false end
function G.P_ToggleFullscreen() end
function G.P_ShowMenu() end
function G.P_Exit() end
function G.P_Minimize() end
function G.P_OpenUrl(_) end
function G.P_Popup(s) G.CorePopup(s) end

-- 存檔：交給伺服器存 DataStore（太頻繁的話 1.5 秒內只送最後一次）
local pendingSave, saveAt = nil, 0
function G.P_SaveFile(s) pendingSave = s; if saveAt == 0 then saveAt = os.clock() + 1.5 end end
local function FlushSave()
	if pendingSave then
		local needPush = G.syncDirty or G.syncDirtyFlag
		RE_Save:FireServer(pendingSave, needPush and true or false)
		pendingSave = nil
	end
	saveAt = 0
end

-- 網路：伺服器代理到 https://beachtrash.huhm.cc（Roblox 用戶端不能直接連外）
function G.P_Http(req, method, path, body, _blocking)
	task.spawn(function()
		local ok, status, resp = pcall(function() return RF_Http:InvokeServer(method, path, body or "") end)
		if not ok then status, resp = 0, "" end
		G.Game_HttpDone(req, tonumber(status) or 0, resp or "")
	end)
end

-- 多人房間：指令交給伺服器轉送（同一台 Roblox 伺服器的玩家之間），結果在下一幀交回遊戲
local roomEvents = {}
function G.P_Room(cmd) RE_Room:FireServer(cmd) end
RE_Room.OnClientEvent:Connect(function(ev) if type(ev) == "string" then table.insert(roomEvents, ev) end end)
RunService.Heartbeat:Connect(function()
	if #roomEvents == 0 then return end
	local list = roomEvents; roomEvents = {}
	for _, ev in ipairs(list) do G.Game_RoomEvent(ev) end
end)

-- 自己取的名字先給 Roblox 過濾，被改過（有不能用的字）就不接受
function G.P_FilterName(n, cb)
	task.spawn(function()
		local ok, res = pcall(function() return RF_Filter:InvokeServer(n) end)
		cb(ok and res == true)
	end)
end

-- 文字寬度：用跟畫面一樣的字型量（放大量再縮回邏輯像素）
local FONT_ENUM = Enum.Font.GothamBold
pcall(function() FONT_ENUM = Enum.Font.BuilderSansBold end)
local measureCache, measureCount = {}, 0
function G.MeasureW(font, s)
	local key = font .. "\0" .. s
	local v = measureCache[key]
	if v then return v end
	local px = G.FONT_PX[font]
	local ok, sz = pcall(TextService.GetTextSize, TextService, s, 100, FONT_ENUM, Vector2.new(100000, 1000))
	v = ok and sz.X * px / 100 or utf8.len(s) * px
	measureCount = measureCount + 1
	if measureCount > 4000 then table.clear(measureCache); measureCount = 0 end
	measureCache[key] = v
	return v
end

-- ================================================================ 聲音（C++ 合成器預先做好的音檔）
local soundFolder = Instance.new("Folder")
soundFolder.Name = "BeachTrashSounds"
soundFolder.Parent = SoundService
local function MakeSound(name, region, looped, vol)
	if not AUDIO.id or AUDIO.id == 0 then return nil end
	local s = Instance.new("Sound")
	s.Name = name
	s.SoundId = "rbxassetid://" .. tostring(AUDIO.id)
	s.PlaybackRegionsEnabled = true
	s.PlaybackRegion = NumberRange.new(region[1], region[2])
	if looped then s.LoopRegion = NumberRange.new(region[1], region[2]) end
	s.Looped = looped
	s.Volume = vol
	s.Parent = soundFolder
	return s
end
local music, sfx = {}, {}
for i = 0, 3 do music[i] = MakeSound("music" .. i, AUDIO.music[i + 1], true, 0) end
for i = 0, 4 do sfx[i] = MakeSound("sfx" .. i, AUDIO.sfx[i + 1], false, AUDIO.sfxVolume) end
function G.P_Beep(k)
	if G.S.mute then return end
	local s = sfx[k]
	if not s then return end
	local c = s:Clone()   -- 同一個音效可以重疊播放
	c.Parent = soundFolder
	c:Play()
	task.delay(1.5, function() c:Destroy() end)
end
local curTrack, musicWanted = -1, false
local function MusicTick()
	local want = (not G.S.musicOff) and G.scene ~= G.SC_LOADING
	local track = G.musicTrack
	if track ~= curTrack or want ~= musicWanted then
		for i = 0, 3 do
			local s = music[i]
			if s then
				local on = want and i == track
				if on then
					if i ~= curTrack then s.TimePosition = s.PlaybackRegion.Min end
					if not s.IsPlaying then s:Play() end
					TweenService:Create(s, TweenInfo.new(0.4), { Volume = AUDIO.musicVolume }):Play()
				elseif s.IsPlaying then
					local tw = TweenService:Create(s, TweenInfo.new(0.4), { Volume = 0 })
					tw.Completed:Connect(function() if s.Volume <= 0.001 then s:Stop() end end)
					tw:Play()
				end
			end
		end
		curTrack = track; musicWanted = want
	end
end

-- ================================================================ 畫面
local gui = Instance.new("ScreenGui")
gui.Name = "BeachTrash"
gui.ResetOnSpawn = false
gui.ZIndexBehavior = Enum.ZIndexBehavior.Sibling
gui.ScreenInsets = Enum.ScreenInsets.CoreUISafeInsets   -- 避開 Roblox 左上角的系統按鈕
gui.DisplayOrder = 10
gui.Parent = player:WaitForChild("PlayerGui")

local back = Instance.new("Frame")
back.Name = "Back"
back.BackgroundColor3 = Color3.fromRGB(10, 16, 32)
back.BorderSizePixel = 0
back.Size = UDim2.fromScale(1, 1)
back.Parent = gui

local canvasImg = Instance.new("ImageLabel")
canvasImg.Name = "Canvas"
canvasImg.BackgroundTransparency = 1
canvasImg.BorderSizePixel = 0
canvasImg.ResampleMode = Enum.ResamplerMode.Pixelated
canvasImg.AnchorPoint = Vector2.new(0.5, 0.5)
canvasImg.Position = UDim2.fromScale(0.5, 0.5)
canvasImg.Parent = back

local function SideStrip(name, anchorX)
	local l = Instance.new("ImageLabel")
	l.Name = name
	l.BackgroundTransparency = 1
	l.BorderSizePixel = 0
	l.ResampleMode = Enum.ResamplerMode.Pixelated
	l.ScaleType = Enum.ScaleType.Tile
	l.AnchorPoint = Vector2.new(anchorX, 0.5)
	l.Parent = back
	return l
end
local leftStrip, rightStrip = SideStrip("LeftSide", 1), SideStrip("RightSide", 0)

local textLayer = Instance.new("Frame")
textLayer.Name = "Text"
textLayer.BackgroundTransparency = 1
textLayer.Size = UDim2.fromScale(1, 1)
textLayer.ClipsDescendants = false
textLayer.ZIndex = 2
textLayer.Parent = canvasImg

-- 接住所有點擊（也讓 Roblox 不會拿去轉鏡頭）
local hit = Instance.new("TextButton")
hit.Name = "Input"
hit.BackgroundTransparency = 1
hit.Text = ""
hit.AutoButtonColor = false
hit.Size = UDim2.fromScale(1, 1)
hit.ZIndex = 5
hit.Parent = back

local editable, sideL, sideR
do
	local ok, err = pcall(function()
		editable = AssetService:CreateEditableImage({ Size = Vector2.new(LW, LH) })
		sideL = AssetService:CreateEditableImage({ Size = Vector2.new(40, LH) })
		sideR = AssetService:CreateEditableImage({ Size = Vector2.new(40, LH) })
	end)
	if ok and editable then
		canvasImg.ImageContent = Content.fromObject(editable)
		leftStrip.ImageContent = Content.fromObject(sideL)
		rightStrip.ImageContent = Content.fromObject(sideR)
	else
		warn("[BeachTrash] EditableImage 無法建立：", err)
		local msg = Instance.new("TextLabel")
		msg.Size = UDim2.fromScale(1, 1); msg.BackgroundTransparency = 1; msg.TextScaled = true
		msg.TextColor3 = Color3.new(1, 1, 1)
		msg.Text = "畫面無法顯示：遊戲擁有者需要在 Game Settings → Security 開啟 EditableImage（需 13 歲以上並完成身分驗證）"
		msg.Parent = back
	end
end

local pixBuf = buffer.create(LW * LH * 4)
local sideBufL, sideBufR = buffer.create(40 * LH * 4), buffer.create(40 * LH * 4)
local function rgba(v) return bor(rshift(v, 16), band(v, 0xff00), lshift(band(v, 0xff), 16), 0xff000000) end
local lastSideTheme = -1
local function UpdateSides()
	if not sideL or lastSideTheme == G.themeIdx then return end
	lastSideTheme = G.themeIdx
	local bg = G.bg.p
	for y = 0, LH - 1 do
		for j = 0, 39 do
			local l = G.Mix(bg[y * LW + (2 + 39 - j) + 1], 0x0a1020, 0.45)
			local r = G.Mix(bg[y * LW + (LW - 3 - j) + 1], 0x0a1020, 0.45)
			buffer.writeu32(sideBufL, (y * 40 + j) * 4, rgba(l))
			buffer.writeu32(sideBufR, (y * 40 + j) * 4, rgba(r))
		end
	end
	sideL:WritePixelsBuffer(Vector2.zero, Vector2.new(40, LH), sideBufL)
	sideR:WritePixelsBuffer(Vector2.zero, Vector2.new(40, LH), sideBufR)
end

local scale, ox, oy = 1, 0, 0
local function Layout()
	local sz = back.AbsoluteSize
	if sz.X <= 0 or sz.Y <= 0 then return end
	scale = min(sz.X / LW, sz.Y / LH)
	local w, h = LW * scale, LH * scale
	canvasImg.Size = UDim2.fromOffset(w, h)
	ox, oy = (sz.X - w) / 2, (sz.Y - h) / 2
	local tile = 3 * 40
	local side = math.ceil(ox / tile) * tile
	leftStrip.Size = UDim2.fromOffset(side, h); leftStrip.Position = UDim2.new(0, ox, 0.5, 0)
	rightStrip.Size = UDim2.fromOffset(side, h); rightStrip.Position = UDim2.new(0, ox + w, 0.5, 0)
	leftStrip.TileSize = UDim2.fromOffset(tile, h); rightStrip.TileSize = UDim2.fromOffset(tile, h)
	leftStrip.Visible = ox >= 1; rightStrip.Visible = ox >= 1
end
back:GetPropertyChangedSignal("AbsoluteSize"):Connect(Layout)

-- 文字：跟 C++ 的 SR_Compose 一樣（深色描邊、置中/靠左/靠右）
local labels, labelState = {}, {}
local function GetLabel(i)
	local l = labels[i]
	if l then return l end
	l = Instance.new("TextLabel")
	l.BackgroundTransparency = 1
	l.BorderSizePixel = 0
	l.Font = FONT_ENUM
	l.TextWrapped = false
	l.TextTruncate = Enum.TextTruncate.None
	l.TextYAlignment = Enum.TextYAlignment.Center
	l.RichText = false
	l.ZIndex = 3
	local st = Instance.new("UIStroke")
	st.Color = Color3.fromRGB(10, 14, 24)
	st.LineJoinMode = Enum.LineJoinMode.Miter
	st.Parent = l
	l.Parent = textLayer
	labels[i] = l
	labelState[i] = {}
	return l
end
local ALIGN = { [0] = Enum.TextXAlignment.Center, Enum.TextXAlignment.Left, Enum.TextXAlignment.Right }
local colCache = {}
local function C3(v)
	local c = colCache[v]
	if not c then c = Color3.fromRGB(rshift(v, 16) % 256, rshift(v, 8) % 256, v % 256); colCache[v] = c end
	return c
end
local usedLabels = 0
local function DrawTexts()
	local texts = G.texts
	local stroke = max(1, math.round(scale * 0.45))
	for i, t in ipairs(texts) do
		local l = GetLabel(i)
		local s = labelState[i]
		local x0, y0 = math.round(t.x0 * scale), math.round(t.y0 * scale)
		local w, h = math.round((t.x1 - t.x0) * scale), math.round((t.y1 - t.y0) * scale)
		local size = max(4, math.round(G.FONT_PX[t.font] * scale))
		if s.x ~= x0 or s.y ~= y0 or s.w ~= w or s.h ~= h then
			l.Position = UDim2.fromOffset(x0, y0); l.Size = UDim2.fromOffset(w, h)
			s.x, s.y, s.w, s.h = x0, y0, w, h
		end
		if s.s ~= t.s then l.Text = t.s; s.s = t.s end
		if s.col ~= t.col then l.TextColor3 = C3(t.col); s.col = t.col end
		if s.size ~= size then l.TextSize = size; s.size = size end
		if s.al ~= t.align then l.TextXAlignment = ALIGN[t.align] or ALIGN[0]; s.al = t.align end
		if s.st ~= stroke then l:FindFirstChildOfClass("UIStroke").Thickness = stroke; s.st = stroke end
		if not s.vis then l.Visible = true; s.vis = true end
	end
	for i = #texts + 1, usedLabels do
		if labelState[i].vis then labels[i].Visible = false; labelState[i].vis = false end
	end
	usedLabels = max(usedLabels, #texts)
end

-- 取名字用的 Roblox 文字框（支援中文輸入法）
local nameBox = Instance.new("TextBox")
nameBox.Name = "NameBox"
nameBox.BackgroundTransparency = 1
nameBox.ClearTextOnFocus = false
nameBox.TextColor3 = Color3.new(1, 1, 1)
nameBox.PlaceholderText = "點這裡打名字"
nameBox.PlaceholderColor3 = Color3.fromRGB(140, 150, 176)
nameBox.Font = FONT_ENUM
nameBox.TextXAlignment = Enum.TextXAlignment.Left
nameBox.ZIndex = 10
nameBox.Visible = false
nameBox.Text = ""
nameBox.Parent = back
local boxShown = false
nameBox:GetPropertyChangedSignal("Text"):Connect(function()
	local clean = G.form == G.FORM_CODE and G.CleanCode(nameBox.Text) or G.CleanName(nameBox.Text)
	if clean ~= nameBox.Text then nameBox.Text = clean end
	G.fv[0] = clean
end)
nameBox.FocusLost:Connect(function(enter) if enter then G.FormSubmit() end end)
local function UpdateNameBox()
	local r = G.textBoxRect
	if r then
		if not boxShown then
			nameBox.Text = G.fv[0] or ""; boxShown = true
			nameBox.PlaceholderText = G.form == G.FORM_CODE and "點這裡輸入兌換碼" or "點這裡打名字"
		end
		nameBox.Position = UDim2.fromOffset(ox + r[1] * scale, oy + r[2] * scale)
		nameBox.Size = UDim2.fromOffset((r[3] - r[1]) * scale, (r[4] - r[2]) * scale)
		nameBox.TextSize = math.max(8, math.round(G.FONT_PX[1] * scale))
		nameBox.Visible = true
	elseif boxShown then
		boxShown = false; nameBox.Visible = false; nameBox:ReleaseFocus()
	end
end

local canvas = G.NewCanvas(LW, LH)
local rgbaCache, rgbaN = {}, 0
local function Present()
	if not editable then return end
	local p = canvas.p
	local buf = pixBuf
	local cache = rgbaCache
	local writeu32 = buffer.writeu32
	for i = 1, LW * LH do
		local v = p[i]
		local q = cache[v]
		if not q then
			q = bor(rshift(v, 16), band(v, 0xff00), lshift(band(v, 0xff), 16), 0xff000000)
			rgbaN = rgbaN + 1
			if rgbaN > 20000 then table.clear(cache); rgbaN = 0 end
			cache[v] = q
		end
		writeu32(buf, i * 4 - 4, q)
	end
	editable:WritePixelsBuffer(Vector2.zero, Vector2.new(LW, LH), buf)
end

-- ================================================================ 輸入
local function ToLogical(pos)
	local ap = canvasImg.AbsolutePosition
	return (pos.X - ap.X) / scale, (pos.Y - ap.Y) / scale
end
local activeTouch = nil
local mouseDown = false
hit.InputBegan:Connect(function(input)
	local t = input.UserInputType
	if t == Enum.UserInputType.MouseButton1 or (t == Enum.UserInputType.Touch and not activeTouch) then
		if t == Enum.UserInputType.Touch then activeTouch = input else mouseDown = true end
		local lx, ly = ToLogical(input.Position)
		G.mouseIn = true
		G.Game_MouseMove(lx, ly)
		G.Game_MouseDown(lx, ly)
	end
end)
UIS.InputChanged:Connect(function(input)
	local t = input.UserInputType
	if t == Enum.UserInputType.MouseMovement or (t == Enum.UserInputType.Touch and input == activeTouch) then
		local lx, ly = ToLogical(input.Position)
		G.Game_MouseMove(lx, ly)
	end
end)
UIS.InputEnded:Connect(function(input)
	local t = input.UserInputType
	if (t == Enum.UserInputType.MouseButton1 and mouseDown) or (t == Enum.UserInputType.Touch and input == activeTouch) then
		local lx, ly = ToLogical(input.Position)
		G.Game_MouseUp(lx, ly)
		if t == Enum.UserInputType.Touch then
			activeTouch = nil
			G.mouseIn = false; G.mx = -100; G.my = -100   -- 手指放開就不算停在按鈕上
		else
			mouseDown = false
		end
	end
end)
UIS.WindowFocusReleased:Connect(function() mouseDown = false; activeTouch = nil; G.Game_CancelDrag() end)
local KEYS = {
	[Enum.KeyCode.Backspace] = 8, [Enum.KeyCode.Return] = 13, [Enum.KeyCode.KeypadEnter] = 13, [Enum.KeyCode.P] = 80,
}
for d = 0, 9 do
	KEYS[Enum.KeyCode[({ "Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine" })[d + 1]]] = 48 + d
	KEYS[Enum.KeyCode["Keypad" .. ({ "Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine" })[d + 1]]] = 48 + d
end
UIS.InputBegan:Connect(function(input, processed)
	if processed or input.UserInputType ~= Enum.UserInputType.Keyboard then return end
	local k = KEYS[input.KeyCode]
	if k then G.Game_Key(k) end
end)

-- ================================================================ 開始
local saveData = ""
do
	local ok, data = pcall(function() return RF_Load:InvokeServer() end)
	if ok and type(data) == "string" then saveData = data end
end
G.Game_Init(saveData)
Layout()
print("[BeachTrash] 海灘撿瓶子 Roblox 版啟動完成")

local renderAcc, lastAutoSave, renderCost = 0, os.clock(), 0
RunService.RenderStepped:Connect(function(dt)
	G.Game_Update()
	MusicTick()
	if os.clock() - lastAutoSave > 5 then
		lastAutoSave = os.clock()
		if G.dirty and G.scene ~= G.SC_LOADING then G.SaveNow() end
	end
	if saveAt ~= 0 and os.clock() >= saveAt then FlushSave() end
	renderAcc = renderAcc + dt
	if renderAcc < max(1 / 31, renderCost * 2) then return end   -- 最多 30 fps；電腦慢時自動降低，點擊一定有反應
	renderAcc = 0
	local rt0 = os.clock()
	G.Game_Render(canvas)
	UpdateSides()
	Present()
	DrawTexts()
	UpdateNameBox()
	local cost = os.clock() - rt0
	renderCost = renderCost * 0.8 + cost * 0.2
	if cost > 0.1 then warn(string.format("[BeachTrash] 慢的一幀 %.0f ms（scene %d ov %d）", cost * 1000, G.scene, G.ov)) end
end)
-- 離開前把最後的進度送出去（伺服器另外每 30 秒、離開時都會寫 DataStore）
Players.LocalPlayer.AncestryChanged:Connect(function() if G.dirty then G.SaveNow() end FlushSave() end)
