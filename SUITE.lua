-- SUITE launcher with teleport persistence.
-- The full suite source is embedded so the teleport queue works even for a private GitHub repository.
local function suiteLog(message)
    local line = "[SUITE] " .. tostring(message)
    if type(print) == "function" then print(line) end
    if type(warn) == "function" then warn(line) end
end
suiteLog("Launcher started")
local SUITE_SOURCE = [====[

-- Combat / Visuals / Settings suite v2 (single file, Luau, for a Roblox executor).
-- Not run in Roblox by the author of this file.
-- Executor globals used when present: Drawing, mousemoverel, hookmetamethod, getnamecallmethod,
-- checkcaller, newcclosure, writefile, readfile, listfiles, isfolder, makefolder, delfile, gethui.
-- Every feature that needs a missing global is disabled and labelled in the menu.

local Players = game:GetService("Players")
local RunService = game:GetService("RunService")
local UserInputService = game:GetService("UserInputService")
local ContextActionService = game:GetService("ContextActionService")
local HttpService = game:GetService("HttpService")
local TweenService = game:GetService("TweenService")
local VIM = game:GetService("VirtualInputManager")

local LocalPlayer = Players.LocalPlayer
local Camera = workspace.CurrentCamera


-- A queued copy can start before the destination client has finished spawning.
-- Wait for the game, local character, humanoid and root part before initializing anything.
do
	local deadline = os.clock() + 90
	local function localCharacterReady()
		local character = LocalPlayer and LocalPlayer.Character
		return character
			and character:FindFirstChildOfClass("Humanoid")
			and character:FindFirstChild("HumanoidRootPart")
	end
	while os.clock() < deadline do
		Camera = workspace.CurrentCamera
		if game:IsLoaded() and Camera and localCharacterReady() then
			break
		end
		task.wait(0.2)
	end
	if not (game:IsLoaded() and Camera and localCharacterReady()) then
		
		return
	end
	-- Give the destination a moment to finish replicating after the character spawns.
	task.wait(2)
	Camera = workspace.CurrentCamera or Camera
end

---------------------------------------------------------------------------
-- Capability flags
---------------------------------------------------------------------------

local HAS_DRAWING = typeof(Drawing) == "table" and typeof(Drawing.new) == "function"
local HAS_FS = typeof(writefile) == "function" and typeof(readfile) == "function"
	and typeof(isfolder) == "function" and typeof(makefolder) == "function"
	and typeof(listfiles) == "function"
local HAS_MOUSEMOVEREL = typeof(mousemoverel) == "function"
local HAS_HOOKS = typeof(hookmetamethod) == "function"
	and typeof(checkcaller) == "function"

local MOUSE_BACKEND = HAS_MOUSEMOVEREL and "mousemoverel" or "VirtualInputManager (fallback)"

local CONFIG_FOLDER = "AimbotSuite"
local MENU_KEY = Enum.KeyCode.RightShift
local MODES = { "Hold", "Toggle", "Always On" }
local TARGET_PARTS = {
	"Closest",
	"Head", "HumanoidRootPart",
	"UpperTorso", "LowerTorso", "Torso",
	"LeftUpperArm", "LeftLowerArm", "LeftHand",
	"RightUpperArm", "RightLowerArm", "RightHand",
	"LeftUpperLeg", "LeftLowerLeg", "LeftFoot",
	"RightUpperLeg", "RightLowerLeg", "RightFoot",
	"Left Arm", "Right Arm", "Left Leg", "Right Leg",
}
local TARGET_BODY_PARTS = {}
for _, partName in ipairs(TARGET_PARTS) do
	if partName ~= "Closest" then
		TARGET_BODY_PARTS[partName] = true
	end
end
-- Silent aim only redirects rays whose origin is this close to the camera. Uncalibrated.
local SILENT_ORIGIN_MAX_DISTANCE = 12
-- Time constant at smoothness 100, in seconds. At 2.0 the aim closes only about 63% of the gap
-- per two seconds, so it barely moves. Uncalibrated; raise it for an even heavier top end.
local SMOOTHING_MAX_TIME_CONSTANT = 2.0

local THEMES = {
	{ Name = "Slate",   Bg = Color3.fromRGB(16, 16, 20), Panel = Color3.fromRGB(24, 24, 30), Element = Color3.fromRGB(36, 36, 46), Off = Color3.fromRGB(58, 58, 70), Text = Color3.fromRGB(235, 235, 242), SubText = Color3.fromRGB(150, 150, 165), Accent = Color3.fromRGB(88, 130, 255) },
	{ Name = "Crimson", Bg = Color3.fromRGB(18, 14, 15), Panel = Color3.fromRGB(28, 20, 22), Element = Color3.fromRGB(44, 30, 33), Off = Color3.fromRGB(70, 52, 56), Text = Color3.fromRGB(245, 232, 232), SubText = Color3.fromRGB(165, 140, 142), Accent = Color3.fromRGB(255, 78, 92) },
	{ Name = "Emerald", Bg = Color3.fromRGB(13, 18, 16), Panel = Color3.fromRGB(20, 29, 25), Element = Color3.fromRGB(30, 44, 38), Off = Color3.fromRGB(50, 68, 60), Text = Color3.fromRGB(232, 244, 238), SubText = Color3.fromRGB(135, 162, 150), Accent = Color3.fromRGB(64, 220, 148) },
	{ Name = "Violet",  Bg = Color3.fromRGB(16, 14, 21), Panel = Color3.fromRGB(25, 21, 34), Element = Color3.fromRGB(38, 32, 52), Off = Color3.fromRGB(60, 52, 80), Text = Color3.fromRGB(240, 234, 250), SubText = Color3.fromRGB(150, 140, 175), Accent = Color3.fromRGB(165, 105, 255) },
	{ Name = "Mono",    Bg = Color3.fromRGB(14, 14, 14), Panel = Color3.fromRGB(22, 22, 22), Element = Color3.fromRGB(34, 34, 34), Off = Color3.fromRGB(58, 58, 58), Text = Color3.fromRGB(238, 238, 238), SubText = Color3.fromRGB(150, 150, 150), Accent = Color3.fromRGB(225, 225, 225) },
}

---------------------------------------------------------------------------
-- Unload previous copy
---------------------------------------------------------------------------

local env = (getgenv and getgenv()) or _G
if env.__SuiteUnload then
	pcall(env.__SuiteUnload)
end
-- Each execution gets a new session token. A previously queued teleport payload
-- is valid only while this exact session remains active.
env.__SuiteTeleportCancelledToken = nil
env.__SuiteTeleportSessionToken = tostring(DateTime.now().UnixTimestampMillis)
	.. "-" .. tostring(math.random(100000, 999999))
env.__SuiteTeleportQueueRegistered = nil

---------------------------------------------------------------------------
-- State
---------------------------------------------------------------------------

local function newBind(key, mode)
	return { key = key, mode = mode, holding = false, toggled = false }
end

local state = {
	autoloadReady = false,
	introComplete = false,
	combat = {
		enabled = true,
		bind = newBind(Enum.UserInputType.MouseButton2, "Hold"),
		smoothness = 50,
		stickyAim = true,
		targetPartIndex = 1,
		teamCheck = true,
		wallCheck = true,
		triggerbotEnabled = false,
		triggerbotBind = newBind(Enum.KeyCode.T, "Hold"),
		triggerbotScopeCheck = true,
		triggerbotTeamCheck = true,
		triggerbotWallCheck = true,
		triggerbotReactionTimeMs = 0,
		fovEnabled = true,
		fovRadius = 250,
	},
	silent = {
		enabled = false,
		bind = newBind(Enum.UserInputType.MouseButton1, "Always On"),
		stickyAim = true,
		targetPartIndex = 1,
		teamCheck = true,
		wallCheck = true,
		fovEnabled = true,
		fovRadius = 150,
	},
	alwaysBackstab = {
		enabled = false,
	},
	extendMeleeRange = {
		enabled = false,
		range = 10,
	},
	rapidFire = {
		enabled = false,
		intervalMs = 50,
	},
	ragebot = {
		enabled = false,
		bind = newBind(Enum.KeyCode.R, "Toggle"),
		hideIntervalMs = 0,
		attackIntervalMs = 80,
		distanceFromPlayer = 0,
		hideDuringAttack = false,
		knifeBackstab = false,
		voidhide = false,
		serverVoidEnabled = false,
		_serverVoidOrigin = nil,
		_serverVoidWasEnabled = false,
		shootAutomatically = true,
		maxDistance = 1000,
		maxDistanceEnabled = true,
		statusEnabled = false,
		adapt = false,
		_roundGate = false,
		_roundStartCFrame = nil,
	},
	movement = {
		enabled = false,
		bind = newBind(Enum.KeyCode.F, "Toggle"),
		speed = 70,
		responsiveness = 100,
		walkSpeedMultiplier = 1.0,
		walkSpeedEnabled = false,
		walkSpeedBind = newBind(Enum.KeyCode.G, "Toggle"),
		slideMultiplier = 1.0,
		slideEnabled = false,
		slideBind = newBind(Enum.KeyCode.H, "Toggle"),
		noclipEnabled = false,
		noclipBind = newBind(Enum.KeyCode.N, "Toggle"),
	},
	world = {
		ambienceEnabled = false, ambienceStrength = 50,
		exposureEnabled = false, exposure = 1.0,
		snowEnabled = false, snowAmount = 50,
		rainEnabled = false, rainAmount = 50,
		fogEnabled = false, fogIntensity = 50,
		deviceSpoofEnabled = false, deviceSpoofType = 1,
	},
	visuals = {
		espEnabled = true,
		box = true,
		skeleton = false,
		healthBar = true,
		nameTag = true,
		distance = true,
		tracer = false,
		chams = false,
		teamCheck = true,
		maxDistance = 1500,
		colors = {
			box = { r = 255, g = 255, b = 255 },
			skeleton = { r = 255, g = 255, b = 255 },
			nameTag = { r = 255, g = 255, b = 255 },
			distance = { r = 204, g = 204, b = 204 },
			healthBar = { r = 51, g = 255, b = 51 },
			healthBarBack = { r = 0, g = 0, b = 0 },
			tracer = { r = 255, g = 255, b = 255 },
			chamsFill = { r = 255, g = 60, b = 60 },
			chamsOutline = { r = 255, g = 255, b = 255 },
			fovAim = { r = 88, g = 130, b = 255 },
			fovSilent = { r = 255, g = 78, b = 92 },
			worldAmbience = { r = 190, g = 205, b = 255 },
		},
	},
	settings = { themeIndex = 1 },
	windowFocused = true,
}

local theme = THEMES[state.settings.themeIndex]
local connections = {}
local rapidFireRestore = function() end
local rapidFireHeld = false
local gui, window = nil, nil
local modalShield
local menuKeyButton
local themeBindings = {}
local refreshers = {}
local capturingBind = nil
local capturingMenuKey = false
local hookAlive = true
local silentTarget = nil
local silentTargetPlayer = nil
local combatTargetPlayer = nil
local fovCircleAim, fovCircleSilent
local stopFlight
local restoreNoclipParts
local ragebotCleanup
local perPlayerDrawings = {}
local chamsHighlights = {}

local function connect(signal, callback)
	local connection = signal:Connect(callback)
	table.insert(connections, connection)
	return connection
end

---------------------------------------------------------------------------
-- Rapid fire
---------------------------------------------------------------------------

do
-- RIVALS native rapid fire: lower the weapon data cooldown and enable
-- the game's own StartShooting hold-repeat path. No synthetic mouse events.
local rapidFirePatches = {}
local rapidFireLibrary = nil
local rapidFireNextPatchScan = 0

local function rapidFireIntervalSeconds()
	return math.clamp(tonumber(state.rapidFire.intervalMs) or 50, 10, 100) / 1000
end

local function rapidFireWrite(target, key, value)
	local fields = rapidFirePatches[target]
	local record = fields and fields[key]
	local original = record and record.original or rawget(target, key)
	if rawget(target, key) == value then
		if record then record.applied = value end
		return true
	end

	local wasReadonly = false
	if type(isreadonly) == "function" then
		pcall(function() wasReadonly = isreadonly(target) end)
	end
	local changedReadonly = false
	if wasReadonly then
		if type(setreadonly) ~= "function" then return false end
		changedReadonly = pcall(setreadonly, target, false)
		if not changedReadonly then return false end
	end

	local ok = pcall(rawset, target, key, value)
	if changedReadonly then pcall(setreadonly, target, true) end
	if not ok then return false end

	if not fields then
		fields = {}
		rapidFirePatches[target] = fields
	end
	if not record then
		record = { original = original, applied = value }
		fields[key] = record
	else
		record.applied = value
	end
	return true
end

rapidFireRestore = function()
	for target, fields in pairs(rapidFirePatches) do
		for key, record in pairs(fields) do
			-- Always restore the captured pre-Rapid-Fire value. The game may
			-- rewrite a patched cooldown while Rapid Fire is active; skipping
			-- that field would leave it fast after the feature is disabled.
			local restored = pcall(function()
				local wasReadonly = false
				if type(isreadonly) == "function" then
					wasReadonly = isreadonly(target)
				end
				local changedReadonly = false
				if wasReadonly then
					if type(setreadonly) ~= "function" then
						error("setreadonly is unavailable")
					end
					setreadonly(target, false)
					changedReadonly = true
				end
				rawset(target, key, record.original)
				if changedReadonly then
					setreadonly(target, true)
				end
			end)
			-- Keep failed records so Heartbeat can retry instead of losing
			-- the original values and leaving the weapon permanently patched.
			if restored then
				fields[key] = nil
			end
		end
		if next(fields) == nil then
			rapidFirePatches[target] = nil
		end
	end
	if next(rapidFirePatches) == nil then
		rapidFireLibrary = nil
	end
end

local function rapidFireInstallPatches()
	if type(rapidFireLibrary) ~= "table" then
		local ok, library = pcall(function()
			return require(game:GetService("ReplicatedStorage"):WaitForChild("Modules"):WaitForChild("ItemLibrary"))
		end)
		if not ok or type(library) ~= "table" or type(library.Items) ~= "table" then
			return false
		end
		rapidFireLibrary = library
	end

	local interval = rapidFireIntervalSeconds()
	local visited = {}
	local stack = { { value = rapidFireLibrary.Items, depth = 0 } }
	local changed = 0

	while #stack > 0 do
		local entry = table.remove(stack)
		local current, depth = entry.value, entry.depth
		if type(current) == "table" and not visited[current] and depth <= 10 then
			visited[current] = true

			local repeatTable = rawget(current, "InputSpammingEnabled")
			if type(repeatTable) == "table" then
				for _, repeatKey in ipairs({ "StartShooting", "StartAiming" }) do
					local repeatValue = rawget(repeatTable, repeatKey)
					if repeatValue == false or (type(repeatValue) == "number" and repeatValue >= 0 and repeatValue <= 60) then
						if rapidFireWrite(repeatTable, repeatKey, 0) then changed += 1 end
					end
				end
			end

			for key, value in pairs(current) do
				if type(key) == "string" and type(value) == "number"
					and value > 0 and value <= 5
					and key ~= "EquipCooldown"
					and (key:sub(-8) == "Cooldown" or key == "AttackDelay") then
					local fields = rapidFirePatches[current]
					local record = fields and fields[key]
					local original = record and record.original or value
					local target = math.min(original, interval)
					if rapidFireWrite(current, key, target) then changed += 1 end
				elseif type(value) == "table" then
					stack[#stack + 1] = { value = value, depth = depth + 1 }
				end
			end
		end
	end
	return changed > 0 or next(rapidFirePatches) ~= nil
end

local function rapidFireStep()
	if not state.rapidFire.enabled then
		if next(rapidFirePatches) ~= nil then rapidFireRestore() end
		return
	end
	if os.clock() >= rapidFireNextPatchScan then
		rapidFireNextPatchScan = os.clock() + 0.25
		rapidFireInstallPatches()
	end
end
connect(RunService.Heartbeat, rapidFireStep)
end -- Rapid-fire implementation scope


local function refreshAll()
	for _, fn in ipairs(refreshers) do
		fn()
	end
end

local function bindActive(bind)
	if bind.mode == "Always On" then
		return true
	elseif bind.mode == "Toggle" then
		return bind.toggled
	end
	return bind.holding
end

local function resetBind(bind)
	bind.holding = false
	bind.toggled = false
end

local function visualColor(name)
	local rgb = state.visuals.colors[name]
	if type(rgb) ~= "table" then
		return Color3.new(1, 1, 1)
	end
	return Color3.fromRGB(
		math.clamp(tonumber(rgb.r) or 255, 0, 255),
		math.clamp(tonumber(rgb.g) or 255, 0, 255),
		math.clamp(tonumber(rgb.b) or 255, 0, 255)
	)
end

---------------------------------------------------------------------------
-- Mouse lock cache (menu open = unlocked, menu closed = cached state)
---------------------------------------------------------------------------

local mouseCache = {
	captured = false,
	wasLocked = false,
	behavior = Enum.MouseBehavior.Default,
	iconEnabled = true,
}
local menuUnlockActive = false

-- Called when the menu opens: records whether the game had the mouse locked
-- (any behavior other than Default) and, if so, unlocks it.
local function releaseMouseForMenu()
	mouseCache.behavior = UserInputService.MouseBehavior
	mouseCache.iconEnabled = UserInputService.MouseIconEnabled
	mouseCache.wasLocked = mouseCache.behavior ~= Enum.MouseBehavior.Default
	mouseCache.captured = true
	menuUnlockActive = mouseCache.wasLocked
	if mouseCache.wasLocked then
		UserInputService.MouseBehavior = Enum.MouseBehavior.Default
		UserInputService.MouseIconEnabled = true
	end
end

-- Called when the menu closes (and on unload): puts back the cached state.
local function restoreMouseAfterMenu()
	if menuUnlockActive and mouseCache.captured then
		UserInputService.MouseBehavior = mouseCache.behavior
		UserInputService.MouseIconEnabled = mouseCache.iconEnabled
	end
	menuUnlockActive = false
end

-- Games re-lock the mouse every frame, so while the menu is open the unlock is
-- re-applied at the last render priority.
local function enforceMenuUnlock()
	if menuUnlockActive then
		UserInputService.MouseBehavior = Enum.MouseBehavior.Default
		UserInputService.MouseIconEnabled = true
	end
end

---------------------------------------------------------------------------
-- Drawing helpers
---------------------------------------------------------------------------

local function newDrawing(class, props)
	if not HAS_DRAWING then
		return nil
	end
	local ok, obj = pcall(Drawing.new, class)
	if not ok or not obj then
		return nil
	end
	for key, value in pairs(props or {}) do
		pcall(function()
			obj[key] = value
		end)
	end
	return obj
end

local function destroyDrawing(obj)
	if obj then
		pcall(function() obj:Remove() end)
	end
end

local function clearPlayerDrawings(player)
	local set = perPlayerDrawings[player]
	if not set then
		return
	end
	for key, obj in pairs(set) do
		if key == "skeleton" then
			for _, line in ipairs(obj) do
				destroyDrawing(line)
			end
		else
			destroyDrawing(obj)
		end
	end
	perPlayerDrawings[player] = nil
end

---------------------------------------------------------------------------
-- Unload
---------------------------------------------------------------------------

local unloadStarted = false
local weaponsCleanup

local function unload()
	if unloadStarted then return end
	unloadStarted = true

	-- Invalidate any executor-queued teleport payload. Most executors do not
	-- expose a queue cancellation API, so the queued payload checks this token
	-- before doing anything and becomes a no-op after unload.
	env.__SuiteTeleportCancelledToken = env.__SuiteTeleportSessionToken
	env.__SuiteTeleportSessionToken = nil
	env.__SuiteTeleportQueueRegistered = nil

	-- Disable all features before removing their UI and connections.
	if state.ragebot.positionGuardStop then pcall(state.ragebot.positionGuardStop) end
	state.combat.enabled = false
	state.silent.enabled = false
	state.rapidFire.enabled = false
	state.ragebot.enabled = false
	state.ragebot.serverVoidEnabled = false
	local serverVoidController = state.ragebot._serverVoidAppliedController
	if serverVoidController then
		pcall(function() serverVoidController:SetServerCFrame(nil) end)
	end
	state.ragebot._serverVoidAppliedController = nil
	state.ragebot._serverVoidAppliedCharacter = nil
	state.ragebot._serverVoidAppliedCFrame = nil
	state.ragebot._roundGate = false
	state.movement.enabled = false
	state.movement.walkSpeedEnabled = false
	state.movement.slideEnabled = false
	state.movement.noclipEnabled = false
	state.visuals.espEnabled = false
	state.visuals.chams = false
	state.world.deviceSpoofEnabled = false
	pcall(restoreDeviceSpoofHook)
	state.combat.fovEnabled = false
	state.silent.fovEnabled = false
	resetBind(state.combat.bind)
	resetBind(state.silent.bind)
	resetBind(state.ragebot.bind)
	resetBind(state.movement.bind)
	resetBind(state.movement.walkSpeedBind)
	resetBind(state.movement.slideBind)
	hookAlive = false

	-- Remove every copy of the suite ScreenGui, including stale duplicate instances
	-- left behind by an earlier executor run or parented under gethui/CoreGui.
	pcall(function() ContextActionService:UnbindAction("SuiteModalInputBlock") end)
	if modalShield then pcall(function() modalShield.Visible = false end) end
	local oldGui = gui
	gui = nil
	local guiParents = {}
	local function addGuiParent(parent)
		if parent and not table.find(guiParents, parent) then
			guiParents[#guiParents + 1] = parent
		end
	end
	addGuiParent(oldGui and oldGui.Parent)
	addGuiParent(Players.LocalPlayer and Players.LocalPlayer:FindFirstChildOfClass("PlayerGui"))
	pcall(function() addGuiParent(game:GetService("CoreGui")) end)
	if type(gethui) == "function" then
		pcall(function() addGuiParent(gethui()) end)
	end
	if oldGui then pcall(function() oldGui:Destroy() end) end
	for _, parent in ipairs(guiParents) do
		local descendants = {}
		pcall(function() descendants = parent:GetDescendants() end)
		for _, object in ipairs(descendants) do
			if object:IsA("ScreenGui") and object.Name == "SuiteGui" then
				pcall(function() object:Destroy() end)
			end
		end
		local directChildren = {}
		pcall(function() directChildren = parent:GetChildren() end)
		for _, object in ipairs(directChildren) do
			if object:IsA("ScreenGui") and object.Name == "SuiteGui" then
				pcall(function() object:Destroy() end)
			end
		end
	end

	pcall(rapidFireRestore)
	if weaponsCleanup then pcall(weaponsCleanup) end
	if ragebotCleanup then pcall(ragebotCleanup) end
	if state.world and state.world.cleanup then pcall(state.world.cleanup) end
	if stopFlight then pcall(stopFlight) end
	if restoreNoclipParts then pcall(restoreNoclipParts) end
	pcall(restoreMouseAfterMenu)
	silentTarget = nil
	silentTargetPlayer = nil
	combatTargetPlayer = nil
	pcall(function() RunService:UnbindFromRenderStep("SuiteRenderStep") end)
	pcall(function() RunService:UnbindFromRenderStep("SuiteMouseUnlock") end)
	-- Release the Kicia-compatible root-desync render binding on unload.
	pcall(function()
		local desync = state.ragebot._serverVoidDesync
		if desync and desync._oldCFrame ~= nil and desync._rootPart and desync._rootPart.Parent then
			desync._rootPart.CFrame = desync._oldCFrame
		end
		state.ragebot._serverVoidDesync = nil
		RunService:UnbindFromRenderStep("SUITE_ServerVoid_" .. tostring(LocalPlayer.UserId))
	end)

	for _, connection in ipairs(connections) do
		pcall(function() connection:Disconnect() end)
	end
	table.clear(connections)
	for player in pairs(perPlayerDrawings) do
		pcall(function() clearPlayerDrawings(player) end)
	end
	for character, highlight in pairs(chamsHighlights) do
		pcall(function() highlight:Destroy() end)
		chamsHighlights[character] = nil
	end
	pcall(destroyDrawing, fovCircleAim)
	pcall(destroyDrawing, fovCircleSilent)

	if env.__SuiteUnload == unload then
		env.__SuiteUnload = nil
	end
end
env.__SuiteUnload = unload

---------------------------------------------------------------------------
-- Targeting
---------------------------------------------------------------------------

-- RIVALS can expose team identity through attributes/value objects rather
-- than Player.Team. Collect every replicated representation and compare the
-- shared identifiers so the check works with either RIVALS or standard Teams.
local function getTeamIdentifiers(player)
	local identifiers = {}
	local function add(value, prefix)
		if value == nil then return end
		if typeof(value) == "Instance" then
			if value:IsA("ValueBase") then
				value = value.Value
			else
				value = value.Name
			end
		end
		local kind = typeof(value)
		if kind == "string" or kind == "number" or kind == "boolean" then
			identifiers[prefix .. tostring(value)] = true
		elseif kind == "BrickColor" then
			identifiers["team-color:" .. tostring(value)] = true
		end
	end

	local character = player.Character
	for _, attributeName in ipairs({ "TeamID", "TeamId", "Team", "teamID", "teamId" }) do
		local ok, value = pcall(player.GetAttribute, player, attributeName)
		if ok then add(value, "rivals-team:") end
		if character then
			local charOk, charValue = pcall(character.GetAttribute, character, attributeName)
			if charOk then add(charValue, "rivals-team:") end
		end
	end

	for _, container in ipairs({ player, character }) do
		if container then
			for _, childName in ipairs({ "TeamID", "TeamId", "Team" }) do
				local child = container:FindFirstChild(childName)
				if child and child:IsA("ValueBase") then
					add(child.Value, "rivals-team:")
				end
			end
		end
	end

	local okTeam, team = pcall(function() return player.Team end)
	if okTeam and team then
		add(team.Name, "team-name:")
		add(team.TeamColor, "team-color:")
	end
	local okNeutral, isNeutral = pcall(function() return player.Neutral end)
	local okColor, teamColor = pcall(function() return player.TeamColor end)
	if okColor and not (okNeutral and isNeutral) then
		add(teamColor, "team-color:")
	end

	return identifiers
end

local function getTeamRelation(firstPlayer, secondPlayer)
	local first = getTeamIdentifiers(firstPlayer)
	local second = getTeamIdentifiers(secondPlayer)
	local hasComparableIdentifier = false

	-- Compare like-for-like team fields only. A confirmed matching identifier
	-- means teammate; a confirmed differing identifier means enemy. If the
	-- game has not replicated enough team information yet, treat the relation
	-- as unknown instead of incorrectly targeting that player.
	for firstIdentifier in pairs(first) do
		local prefix = firstIdentifier:match("^([^:]+:)")
		if prefix then
			for secondIdentifier in pairs(second) do
				if secondIdentifier:sub(1, #prefix) == prefix then
					hasComparableIdentifier = true
					if firstIdentifier == secondIdentifier then
						return "teammate"
					end
				end
			end
		end
	end

	if hasComparableIdentifier then
		return "enemy"
	end
	return "unknown"
end

local function isEnemy(firstPlayer, secondPlayer)
	return getTeamRelation(firstPlayer, secondPlayer) == "enemy"
end

local function isValidTarget(player, teamCheck)
	if player == LocalPlayer then
		return false
	end
	if teamCheck and not isEnemy(LocalPlayer, player) then
		return false
	end
	local character = player.Character
	if not character then
		return false
	end
	local humanoid = character:FindFirstChildOfClass("Humanoid")
	if not humanoid or humanoid.Health <= 0 then
		return false
	end
	return true
end

-- Standalone version of the game's Always Backstab behavior. It only sends
-- normalized server view angles while a Knife melee is equipped; it does not
-- move the local character or depend on Ragebot being enabled.
do
	local fighterController
	local function getFighter()
		if not fighterController then
			pcall(function()
				local globalController = type(getgenv) == "function" and rawget(getgenv(), "FighterController") or nil
				if globalController and type(globalController.GetFighter) == "function" then
					fighterController = globalController
				end
			end)
			if not fighterController then
				pcall(function()
					local playerScripts = LocalPlayer:FindFirstChild("PlayerScripts")
					local controllers = playerScripts and playerScripts:FindFirstChild("Controllers")
					local module = controllers and controllers:FindFirstChild("FighterController")
					if module then
						fighterController = module:IsA("ModuleScript") and require(module) or module
					end
				end)
			end
		end
		if not fighterController or type(fighterController.GetFighter) ~= "function" then return nil end
		local ok, fighter = pcall(function() return fighterController:GetFighter(LocalPlayer) end)
		return ok and fighter or nil
	end

	connect(RunService.Heartbeat, function()
		if not state.autoloadReady or not state.alwaysBackstab.enabled then return end
		local ok = pcall(function()
			local fighter = getFighter()
			local behaviors = fighter and fighter.ItemBehaviors
			local controller = fighter and fighter.CharacterController
			if not behaviors or not controller then return end
			local knife = behaviors:FindMeleeByName("Knife")
			if not knife then return end
			local origin = controller:GetServerHeadOrigin()
			if not origin then
				controller:SendViewAngles(10, nil)
				return
			end
			local closestRoot, closestDistance = nil, 20
			for _, player in ipairs(Players:GetPlayers()) do
				if isValidTarget(player, state.combat.teamCheck) then
					local targetRoot = player.Character and player.Character:FindFirstChild("HumanoidRootPart")
					if targetRoot and targetRoot:IsA("BasePart") then
						local distance = (targetRoot.Position - origin.Position).Magnitude
						if distance < closestDistance then
							closestRoot, closestDistance = targetRoot, distance
						end
					end
				end
			end
			if not closestRoot then
				controller:SendViewAngles(10, nil)
				return
			end
			local pitch, yaw = closestRoot.CFrame:ToOrientation()
			controller:SendViewAngles(10, {
				Kind = "Normalized",
				Pitch = math.deg(pitch),
				Yaw = math.deg(yaw),
			})
		end)
		if not ok then fighterController = nil end
	end)
end

-- Kicia-style Extend Melee Range. Kicia registers a dedicated input handler;
-- this standalone build wraps the game's existing InputBinding.Handler slots
-- and future SetHandler assignments so it also works after the game has loaded.
do
	local wrap = (typeof(newcclosure) == "function") and newcclosure or function(fn) return fn end
	local hookedSetters = env.__SuiteMeleeRangeHookedSettersV2 or {}
	env.__SuiteMeleeRangeHookedSettersV2 = hookedSetters
	local hookedBindings = setmetatable({}, { __mode = "k" })

	local function decodeCFrame(value)
		if type(value) ~= "table" then return nil end
		local x, y, z = value["\${n}"], value["\${n}"], value["\${n}"]
		local pitch, yaw, roll = value["\${n}"], value["\${n}"], value["\${n}"]
		if type(x) ~= "number" or type(y) ~= "number" or type(z) ~= "number"
			or type(pitch) ~= "number" or type(yaw) ~= "number" or type(roll) ~= "number" then
			return nil
		end
		return CFrame.new(x, y, z) * CFrame.fromOrientation(pitch, yaw, roll)
	end

	local function encodeCFrame(cf)
		local pitch, yaw, roll = cf:ToOrientation()
		return { ["\${n}"] = cf.X, ["\${n}"] = cf.Y, ["\${n}"] = cf.Z,
			["\${n}"] = pitch, ["\${n}"] = yaw, ["\${n}"] = roll }
	end

	local function getFighterController()
		local controller
		pcall(function()
			local global = type(getgenv) == "function" and rawget(getgenv(), "FighterController") or nil
			if global and type(global.GetFighter) == "function" then controller = global end
		end)
		if not controller then
			pcall(function()
				local scripts = LocalPlayer:FindFirstChild("PlayerScripts")
				local controllers = scripts and scripts:FindFirstChild("Controllers")
				local module = controllers and controllers:FindFirstChild("FighterController")
				if module then controller = module:IsA("ModuleScript") and require(module) or module end
			end)
		end
		return controller
	end

	local function applyMeleeRange(input)
		if not state.extendMeleeRange.enabled or type(input) ~= "table"
			or (input.Type ~= "StartShooting" and input.Type ~= "StartAiming") then return end
		local controller = getFighterController()
		if not controller then return end
		local fighter
		local ok = pcall(function() fighter = controller:GetFighter(LocalPlayer) end)
		if not ok or not fighter then return end
		local inner = fighter.Inner
		if not inner or not inner.ItemBehaviors then return end
		local behaviors = inner.ItemBehaviors
		local found, item = pcall(function() return behaviors:FindByObjectId(input.ObjectId) end)
		if not found or not item or item.__type ~= "Melee" then return end
		local args = input.Args
		local hitData = type(args) == "table" and args["\${n}"] or nil
		if type(hitData) ~= "table" then return end
		local hitFrame = decodeCFrame(hitData["\${n}"])
		if not hitFrame then return end

		-- Kicia searches its authoritative EnemyByPlayer registry. This build
		-- mirrors that nearest-live-enemy selection using replicated Players.
		local closestRoot, closestDistance
		local maxRange = math.clamp(tonumber(state.extendMeleeRange.range) or 10, 5, 50)
		for _, player in ipairs(Players:GetPlayers()) do
			if isValidTarget(player, true) then
				local character = player.Character
				local root = character and character:FindFirstChild("HumanoidRootPart")
				if root and root:IsA("BasePart") then
					local distance = (root.Position - hitFrame.Position).Magnitude
					if distance < maxRange and (not closestDistance or distance < closestDistance) then
						closestRoot, closestDistance = root, distance
					end
				end
			end
		end
		if closestRoot then
			local redirected = encodeCFrame(CFrame.new(closestRoot.Position)
				* CFrame.fromOrientation(-math.pi / 2, 0, 0))
			hitData["\${n}"], hitData["\${n}"] = redirected, redirected
		end
	end

	-- The dispatcher is looked up dynamically so re-executing SUITE updates
	-- the active callback without leaving stale feature-state closures behind.
	env.__SuiteApplyMeleeRange = applyMeleeRange

	-- On right click or F, briefly blink behind the nearest valid enemy in range.
	-- Reuse Ragebot's knife backstab transform, then restore the saved position.
	local blinkToken = 0
	local function steerCameraToDirection(direction, maxIterations)
		if not Camera or not direction or direction.Magnitude < 0.001 then return end
		state.ragebot._mouseResidual = Vector2.zero
		for _ = 1, maxIterations or 24 do
			local currentCamera = workspace.CurrentCamera
			if not currentCamera then return end
			local localDirection = currentCamera.CFrame:VectorToObjectSpace(direction.Unit)
			local yaw = math.atan2(localDirection.X, -localDirection.Z)
			local pitch = math.atan2(localDirection.Y,
				math.sqrt(localDirection.X * localDirection.X + localDirection.Z * localDirection.Z))
			local focalLength = currentCamera.ViewportSize.Y / (2 * math.tan(math.rad(currentCamera.FieldOfView) / 2))
			local error = Vector2.new(yaw * focalLength, -pitch * focalLength)
			if error.Magnitude < 1.5 then break end
			local stepX, stepY = truncate(error.X * 0.4), truncate(error.Y * 0.4)
			if stepX == 0 and math.abs(error.X) > 1 then stepX = error.X > 0 and 1 or -1 end
			if stepY == 0 and math.abs(error.Y) > 1 then stepY = error.Y > 0 and 1 or -1 end
			if stepX ~= 0 or stepY ~= 0 then moveMouseRelative(stepX, stepY) end
			task.wait()
		end
		state.ragebot._mouseResidual = Vector2.zero
	end
	local function matchTargetVelocity(root, targetRoot)
		if not root or not root.Parent or not targetRoot or not targetRoot.Parent then return end
		pcall(function()
			local targetVelocity = targetRoot.AssemblyLinearVelocity
			if targetVelocity.X == targetVelocity.X and targetVelocity.Y == targetVelocity.Y and targetVelocity.Z == targetVelocity.Z
				and math.abs(targetVelocity.X) < 100000 and math.abs(targetVelocity.Y) < 100000 and math.abs(targetVelocity.Z) < 100000 then
				local pingSeconds = 0
				pcall(function()
					pingSeconds = math.max(0, tonumber(LocalPlayer:GetNetworkPing()) or 0)
				end)
				local pingMs = pingSeconds * 1000
				local pingScale = math.clamp(pingMs / 800, 0.25, 2.5)
				root.AssemblyLinearVelocity = targetVelocity * pingScale
			else
				root.AssemblyLinearVelocity = Vector3.zero
			end

			local targetAngularVelocity = targetRoot.AssemblyAngularVelocity
			if targetAngularVelocity.X == targetAngularVelocity.X
				and targetAngularVelocity.Y == targetAngularVelocity.Y
				and targetAngularVelocity.Z == targetAngularVelocity.Z
				and math.abs(targetAngularVelocity.X) < 100000
				and math.abs(targetAngularVelocity.Y) < 100000
				and math.abs(targetAngularVelocity.Z) < 100000 then
				root.AssemblyAngularVelocity = targetAngularVelocity
			else
				root.AssemblyAngularVelocity = Vector3.zero
			end
		end)
	end

	env.__SuiteMeleeBackstabBlink = function()
		if not state.extendMeleeRange.enabled then return end
		local character = LocalPlayer.Character
		local humanoid = character and character:FindFirstChildOfClass("Humanoid")
		local root = character and character:FindFirstChild("HumanoidRootPart")
		if not character or not humanoid or humanoid.Health <= 0 or not root then return end

		local maxRange = math.clamp(tonumber(state.extendMeleeRange.range) or 10, 5, 50)
		local closestRoot, closestDistance
		for _, player in ipairs(Players:GetPlayers()) do
			if isValidTarget(player, true) then
				local targetCharacter = player.Character
				local targetRoot = targetCharacter and targetCharacter:FindFirstChild("HumanoidRootPart")
				if targetRoot and targetRoot:IsA("BasePart") then
					local distance = (targetRoot.Position - root.Position).Magnitude
					if distance <= maxRange and (not closestDistance or distance < closestDistance) then
						closestRoot, closestDistance = targetRoot, distance
					end
				end
			end
		end
		if not closestRoot then return end

		local originalCFrame = root.CFrame
		local originalLinearVelocity = root.AssemblyLinearVelocity
		local originalAngularVelocity = root.AssemblyAngularVelocity
		local originalCameraCFrame = Camera and Camera.CFrame
		local behindDistance = (closestRoot.Size.Z + root.Size.Z) * 0.5 + 0.15
		local destination = closestRoot.Position - closestRoot.CFrame.LookVector * behindDistance
		local targetTransform = CFrame.new(destination) * closestRoot.CFrame.Rotation
		blinkToken = blinkToken + 1
		local thisToken = blinkToken

		-- Glide rapidly to the backstab position and glide back; avoid setting
		-- the root CFrame directly, which would produce an instantaneous snap.
		task.spawn(function()
			local function stillValid()
				return thisToken == blinkToken and LocalPlayer.Character == character
					and root.Parent ~= nil and humanoid.Health > 0
			end
			local function restoreOriginalState()
				if not root.Parent then return end
				pcall(function()
					root.AssemblyLinearVelocity = originalLinearVelocity
					root.AssemblyAngularVelocity = originalAngularVelocity
				end)
				if originalCameraCFrame then
					pcall(function()
						steerCameraToDirection(originalCameraCFrame.LookVector, 30)
					end)
				end
			end
			-- Converge on the target's actual forward direction before moving;
			-- one Ragebot aim tick only applies 40% of the remaining correction.
			pcall(function()
				steerCameraToDirection(closestRoot.CFrame.LookVector, 30)
			end)
			if not stillValid() then
				restoreOriginalState()
				return
			end

			-- Keep the view aligned with the target's forward direction for the
			-- complete outbound, contact, and return portion of the blink.
			local keepTargetView = true
			task.spawn(function()
				while keepTargetView and stillValid() do
					if closestRoot.Parent then
						steerCameraToDirection(closestRoot.CFrame.LookVector, 1)
					end
					task.wait()
				end
			end)

			local outward = TweenService:Create(root,
				TweenInfo.new(0.045, Enum.EasingStyle.Linear, Enum.EasingDirection.Out),
				{ CFrame = targetTransform })
			outward:Play()
			local outwardState = outward.Completed:Wait()
			if not stillValid() or outwardState ~= Enum.PlaybackState.Completed then
				outward:Cancel()
				return
			end
			matchTargetVelocity(root, closestRoot)
			task.wait(0.045)
			if not stillValid() then return end
			local returning = TweenService:Create(root,
				TweenInfo.new(0.045, Enum.EasingStyle.Linear, Enum.EasingDirection.In),
				{ CFrame = originalCFrame })
			returning:Play()
			local returnState = returning.Completed:Wait()
			keepTargetView = false
			if returnState == Enum.PlaybackState.Completed and stillValid() then
				restoreOriginalState()
			elseif stillValid() then
				restoreOriginalState()
			end
		end)
	end
	local function wrapHandler(handler)
		if type(handler) ~= "function" then return handler end
		return wrap(function(input, ...)
			local apply = env.__SuiteApplyMeleeRange
			if type(apply) == "function" then pcall(apply, input) end
			return handler(input, ...)
		end)
	end

	local function installBindingHooks()
		if type(getgc) ~= "function" then return end
		local ok, objects = pcall(getgc, true)
		if not ok or type(objects) ~= "table" then return end
		for _, object in ipairs(objects) do
			if type(object) == "table" then
				local mt = getmetatable(object)
				local index = mt and mt.__index
				local setter = type(index) == "table" and rawget(index, "SetHandler") or rawget(object, "SetHandler")
				if type(setter) == "function" then
					local handler = rawget(object, "Handler")
					if type(handler) == "function" and hookedBindings[object] ~= handler then
						local wrappedHandler = wrapHandler(handler)
						pcall(rawset, object, "Handler", wrappedHandler)
						hookedBindings[object] = wrappedHandler
					end
					if not hookedSetters[setter] and type(hookfunction) == "function" then
						hookedSetters[setter] = true
						local original
						local success, result = pcall(function()
							original = hookfunction(setter, wrap(function(self, callback, ...)
								return original(self, wrapHandler(callback), ...)
							end))
						end)
						if not success then hookedSetters[setter] = nil end
					end
				end
			end
		end
	end

	task.spawn(function()
		while hookAlive do
			pcall(installBindingHooks)
			task.wait(1)
		end
	end)
end

local function getPart(character, name)
	local part = character:FindFirstChild(name)
	if part and part:IsA("BasePart") then
		return part
	end
	return nil
end

local function getAimPart(character, partIndex, crosshair)
	local selectedName = TARGET_PARTS[partIndex] or "Head"
	if selectedName ~= "Closest" then
		return getPart(character, selectedName)
			or getPart(character, "Head")
			or getPart(character, "HumanoidRootPart")
	end

	if not crosshair then
		local viewport = Camera.ViewportSize
		crosshair = Vector2.new(viewport.X * 0.5, viewport.Y * 0.5)
	end
	local closestPart, closestDistance = nil, math.huge
	for _, child in ipairs(character:GetChildren()) do
		if child:IsA("BasePart") and TARGET_BODY_PARTS[child.Name] then
			local screen, onScreen = Camera:WorldToViewportPoint(child.Position)
			if onScreen and screen.Z > 0 then
				local distance = (Vector2.new(screen.X, screen.Y) - crosshair).Magnitude
				if distance < closestDistance then
					closestDistance = distance
					closestPart = child
				end
			end
		end
	end
	return closestPart or getPart(character, "Head") or getPart(character, "HumanoidRootPart")
end

local function crosshairPosition()
	if menuUnlockActive or UserInputService.MouseBehavior == Enum.MouseBehavior.LockCenter then
		local viewport = Camera.ViewportSize
		return Vector2.new(viewport.X * 0.5, viewport.Y * 0.5)
	end
	return UserInputService:GetMouseLocation()
end

local function targetPartInFov(player, radiusPixels, partIndex, teamCheck, crosshair)
	if not player or not isValidTarget(player, teamCheck) then
		return nil
	end
	local part = getAimPart(player.Character, partIndex, crosshair)
	if not part then
		return nil
	end
	local screen, onScreen = Camera:WorldToViewportPoint(part.Position)
	if not onScreen or screen.Z <= 0 then
		return nil
	end
	-- A nil radius validates an existing sticky lock without applying the FOV gate.
	if radiusPixels then
		local distance = (Vector2.new(screen.X, screen.Y) - crosshair).Magnitude
		if distance > radiusPixels then
			return nil
		end
	end
	return part
end

-- Visibility check shared by normal targeting and the triggerbot. The ray
-- must reach the selected character before any wall/obstruction can block it.
local function hasLineOfSight(targetPart, targetCharacter)
	if not targetPart or not targetCharacter or not targetPart:IsDescendantOf(targetCharacter) then return false end
	local origin = Camera.CFrame.Position
	local direction = targetPart.Position - origin
	if direction.Magnitude <= 0.001 then return true end

	-- Some maps place invisible/non-collidable helper parts in front of players.
	-- Skip those hits and continue the same ray so they do not randomly make a
	-- visible target fail wall check. Solid world geometry still blocks the ray.
	local ignored = {}
	if LocalPlayer.Character then
		table.insert(ignored, LocalPlayer.Character)
	end
	local params = RaycastParams.new()
	params.FilterType = Enum.RaycastFilterType.Exclude
	params.IgnoreWater = true

	for _ = 1, 16 do
		params.FilterDescendantsInstances = ignored
		local result = workspace:Raycast(origin, direction, params)
		if not result or not result.Instance then
			return false
		end
		local hit = result.Instance
		if hit:IsDescendantOf(targetCharacter) then
			return true
		end
		local canCollide = false
		local transparency = 0
		pcall(function()
			canCollide = hit.CanCollide
			transparency = hit.Transparency
		end)
		if canCollide and transparency < 0.95 then
			return false
		end
		table.insert(ignored, hit)
	end
	return false
end

local function findTarget(radiusPixels, partIndex, teamCheck, lockedPlayer, wallCheck)
	local crosshair = crosshairPosition()
	-- Once acquired, sticky aim keeps this player regardless of FOV-circle distance.
	-- The lock only breaks when the player/character is no longer a valid target.
	if lockedPlayer then
		local lockedPart = targetPartInFov(lockedPlayer, nil, partIndex, teamCheck, crosshair)
		if lockedPart then
			if not wallCheck or hasLineOfSight(lockedPart, lockedPlayer.Character) then
				return lockedPart, lockedPlayer
			end
			-- Keep the sticky lock through temporary occlusion, but do not aim
			-- through the obstruction or jump to a different player. This avoids
			-- breaking the smoothing track when visibility flickers frame-to-frame.
			return nil, lockedPlayer
		end
	end

	local bestPart, bestPlayer, bestDistance = nil, nil, radiusPixels
	for _, player in ipairs(Players:GetPlayers()) do
		if isValidTarget(player, teamCheck) then
			local part = getAimPart(player.Character, partIndex, crosshair)
			if part and (not wallCheck or hasLineOfSight(part, player.Character)) then
				local screen, onScreen = Camera:WorldToViewportPoint(part.Position)
				if onScreen and screen.Z > 0 then
					local distance = (Vector2.new(screen.X, screen.Y) - crosshair).Magnitude
					if distance <= bestDistance then
						bestDistance = distance
						bestPart = part
						bestPlayer = player
					end
				end
			end
		end
	end
	return bestPart, bestPlayer
end

-- Triggerbot uses the same virtual left-click path as the suite's other
-- click automation. Target acquisition is independent of FighterController,
-- so a missing internal controller cannot silently disable the feature.
local triggerbotPendingTarget = nil
local triggerbotPendingSince = nil
local triggerbotFireTarget = nil
local triggerbotFireLoopRunning = false

local function stopTriggerbotFiring()
	triggerbotFireTarget = nil
end

local function startTriggerbotFiring(targetPlayer)
	triggerbotFireTarget = targetPlayer
	if triggerbotFireLoopRunning then return end
	triggerbotFireLoopRunning = true
	task.spawn(function()
		while triggerbotFireTarget do
			local activeTarget = triggerbotFireTarget
			if not (state.autoloadReady and state.combat.triggerbotEnabled and state.windowFocused and bindActive(state.combat.triggerbotBind))
				or window.Visible or not activeTarget or not activeTarget.Parent
				or not activeTarget.Character then
				break
			end
			local mousePosition = UserInputService:GetMouseLocation()
			local ok = pcall(function()
				VIM:SendMouseButtonEvent(mousePosition.X, mousePosition.Y, 0, true, game, 0)
				VIM:SendMouseButtonEvent(mousePosition.X, mousePosition.Y, 0, false, game, 0)
			end)
			if not ok then break end
			task.wait(0.001)
		end
		triggerbotFireTarget = nil
		triggerbotFireLoopRunning = false
	end)
end

local function triggerbotReset()
	triggerbotPendingTarget = nil
	triggerbotPendingSince = nil
	stopTriggerbotFiring()
end

local triggerbotRmbHeldSince = nil

local function triggerbotStep()
	local combat = state.combat
	if not (state.autoloadReady and combat.triggerbotEnabled and state.windowFocused and bindActive(combat.triggerbotBind))
		or window.Visible then
		triggerbotReset()
		return
	end

	local ok = pcall(function()
		if combat.triggerbotScopeCheck then
			-- Treat RMB held continuously for more than 0.5 seconds as scoped.
			-- Reset the timer immediately when RMB is released.
			local rmbDown = false
			local inputOk, pressed = pcall(function()
				return UserInputService:IsMouseButtonPressed(Enum.UserInputType.MouseButton2)
			end)
			if inputOk then rmbDown = pressed == true end
			if rmbDown then
				triggerbotRmbHeldSince = triggerbotRmbHeldSince or os.clock()
			else
				triggerbotRmbHeldSince = nil
			end
			if not triggerbotRmbHeldSince or os.clock() - triggerbotRmbHeldSince <= 0.5 then
				triggerbotReset()
				return
			end
		end

		-- Include player characters in the acquisition ray so disabling Wall
		-- check genuinely allows a target behind world geometry to be selected.
		local characterList = {}
		for _, player in ipairs(Players:GetPlayers()) do
			if player ~= LocalPlayer and player.Character then
				table.insert(characterList, player.Character)
			end
		end
		if #characterList == 0 then
			triggerbotReset()
			return
		end

		local viewport = Camera.ViewportSize
		local ray = Camera:ViewportPointToRay(viewport.X * 0.5, viewport.Y * 0.5)
		local params = RaycastParams.new()
		params.FilterType = Enum.RaycastFilterType.Include
		params.FilterDescendantsInstances = characterList
		params.IgnoreWater = true
		local result = workspace:Raycast(ray.Origin, ray.Direction * 2000, params)
		if not result then
			triggerbotReset()
			return
		end

		local character = result.Instance:FindFirstAncestorOfClass("Model")
		local targetPlayer = character and Players:GetPlayerFromCharacter(character)
		if not targetPlayer or not isValidTarget(targetPlayer, combat.triggerbotTeamCheck) then
			triggerbotReset()
			return
		end
		if combat.triggerbotWallCheck and not hasLineOfSight(result.Instance, character) then
			triggerbotReset()
			return
		end

		if triggerbotPendingTarget ~= targetPlayer then
			triggerbotPendingTarget = targetPlayer
			triggerbotPendingSince = os.clock()
			stopTriggerbotFiring()
			return
		end

		local delaySeconds = math.max(0, tonumber(combat.triggerbotReactionTimeMs) or 0) / 1000
		if os.clock() - (triggerbotPendingSince or os.clock()) >= delaySeconds then
			startTriggerbotFiring(targetPlayer)
		else
			stopTriggerbotFiring()
		end
	end)

	if not ok then
		triggerbotReset()
	end
end
connect(RunService.Heartbeat, triggerbotStep)

---------------------------------------------------------------------------
-- Aimbot: emulated mouse movement + camera
---------------------------------------------------------------------------

local mouseResidual = Vector2.zero

local function moveMouseRelative(dx, dy)
	if HAS_MOUSEMOVEREL then
		pcall(mousemoverel, dx, dy)
		return
	end
	local location = UserInputService:GetMouseLocation()
	pcall(function()
		VIM:SendMouseMoveEvent(location.X + dx, location.Y + dy, game)
	end)
end

-- The slider maps linearly to the smoothing TIME CONSTANT (how many seconds the
-- aim takes to close about 63% of the remaining gap): 0 = exact snap, 100 =
-- SMOOTHING_MAX_TIME_CONSTANT seconds. Time constant tracks how smooth the aim
-- actually feels; the old curve (linear in the per-frame factor) packed nearly
-- all the felt change into the last 25 slider points.
-- The blend factor is 1 - exp(-dt / timeConstant), so speed in real seconds is the
-- same at any frame rate. Smoothness 0 returns exactly 1 before any math.
local function frameAlpha(dt)
	local smoothness = state.combat.smoothness
	if smoothness <= 0 then
		return 1
	end
	local timeConstant = (smoothness / 100) * SMOOTHING_MAX_TIME_CONSTANT
	return 1 - math.exp(-math.clamp(dt, 0, 0.1) / timeConstant)
end

local function truncate(value)
	return value >= 0 and math.floor(value) or math.ceil(value)
end

local function aimStep(dt)
	local combat = state.combat
	if not (combat.enabled and state.windowFocused and bindActive(combat.bind)) or window.Visible then
		combatTargetPlayer = nil
		mouseResidual = Vector2.zero
		return
	end

	local radius = combat.fovEnabled and combat.fovRadius or math.huge
	local part, targetPlayer = findTarget(
		radius,
		combat.targetPartIndex,
		combat.teamCheck,
		combat.stickyAim and combatTargetPlayer or nil,
		combat.wallCheck
	)
	combatTargetPlayer = targetPlayer
	if not part then
		-- Preserve a valid sticky target while wall check temporarily blocks it.
		combatTargetPlayer = combat.stickyAim and targetPlayer or nil
		mouseResidual = Vector2.zero
		return
	end

	-- Measure the on-screen error BEFORE the camera moves. Measuring after a camera
	-- lerp leaves almost no error, which is why the mouse used to do nothing.
	local screen, onScreen = Camera:WorldToViewportPoint(part.Position)
	local screenError = nil
	if onScreen and screen.Z > 0 then
		screenError = Vector2.new(screen.X, screen.Y) - crosshairPosition()
	end

	-- Camera and mouse always run together, both driven by the same factor.
	local alpha = frameAlpha(dt)

	local goal = CFrame.lookAt(Camera.CFrame.Position, part.Position)
	Camera.CFrame = Camera.CFrame:Lerp(goal, alpha)

	if screenError then
		mouseResidual += screenError * alpha
		local stepX, stepY = truncate(mouseResidual.X), truncate(mouseResidual.Y)
		mouseResidual -= Vector2.new(stepX, stepY)
		if stepX ~= 0 or stepY ~= 0 then
			moveMouseRelative(stepX, stepY)
		end
	end
end

---------------------------------------------------------------------------
-- Viewport-based Silent Aim redirection.
-- Only spoof Camera.ViewportSize while a valid target is selected.
---------------------------------------------------------------------------

-- Use a separate persistent dispatcher so this hook is installed once per
-- executor session, including after script re-execution.
local silentHookState = env.__SuiteSilentViewportHookState
if type(silentHookState) ~= "table" then
	silentHookState = {
		installed = false,
		installing = false,
		target = nil,
	}
	env.__SuiteSilentViewportHookState = silentHookState
end
silentHookState.target = nil

local wrap = (typeof(newcclosure) == "function") and newcclosure or function(fn) return fn end

local function ensureSilentHooks()
	if silentHookState.installed or silentHookState.installing or not HAS_HOOKS then
		return
	end

	silentHookState.installing = true
	task.spawn(function()
		local ok, hookError = pcall(function()
			local oldIndex
			oldIndex = hookmetamethod(game, "__index", wrap(function(self, key)
				local target = silentHookState.ragebotTarget or silentHookState.target
				if target and key == "ViewportSize" and self == Camera and not checkcaller() then
					local targetScreen, onScreen = Camera:WorldToViewportPoint(target.Position)
					if onScreen and targetScreen.Z > 0 then
						local spoofedX = math.clamp(2 * targetScreen.X, 1, 32767)
						local spoofedY = math.clamp(2 * targetScreen.Y, 1, 32767)
						return Vector2.new(spoofedX, spoofedY)
					end
				end
				return oldIndex(self, key)
			end))
		end)

		silentHookState.installing = false
		if ok then
			silentHookState.installed = true
		else
			
		end
	end)
end

local silentScanAccumulator = 0
local SILENT_SCAN_INTERVAL = 1 / 30

local function silentStep(dt)
	local silent = state.silent
	if silent.enabled and state.windowFocused and bindActive(silent.bind) then
		silentScanAccumulator += math.clamp(tonumber(dt) or 0, 0, 0.1)
		if silentScanAccumulator >= SILENT_SCAN_INTERVAL then
			silentScanAccumulator %= SILENT_SCAN_INTERVAL
			local radius = silent.fovEnabled and silent.fovRadius or math.huge
			local lockedPlayer = silent.stickyAim and silentTargetPlayer or nil
			silentTarget, silentTargetPlayer = findTarget(
				radius,
				silent.targetPartIndex,
				silent.teamCheck,
				lockedPlayer,
				silent.wallCheck
			)
		end
	else
		silentScanAccumulator = 0
		silentTarget = nil
		silentTargetPlayer = nil
	end
	if not silentTarget then
		silentTargetPlayer = nil
	end
	silentHookState.target = silentTarget
	env.__SuiteSilentTarget = silentTarget
end

---------------------------------------------------------------------------
-- Visuals (ESP via Drawing, chams via Highlight)
---------------------------------------------------------------------------

local function ensurePlayerDrawings(player)
	local set = perPlayerDrawings[player]
	if set then
		return set
	end
	set = {
		box = newDrawing("Square", { ZIndex = 0, Thickness = 1, Color = Color3.new(1, 1, 1), Filled = false, Visible = false }),
		nameTag = newDrawing("Text", { ZIndex = 0, Size = 14, Center = true, Outline = true, Color = Color3.new(1, 1, 1), Visible = false }),
		distanceTag = newDrawing("Text", { ZIndex = 0, Size = 13, Center = true, Outline = true, Color = Color3.new(0.8, 0.8, 0.8), Visible = false }),
		healthBarBack = newDrawing("Line", { ZIndex = 0, Thickness = 3, Color = Color3.new(0, 0, 0), Visible = false }),
		healthBarFront = newDrawing("Line", { ZIndex = 0, Thickness = 2, Color = Color3.new(0.2, 1, 0.2), Visible = false }),
		tracer = newDrawing("Line", { ZIndex = 0, Thickness = 1, Color = Color3.new(1, 1, 1), Visible = false }),
		skeleton = {},
	}
	perPlayerDrawings[player] = set
	return set
end

local SKELETON_LINKS = {
	{ "Head", "UpperTorso" },
	{ "UpperTorso", "LowerTorso" },
	{ "UpperTorso", "LeftUpperArm" }, { "LeftUpperArm", "LeftLowerArm" }, { "LeftLowerArm", "LeftHand" },
	{ "UpperTorso", "RightUpperArm" }, { "RightUpperArm", "RightLowerArm" }, { "RightLowerArm", "RightHand" },
	{ "LowerTorso", "LeftUpperLeg" }, { "LeftUpperLeg", "LeftLowerLeg" }, { "LeftLowerLeg", "LeftFoot" },
	{ "LowerTorso", "RightUpperLeg" }, { "RightUpperLeg", "RightLowerLeg" }, { "RightLowerLeg", "RightFoot" },
}

local function hideSet(set)
	set.box.Visible = false
	set.nameTag.Visible = false
	set.distanceTag.Visible = false
	set.healthBarBack.Visible = false
	set.healthBarFront.Visible = false
	set.tracer.Visible = false
	for _, line in ipairs(set.skeleton) do
		line.Visible = false
	end
end

local function updatePlayerEsp(player)
	local set = ensurePlayerDrawings(player)
	local boxColor = visualColor("box")
	local nameColor = visualColor("nameTag")
	local distanceColor = visualColor("distance")
	local healthBackColor = visualColor("healthBarBack")
	local healthColor = visualColor("healthBar")
	local tracerColor = visualColor("tracer")
	local skeletonColor = visualColor("skeleton")
	if not state.visuals.espEnabled or not isValidTarget(player, state.visuals.teamCheck) then
		hideSet(set)
		return
	end

	local character = player.Character
	local root = getPart(character, "HumanoidRootPart")
	local head = getPart(character, "Head")
	if not root then
		hideSet(set)
		return
	end

	local distance = (Camera.CFrame.Position - root.Position).Magnitude
	if distance > state.visuals.maxDistance then
		hideSet(set)
		return
	end

	local topPoint, topOn = Camera:WorldToViewportPoint((head or root).Position + Vector3.new(0, 0.6, 0))
	local bottomPoint, bottomOn = Camera:WorldToViewportPoint(root.Position - Vector3.new(0, 3, 0))
	if (not topOn and not bottomOn) or topPoint.Z <= 0 then
		hideSet(set)
		return
	end

	local height = math.max(math.abs(bottomPoint.Y - topPoint.Y), 1)
	local width = height * 0.55
	local centerX, top, bottom = topPoint.X, topPoint.Y, bottomPoint.Y

	if state.visuals.box then
		set.box.Visible = true
		set.box.Color = boxColor
		set.box.Position = Vector2.new(centerX - width / 2, top)
		set.box.Size = Vector2.new(width, height)
	else
		set.box.Visible = false
	end

	if state.visuals.nameTag then
		set.nameTag.Visible = true
		set.nameTag.Text = player.DisplayName or player.Name
		set.nameTag.Color = nameColor
		set.nameTag.Position = Vector2.new(centerX, top - 16)
	else
		set.nameTag.Visible = false
	end

	if state.visuals.distance then
		set.distanceTag.Visible = true
		set.distanceTag.Text = string.format("%d studs", math.floor(distance))
		set.distanceTag.Color = distanceColor
		set.distanceTag.Position = Vector2.new(centerX, bottom + 4)
	else
		set.distanceTag.Visible = false
	end

	local humanoid = character:FindFirstChildOfClass("Humanoid")
	if state.visuals.healthBar and humanoid then
		local fraction = math.clamp(humanoid.Health / math.max(humanoid.MaxHealth, 1), 0, 1)
		local barX = centerX - width / 2 - 6
		set.healthBarBack.Visible = true
		set.healthBarBack.Color = healthBackColor
		set.healthBarBack.From = Vector2.new(barX, top)
		set.healthBarBack.To = Vector2.new(barX, bottom)
		set.healthBarFront.Visible = true
		set.healthBarFront.Color = healthColor
		set.healthBarFront.From = Vector2.new(barX, bottom)
		set.healthBarFront.To = Vector2.new(barX, bottom - (bottom - top) * fraction)
	else
		set.healthBarBack.Visible = false
		set.healthBarFront.Visible = false
	end

	if state.visuals.tracer then
		local viewport = Camera.ViewportSize
		set.tracer.Visible = true
		set.tracer.Color = tracerColor
		set.tracer.From = Vector2.new(viewport.X / 2, viewport.Y)
		set.tracer.To = Vector2.new(centerX, bottom)
	else
		set.tracer.Visible = false
	end

	if state.visuals.skeleton then
		for index, link in ipairs(SKELETON_LINKS) do
			local a = getPart(character, link[1])
			local b = getPart(character, link[2])
			local line = set.skeleton[index]
			if not line then
				line = newDrawing("Line", { Thickness = 1, Color = visualColor("skeleton"), ZIndex = 0 })
				set.skeleton[index] = line
			end
			if a and b and line then
				line.Color = skeletonColor
				local pa, onA = Camera:WorldToViewportPoint(a.Position)
				local pb, onB = Camera:WorldToViewportPoint(b.Position)
				if onA and onB and pa.Z > 0 and pb.Z > 0 then
					line.Visible = true
					line.From = Vector2.new(pa.X, pa.Y)
					line.To = Vector2.new(pb.X, pb.Y)
				else
					line.Visible = false
				end
			elseif line then
				line.Visible = false
			end
		end
	else
		for _, line in ipairs(set.skeleton) do
			line.Visible = false
		end
	end
end

local function visualsStep()
	if not HAS_DRAWING then
		return
	end

	-- Drawing overlays are rendered above Roblox ScreenGuis by many executors.
	-- Keep them consistently hidden while the suite is open rather than
	-- toggling individual drawings on/off after they are rendered (which flickers).
	if window and window.Visible then
		for _, set in pairs(perPlayerDrawings) do
			hideSet(set)
		end
		return
	end

	for _, player in ipairs(Players:GetPlayers()) do
		if player ~= LocalPlayer then
			updatePlayerEsp(player)
		end
	end
end

local function isWithinVisualDistance(player)
	if not Camera or not player or not player.Character then
		return false
	end
	local root = getPart(player.Character, "HumanoidRootPart")
	if not root then
		return false
	end
	return (Camera.CFrame.Position - root.Position).Magnitude <= state.visuals.maxDistance
end

local function applyChams(character, enabled, fillColor, outlineColor)
	if not character then
		return
	end
	local highlight = chamsHighlights[character]
	if enabled then
		if not highlight or not highlight.Parent then
			highlight = Instance.new("Highlight")
			highlight.FillTransparency = 0.5
			highlight.OutlineTransparency = 0
			highlight.DepthMode = Enum.HighlightDepthMode.AlwaysOnTop
			highlight.Parent = character
			chamsHighlights[character] = highlight
		end
		highlight.FillColor = fillColor
		highlight.OutlineColor = outlineColor
		highlight.Enabled = true
	elseif highlight then
		-- Keep the instance for quick re-entry into range, but never render it
		-- while disabled, invalid, or beyond the shared ESP distance limit.
		highlight.Enabled = false
	end
end

local function refreshChams()
	local menuIsOpen = window and window.Visible
	local chamsEnabled = state.visuals.chams and not menuIsOpen
	local fillColor = visualColor("chamsFill")
	local outlineColor = visualColor("chamsOutline")
	for _, player in ipairs(Players:GetPlayers()) do
		if player ~= LocalPlayer and player.Character then
			local enabled = chamsEnabled
				and isValidTarget(player, state.visuals.teamCheck)
				and isWithinVisualDistance(player)
			applyChams(player.Character, enabled, fillColor, outlineColor)
		end
	end
end

local function watchPlayer(player)
	if player == LocalPlayer then
		return
	end
	connect(player.CharacterAdded, function()
		task.wait(0.2)
		refreshChams()
	end)
end
for _, player in ipairs(Players:GetPlayers()) do
	watchPlayer(player)
end
connect(Players.PlayerAdded, watchPlayer)
connect(Players.PlayerRemoving, clearPlayerDrawings)

-- Chams require periodic range/team checks, not render-rate checks.
-- A 0.15-second refresh keeps them responsive while avoiding repeated full
-- player/team scans on every rendered frame.
task.spawn(function()
	while env.__SuiteUnload == unload do
		refreshChams()
		task.wait(0.15)
	end
end)

---------------------------------------------------------------------------
-- Configs
---------------------------------------------------------------------------

local function configPath(name)
	return CONFIG_FOLDER .. "/" .. name .. ".json"
end

local function ensureConfigFolder()
	if HAS_FS and not isfolder(CONFIG_FOLDER) then
		makefolder(CONFIG_FOLDER)
	end
end

local function isBindObject(value)
	if type(value) ~= "table" then
		return false
	end
	-- Executor wrappers can expose Roblox signals as table-like objects.
	-- Probe bind fields safely so one unusual runtime object cannot abort a save.
	local ok, key, mode = pcall(function()
		return value.key, value.mode
	end)
	return ok and typeof(key) == "EnumItem" and type(mode) == "string"
end

local function serializeValue(value, seen, depth)
	depth = depth or 0
	if depth > 32 then
		return nil
	end
	if typeof(value) == "EnumItem" then
		-- tostring(EnumItem.EnumType) can vary by executor: some return
		-- "Enum.KeyCode", while others return only "KeyCode".
		local enumTypeText = tostring(value.EnumType)
		local enumTypeName = enumTypeText:match("^Enum%.(.+)$") or enumTypeText
		if type(enumTypeName) ~= "string" or enumTypeName == "" or not Enum[enumTypeName] then
			error("Could not serialize enum type: " .. enumTypeText)
		end
		return {
			__suiteType = "EnumItem",
			enumType = enumTypeName,
			name = value.Name,
		}
	end

	if type(value) ~= "table" then
		-- JSON configs contain settings only, never live Roblox instances,
		-- signals, connections, functions, threads, or other runtime objects.
		local valueType = typeof(value)
		if valueType == "nil" or valueType == "string" or valueType == "number"
			or valueType == "boolean" then
			return value
		end
		return nil
	end

	seen = seen or {}
	if seen[value] then
		return nil
	end
	seen[value] = true

	if isBindObject(value) then
		local serializedBind = {
			__suiteType = "Bind",
			key = serializeValue(value.key, seen, depth + 1),
			mode = value.mode,
			toggled = value.toggled == true,
			-- A held key cannot truthfully remain held after loading a config.
			holding = value.holding == true,
		}
		seen[value] = nil
		return serializedBind
	end

	local out = {}
	for key, child in pairs(value) do
		if type(key) == "string" or type(key) == "number" then
			local serialized = serializeValue(child, seen, depth + 1)
			if serialized ~= nil then
				out[key] = serialized
			end
		end
	end
	seen[value] = nil
	return out
end

local function restoreValue(current, saved)
	if type(saved) ~= "table" then
		return saved
	end

	if saved.__suiteType == "EnumItem" then
		-- Older or malformed config files may contain an incomplete EnumItem
		-- record (for example, a missing enumType). Never let that abort autoload.
		local enumTypeName = saved.enumType
		local enumItemName = saved.name
		if type(enumTypeName) ~= "string" or enumTypeName == ""
			or type(enumItemName) ~= "string" or enumItemName == "" then
			return current
		end
		local enumType = Enum[enumTypeName]
		if not enumType then
			return current
		end
		local ok, enumItem = pcall(function()
			return enumType[enumItemName]
		end)
		if ok and typeof(enumItem) == "EnumItem" then
			return enumItem
		end
		return current
	end

	if saved.__suiteType == "Bind" then
		-- Mutate the existing bind so UI callbacks and the input registry keep
		-- pointing at the same object after a config is loaded.
		local bind = type(current) == "table" and current or {
			key = Enum.KeyCode.Unknown,
			mode = "Toggle",
			holding = false,
			toggled = false,
		}
		local restoredKey = restoreValue(bind.key, saved.key)
		if typeof(restoredKey) == "EnumItem" then bind.key = restoredKey end
		if table.find(MODES, saved.mode) then bind.mode = saved.mode end
		bind.toggled = saved.toggled == true
		-- A key cannot still be physically held just because a config was loaded.
		bind.holding = false
		return bind
	end

	local destination = type(current) == "table" and current or {}
	for key, child in pairs(saved) do
		if key ~= "__suiteType" then
			destination[key] = restoreValue(destination[key], child)
		end
	end
	return destination
end

local function serializeSection(section)
	return serializeValue(section)
end

local function mergeSection(destination, source)
	if type(source) ~= "table" or type(destination) ~= "table" then
		return
	end
	for key, value in pairs(source) do
		destination[key] = restoreValue(destination[key], value)
	end
end

local function saveConfig(name)
	if not HAS_FS then
		return false, "This executor has no file functions (writefile/readfile/isfolder/makefolder/listfiles required)."
	end
	name = name:gsub("[^%w _%-]", "")
	if name == "" then
		return false, "Enter a config name first."
	end
	local folderOk, folderError = pcall(function()
		if not isfolder(CONFIG_FOLDER) then
			makefolder(CONFIG_FOLDER)
		end
	end)
	if not folderOk then
		return false, "Could not create config folder '" .. CONFIG_FOLDER .. "': " .. tostring(folderError)
	end
	if not pcall(function()
		if not isfolder(CONFIG_FOLDER) then error("Folder was not created.") end
	end) then
		return false, "Config folder '" .. CONFIG_FOLDER .. "' is unavailable."
	end

	local payload = {
		combat = serializeSection(state.combat),
		silent = serializeSection(state.silent),
		alwaysBackstab = serializeSection(state.alwaysBackstab),
		extendMeleeRange = serializeSection(state.extendMeleeRange),
		visuals = serializeSection(state.visuals),
		world = serializeSection(state.world),
		movement = serializeSection(state.movement),
		rapidFire = serializeSection(state.rapidFire),
		ragebot = serializeSection(state.ragebot),
		-- Every feature setting must be included in the config payload.
		slideMultiplier = tonumber(state.movement.slideMultiplier) or 1.0,
		noclipEnabled = state.movement.noclipEnabled == true,
		settings = serializeSection(state.settings),
		menuKey = serializeValue(MENU_KEY),
		configVersion = 7,
	}
	local encodeOk, encoded = pcall(HttpService.JSONEncode, HttpService, payload)
	if not encodeOk then
		return false, "Could not encode settings."
	end

	local writeOk, writeError = pcall(writefile, configPath(name), encoded)
	if not writeOk then
		return false, "Could not write the file: " .. tostring(writeError)
	end

	-- Some executors can report a successful write call without the expected
	-- contents being readable afterward. Verify the actual file before success.
	local verifyOk, written = pcall(readfile, configPath(name))
	if not verifyOk or written ~= encoded then
		return false, "Write could not be verified. The config was not confirmed saved."
	end
	return true, "Saved \"" .. name .. "\" successfully."
end

local setDeviceSpoofEnabled, restoreDeviceSpoofHook
local extendMeleeRangeSlider

local function loadConfig(name)
	-- Defer config changes through the complete Ragebot death handoff.
	-- The death latch remains set after the character respawns until Ragebot has
	-- finished its death cleanup and the old round's timer window has passed.
	local currentCharacter = LocalPlayer.Character
	local currentHumanoid = currentCharacter and currentCharacter:FindFirstChildOfClass("Humanoid")
	local currentRoot = currentCharacter and currentCharacter:FindFirstChild("HumanoidRootPart")
	if not currentHumanoid or currentHumanoid.Health <= 0 or not currentRoot then
		-- Wait for a living character before applying any part of the config.
		state._pendingConfigName = name
		return true, "Queued \"" .. name .. "\". It will load when you are alive."
	end
	state._pendingConfigName = nil
	if not HAS_FS then
		return false, "This executor has no file functions."
	end
	local readOk, raw = pcall(readfile, configPath(name))
	if not readOk or type(raw) ~= "string" then
		return false, "Config \"" .. name .. "\" was not found."
	end
	local decodeOk, data = pcall(HttpService.JSONDecode, HttpService, raw)
	if not decodeOk or type(data) ~= "table" then
		return false, "Config file is corrupted."
	end
	local savedConfigVersion = tonumber(data.configVersion) or 0
	if savedConfigVersion < 7 then
		-- "Closest" was inserted at index 1; preserve older Head/Root/Torso selections.
		for _, sectionName in ipairs({ "combat", "silent" }) do
			local sectionData = data[sectionName]
			if type(sectionData) == "table" and sectionData.targetPartIndex ~= nil then
				sectionData.targetPartIndex = math.clamp((tonumber(sectionData.targetPartIndex) or 1) + 1, 2, #TARGET_PARTS)
			end
		end
	end
	-- Preserve authoritative round/return anchors across the transient cycle reset.
	-- Otherwise a mid-round config load can mistake a void/attack position for
	-- the round start when Ragebot next engages.
	local ragebotRoundSnapshot = {
		originalCFrame = state.ragebot._ragebotOriginalCFrame,
		roundStartCFrame = state.ragebot._roundStartCFrame,
		roundActive = state.ragebot._ragebotRoundActive,
		resultLatched = state.ragebot._ragebotResultLatched,
		resultTimerMovedOffStart = state.ragebot._resultTimerMovedOffStart,
		deathLatched = state.ragebot._ragebotDeathLatched,
		roundSawTimerOffStart = state.ragebot._roundSawTimerOffStart,
		statusKnown = state.ragebot._roundStatusKnown,
		statusValue = state.ragebot._roundStatusValue,
		anchorConfidence = state.ragebot._roundAnchorConfidence,
		engaged = state.ragebot._ragebotEngaged,
		returnedToOriginal = state.ragebot._ragebotReturnedToOriginal,
	}
	-- Stop transient input/target/phase state before applying new settings.
	if not ragebotRoundSnapshot.deathLatched and state.ragebot and type(state.ragebot.resetCycle) == "function" then
		pcall(state.ragebot.resetCycle)
	end
	-- Clear regular aim's cached target and fractional mouse movement as well,
	-- so the newly loaded config cannot inherit an old camera-steering frame.
	combatTargetPlayer = nil
	mouseResidual = Vector2.zero
	mergeSection(state.combat, data.combat)
	mergeSection(state.silent, data.silent)
	mergeSection(state.alwaysBackstab, data.alwaysBackstab)
	state.alwaysBackstab.enabled = state.alwaysBackstab.enabled == true
	mergeSection(state.extendMeleeRange, data.extendMeleeRange)
	state.extendMeleeRange.enabled = state.extendMeleeRange.enabled == true
	state.extendMeleeRange.range = math.clamp(tonumber(state.extendMeleeRange.range) or 10, 5, 50)
	-- Config loading changes state directly, so synchronize the dependent slider too.
	if extendMeleeRangeSlider then
		extendMeleeRangeSlider.Visible = state.extendMeleeRange.enabled
	end
	state.combat.targetPartIndex = math.clamp(tonumber(state.combat.targetPartIndex) or 1, 1, #TARGET_PARTS)
	state.silent.targetPartIndex = math.clamp(tonumber(state.silent.targetPartIndex) or 1, 1, #TARGET_PARTS)
	mergeSection(state.visuals, data.visuals)
	mergeSection(state.world, data.world)
	-- Device Spoof is opt-in per config. Older configs (or configs without a
	-- world.deviceSpoofEnabled field) must actively turn off any live spoof
	-- left by a previously loaded config, rather than inherit the old state.
	state.world.deviceSpoofEnabled = type(data.world) == "table"
		and data.world.deviceSpoofEnabled == true
	-- Reconcile the live controller hook immediately after restoring the flag.
	if type(setDeviceSpoofEnabled) == "function" then
		local spoofOk, spoofError = pcall(setDeviceSpoofEnabled, state.world.deviceSpoofEnabled == true)
		if not spoofOk then
			state.world.deviceSpoofEnabled = false
			if type(warn) == "function" then
				warn("[SUITE] Device Spoof config apply failed: " .. tostring(spoofError))
			end
		end
	end
	state.world.ambienceStrength = math.clamp(tonumber(state.world.ambienceStrength) or 50, 0, 100)
	state.world.exposure = math.clamp(tonumber(state.world.exposure) or 1, 0.5, 2)
	state.world.snowAmount = math.clamp(tonumber(state.world.snowAmount) or 50, 0, 100)
	state.world.rainAmount = math.clamp(tonumber(state.world.rainAmount) or 50, 0, 100)
	state.world.fogIntensity = math.clamp(tonumber(state.world.fogIntensity) or 50, 0, 100)
	mergeSection(state.movement, data.movement)
	mergeSection(state.rapidFire, data.rapidFire)
	state.rapidFire.intervalMs = math.clamp(tonumber(state.rapidFire.intervalMs) or 50, 10, 100)
	-- Apply Ragebot settings immediately through the same setters used by its UI.
	if type(state.ragebot._applyConfig) == "function" then
		state.ragebot._applyConfig(type(data.ragebot) == "table" and data.ragebot or {})
	end
	-- Restore round identity after the transient cycle reset. Round detection
	-- remains authoritative even when the loaded config disables Ragebot.
	state.ragebot._ragebotOriginalCFrame = ragebotRoundSnapshot.originalCFrame or ragebotRoundSnapshot.roundStartCFrame
	state.ragebot._roundStartCFrame = ragebotRoundSnapshot.roundStartCFrame
	state.ragebot._ragebotRoundActive = ragebotRoundSnapshot.roundActive == true
	state.ragebot._ragebotResultLatched = ragebotRoundSnapshot.resultLatched == true
	state.ragebot._resultTimerMovedOffStart = ragebotRoundSnapshot.resultTimerMovedOffStart == true
	state.ragebot._ragebotDeathLatched = ragebotRoundSnapshot.deathLatched == true
	state.ragebot._roundSawTimerOffStart = ragebotRoundSnapshot.roundSawTimerOffStart ~= false
	state.ragebot._roundStatusKnown = ragebotRoundSnapshot.statusKnown == true
	state.ragebot._roundStatusValue = ragebotRoundSnapshot.statusValue
	state.ragebot._roundAnchorConfidence = ragebotRoundSnapshot.anchorConfidence
	state.ragebot._ragebotEngaged = ragebotRoundSnapshot.engaged == true
	state.ragebot._ragebotReturnedToOriginal = ragebotRoundSnapshot.returnedToOriginal == true
	-- A config restores bind keys and modes, but never restores a live Toggle state.
	-- Every Toggle bind starts inactive after each load (including queued respawn loads).
	for _, bind in ipairs({
		state.combat.bind,
		state.silent.bind,
		state.movement.bind,
		state.movement.walkSpeedBind,
		state.movement.slideBind,
		state.movement.noclipBind,
	}) do
		if type(bind) == "table" then
			bind.toggled = false
			bind.holding = false
		end
	end
	-- Explicit top-level fallback supports configs saved before/after the
	-- movement section's serialization format changes.
	local savedSlideMultiplier = data.slideMultiplier
	if savedSlideMultiplier == nil and type(data.movement) == "table" then
		savedSlideMultiplier = data.movement.slideMultiplier
	end
	if type(savedSlideMultiplier) == "number" then
		state.movement.slideMultiplier = math.clamp(savedSlideMultiplier, 1, 5)
	end
	if type(data.noclipEnabled) == "boolean" then
		state.movement.noclipEnabled = data.noclipEnabled
	end
	mergeSection(state.settings, data.settings)
	if data.menuKey ~= nil then
		local restoredMenuKey = restoreValue(MENU_KEY, data.menuKey)
		if typeof(restoredMenuKey) == "EnumItem" then MENU_KEY = restoredMenuKey end
	end
	state.settings.themeIndex = math.clamp(state.settings.themeIndex, 1, #THEMES)
	if menuKeyButton then menuKeyButton.Text = MENU_KEY.Name end
	if state.silent.enabled then
		ensureSilentHooks()
	end
	refreshChams()
	refreshAll()
	return true, "Loaded \"" .. name .. "\"."
end

local function deleteConfig(name)
	if typeof(delfile) ~= "function" then
		return false, "This executor cannot delete files."
	end
	local ok = pcall(delfile, configPath(name))
	return ok, ok and ("Deleted \"" .. name .. "\".") or "Could not delete the file."
end

local function listConfigs()
	if not HAS_FS then
		return {}
	end
	ensureConfigFolder()
	local ok, files = pcall(listfiles, CONFIG_FOLDER)
	if not ok then
		return {}
	end
	local names = {}
	for _, path in ipairs(files) do
		local fileName = path:match("([^/\\]+)%.json$")
		-- Weapon loadouts are managed by the cosmetics page, never normal configs.
		local lowerName = fileName and string.lower(fileName) or ""
		local isWeaponLoadout = lowerName:find("weapon", 1, true) and lowerName:find("loadout", 1, true)
		if fileName and not isWeaponLoadout and lowerName ~= "weapon_cosmetics" then
			table.insert(names, fileName)
		end
	end
	table.sort(names)
	return names
end

local AUTOLOAD_FILE = CONFIG_FOLDER .. "/autoload.txt"
local autoloadConfigName = nil

local function readAutoloadConfig()
	if not HAS_FS then return nil end
	ensureConfigFolder()
	local ok, value = pcall(readfile, AUTOLOAD_FILE)
	if ok and type(value) == "string" and value ~= "" then
		for _, name in ipairs(listConfigs()) do
			if name == value then return name end
		end
	end
	return nil
end

local function writeAutoloadConfig(name)
	if not HAS_FS then return false end
	ensureConfigFolder()
	local ok = pcall(writefile, AUTOLOAD_FILE, name or "")
	return ok
end

autoloadConfigName = readAutoloadConfig()

local function createConfig(name)
	if not HAS_FS then
		return false, "This executor has no file functions."
	end
	name = name:gsub("[^%w _%-]", "")
	if name == "" then
		return false, "Enter a config name first."
	end
	for _, existingName in ipairs(listConfigs()) do
		if existingName:lower() == name:lower() then
			return false, "A config with that name already exists. Choose a different name."
		end
	end
	return saveConfig(name)
end

local function renameConfig(oldName, newName)
	if not HAS_FS then
		return false, "This executor has no file functions."
	end
	newName = newName:gsub("[^%w _%-]", "")
	if newName == "" then
		return false, "Enter a new config name."
	end
	if oldName:lower() == newName:lower() then
		return true, "Config name unchanged."
	end
	for _, existingName in ipairs(listConfigs()) do
		if existingName:lower() == newName:lower() then
			return false, "A config with that name already exists."
		end
	end

	local oldPath, newPath = configPath(oldName), configPath(newName)
	if typeof(renamefile) == "function" then
		local callOk, result = pcall(renamefile, oldPath, newPath)
		local ok = callOk and result ~= false
		return ok, ok and ("Renamed to \"" .. newName .. "\".") or "Could not rename the config."
	end

	if typeof(readfile) ~= "function" or typeof(writefile) ~= "function" or typeof(delfile) ~= "function" then
		return false, "This executor cannot rename config files."
	end
	local readOk, contents = pcall(readfile, oldPath)
	if not readOk or type(contents) ~= "string" then
		return false, "Config file was not found."
	end
	local writeOk = pcall(writefile, newPath, contents)
	if not writeOk then
		return false, "Could not write the renamed config."
	end
	local deleteOk = pcall(delfile, oldPath)
	if not deleteOk then
		pcall(delfile, newPath)
		return false, "Could not finish renaming the config."
	end
	return true, "Renamed to \"" .. newName .. "\"."
end

---------------------------------------------------------------------------
-- UI toolkit
---------------------------------------------------------------------------

local function getGuiParent()
	if typeof(gethui) == "function" then
		local ok, container = pcall(gethui)
		if ok and container then
			return container
		end
	end
	local ok, coreGui = pcall(function() return game:GetService("CoreGui") end)
	if ok and coreGui then
		return coreGui
	end
	return LocalPlayer:WaitForChild("PlayerGui")
end

local orderCounters = setmetatable({}, { __mode = "k" })
local function nextOrder(parent)
	orderCounters[parent] = (orderCounters[parent] or 0) + 1
	return orderCounters[parent]
end

local function bindTheme(instance, property, role)
	table.insert(themeBindings, { instance, property, role })
	instance[property] = theme[role]
end

local function applyTheme()
	theme = THEMES[state.settings.themeIndex]
	for index = #themeBindings, 1, -1 do
		local entry = themeBindings[index]
		if gui and entry[1]:IsDescendantOf(gui) then
			entry[1][entry[2]] = theme[entry[3]]
		else
			table.remove(themeBindings, index)
		end
	end
	refreshAll()
end

local function addCorner(instance, radius)
	local corner = Instance.new("UICorner")
	corner.CornerRadius = UDim.new(0, radius)
	corner.Parent = instance
end

local function addPadding(instance, top, right, bottom, left)
	local padding = Instance.new("UIPadding")
	padding.PaddingTop = UDim.new(0, top)
	padding.PaddingRight = UDim.new(0, right)
	padding.PaddingBottom = UDim.new(0, bottom)
	padding.PaddingLeft = UDim.new(0, left)
	padding.Parent = instance
end

local function addList(instance, gap)
	local layout = Instance.new("UIListLayout")
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Padding = UDim.new(0, gap)
	layout.Parent = instance
	return layout
end

local function makeLabel(parent, text, size, bold, role, alignment)
	local label = Instance.new("TextLabel")
	label.BackgroundTransparency = 1
	label.Font = bold and Enum.Font.GothamBold or Enum.Font.Gotham
	label.TextSize = size
	label.Text = text
	label.TextXAlignment = alignment or Enum.TextXAlignment.Left
	label.TextWrapped = true
	label.Parent = parent
	bindTheme(label, "TextColor3", role)
	return label
end

local function tween(instance, properties)
	TweenService:Create(instance, TweenInfo.new(0.14, Enum.EasingStyle.Quad), properties):Play()
end

-- A card with a title. Rows are added to the returned frame.
local function makeSection(page, title)
	local card = Instance.new("Frame")
	card.Size = UDim2.new(1, 0, 0, 0)
	card.AutomaticSize = Enum.AutomaticSize.Y
	card.BorderSizePixel = 0
	card.LayoutOrder = nextOrder(page)
	card.Parent = page
	bindTheme(card, "BackgroundColor3", "Panel")
	addCorner(card, 8)
	addPadding(card, 10, 12, 10, 12)
	addList(card, 6)

	local header = makeLabel(card, string.upper(title), 11, true, "Accent")
	header.Size = UDim2.new(1, 0, 0, 16)
	header.LayoutOrder = nextOrder(card)
	return card
end

local function colorToHSV(rgb)
	local color = Color3.fromRGB(
		math.clamp(tonumber(rgb.r) or 255, 0, 255),
		math.clamp(tonumber(rgb.g) or 255, 0, 255),
		math.clamp(tonumber(rgb.b) or 255, 0, 255)
	)
	return Color3.toHSV(color)
end

local function addColorSwatch(parent, colorKey, position, size)
	local swatch = Instance.new("TextButton")
	swatch.Size = size or UDim2.fromOffset(18, 18)
	swatch.Position = position
	swatch.Text = ""
	swatch.AutoButtonColor = false
	swatch.BorderSizePixel = 0
	swatch.ZIndex = 30
	swatch.Parent = parent
	addCorner(swatch, 4)
	local stroke = Instance.new("UIStroke")
	stroke.Thickness = 1
	stroke.Color = theme.SubText
	stroke.Parent = swatch

	local picker = Instance.new("Frame")
	picker.Name = "ColorPicker_" .. colorKey
	picker.Size = UDim2.fromOffset(224, 224)
	picker.Visible = false
	picker.BorderSizePixel = 0
	picker.ZIndex = 50
	picker.Parent = gui
	picker.BackgroundColor3 = theme.Panel
	addCorner(picker, 8)
	local pickerStroke = Instance.new("UIStroke")
	pickerStroke.Color = theme.Off
	pickerStroke.Thickness = 1
	pickerStroke.Parent = picker
	addPadding(picker, 10, 10, 10, 10)

	local title = makeLabel(picker, "COLOR PICKER", 11, true, "Accent")
	title.Size = UDim2.new(1, 0, 0, 16)
	title.ZIndex = 51

	local preview = Instance.new("Frame")
	preview.Size = UDim2.fromOffset(24, 16)
	preview.Position = UDim2.new(1, -24, 0, 0)
	preview.BorderSizePixel = 0
	preview.ZIndex = 51
	preview.Parent = picker
	addCorner(preview, 3)

	local sv = Instance.new("TextButton")
	sv.Size = UDim2.new(1, 0, 0, 132)
	sv.Position = UDim2.fromOffset(0, 24)
	sv.Text = ""
	sv.AutoButtonColor = false
	sv.BorderSizePixel = 0
	sv.ZIndex = 51
	sv.Parent = picker
	addCorner(sv, 4)

	local svColor = Instance.new("Frame")
	svColor.Size = UDim2.fromScale(1, 1)
	svColor.BackgroundColor3 = Color3.new(1, 0, 0)
	svColor.BorderSizePixel = 0
	svColor.ZIndex = 52
	svColor.Parent = sv
	addCorner(svColor, 4)
	local white = Instance.new("Frame")
	white.Size = UDim2.fromScale(1, 1)
	white.BackgroundColor3 = Color3.new(1, 1, 1)
	white.BorderSizePixel = 0
	white.ZIndex = 53
	white.Parent = svColor
	addCorner(white, 4)
	local whiteGradient = Instance.new("UIGradient")
	whiteGradient.Transparency = NumberSequence.new({
		NumberSequenceKeypoint.new(0, 0),
		NumberSequenceKeypoint.new(1, 1),
	})
	whiteGradient.Parent = white
	local black = Instance.new("Frame")
	black.Size = UDim2.fromScale(1, 1)
	black.BackgroundColor3 = Color3.new(0, 0, 0)
	black.BorderSizePixel = 0
	black.ZIndex = 54
	black.Parent = svColor
	addCorner(black, 4)
	local blackGradient = Instance.new("UIGradient")
	blackGradient.Rotation = 90
	blackGradient.Transparency = NumberSequence.new({
		NumberSequenceKeypoint.new(0, 1),
		NumberSequenceKeypoint.new(1, 0),
	})
	blackGradient.Parent = black

	local selector = Instance.new("Frame")
	selector.Size = UDim2.fromOffset(10, 10)
	selector.AnchorPoint = Vector2.new(0.5, 0.5)
	selector.BackgroundTransparency = 1
	selector.BorderSizePixel = 0
	selector.ZIndex = 56
	selector.Parent = sv
	local selectorStroke = Instance.new("UIStroke")
	selectorStroke.Color = Color3.new(1, 1, 1)
	selectorStroke.Thickness = 1.5
	selectorStroke.Parent = selector
	addCorner(selector, 5)

	local hue = Instance.new("TextButton")
	hue.Size = UDim2.new(1, 0, 0, 12)
	hue.Position = UDim2.fromOffset(0, 164)
	hue.Text = ""
	hue.AutoButtonColor = false
	hue.BorderSizePixel = 0
	hue.ZIndex = 51
	hue.Parent = picker
	addCorner(hue, 6)
	local hueGradient = Instance.new("UIGradient")
	hueGradient.Color = ColorSequence.new({
		ColorSequenceKeypoint.new(0.00, Color3.fromRGB(255, 0, 0)),
		ColorSequenceKeypoint.new(0.17, Color3.fromRGB(255, 255, 0)),
		ColorSequenceKeypoint.new(0.33, Color3.fromRGB(0, 255, 0)),
		ColorSequenceKeypoint.new(0.50, Color3.fromRGB(0, 255, 255)),
		ColorSequenceKeypoint.new(0.67, Color3.fromRGB(0, 0, 255)),
		ColorSequenceKeypoint.new(0.83, Color3.fromRGB(255, 0, 255)),
		ColorSequenceKeypoint.new(1.00, Color3.fromRGB(255, 0, 0)),
	})
	hueGradient.Parent = hue

	local hexLabel = makeLabel(picker, "#FFFFFF", 11, true, "Text")
	hexLabel.Size = UDim2.new(1, -58, 0, 18)
	hexLabel.Position = UDim2.fromOffset(0, 184)
	hexLabel.ZIndex = 51
	local close = Instance.new("TextButton")
	close.Size = UDim2.fromOffset(48, 20)
	close.Position = UDim2.new(1, -48, 0, 182)
	close.Text = "DONE"
	close.Font = Enum.Font.GothamBold
	close.TextSize = 10
	close.TextColor3 = theme.Text
	close.BackgroundColor3 = theme.Element
	close.BorderSizePixel = 0
	close.ZIndex = 51
	close.Parent = picker
	addCorner(close, 4)

	local h, s, v = 0, 1, 1
	local draggingSV, draggingHue = false, false
	local function readRGB()
		return state.visuals.colors[colorKey]
	end
	local function update()
		local rgb = Color3.fromHSV(h, s, v)
		local r, g, b = math.floor(rgb.R * 255 + 0.5), math.floor(rgb.G * 255 + 0.5), math.floor(rgb.B * 255 + 0.5)
		state.visuals.colors[colorKey] = { r = r, g = g, b = b }
		swatch.BackgroundColor3 = rgb
		preview.BackgroundColor3 = rgb
		svColor.BackgroundColor3 = Color3.fromHSV(h, 1, 1)
		selector.Position = UDim2.new(s, 0, 1 - v, 0)
		hexLabel.Text = string.format("#%02X%02X%02X", r, g, b)
		if colorKey == "chamsFill" or colorKey == "chamsOutline" then
			refreshChams()
		end
	end
	local function syncFromState()
		h, s, v = colorToHSV(readRGB())
		update()
	end
	local function updateSV(x, y)
		s = math.clamp((x - sv.AbsolutePosition.X) / math.max(sv.AbsoluteSize.X, 1), 0, 1)
		v = 1 - math.clamp((y - sv.AbsolutePosition.Y) / math.max(sv.AbsoluteSize.Y, 1), 0, 1)
		update()
	end
	local function updateHue(x)
		h = math.clamp((x - hue.AbsolutePosition.X) / math.max(hue.AbsoluteSize.X, 1), 0, 1)
		update()
	end

	swatch.MouseButton1Click:Connect(function()
		for _, child in ipairs(gui:GetChildren()) do
			if child.Name:match("^ColorPicker_") and child ~= picker then
				child.Visible = false
			end
		end
		syncFromState()
		picker.Position = UDim2.fromOffset(
			math.clamp(swatch.AbsolutePosition.X - gui.AbsolutePosition.X - 206, 8, math.max(8, gui.AbsoluteSize.X - 232)),
			math.clamp(swatch.AbsolutePosition.Y - gui.AbsolutePosition.Y - 110, 8, math.max(8, gui.AbsoluteSize.Y - 232))
		)
		picker.Visible = true
	end)
	close.MouseButton1Click:Connect(function() picker.Visible = false end)
	sv.InputBegan:Connect(function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			draggingSV = true
			updateSV(input.Position.X, input.Position.Y)
		end
	end)
	hue.InputBegan:Connect(function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			draggingHue = true
			updateHue(input.Position.X)
		end
	end)
	connect(UserInputService.InputChanged, function(input)
		if input.UserInputType == Enum.UserInputType.MouseMovement or input.UserInputType == Enum.UserInputType.Touch then
			if draggingSV then updateSV(input.Position.X, input.Position.Y) end
			if draggingHue then updateHue(input.Position.X) end
		end
	end)
	connect(UserInputService.InputEnded, function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			draggingSV, draggingHue = false, false
		end
	end)
	table.insert(refreshers, function()
		if not picker.Visible then
			swatch.BackgroundColor3 = visualColor(colorKey)
		end
	end)
	swatch.BackgroundColor3 = visualColor(colorKey)
	return swatch
end

local function addToggle(parent, text, get, set, colorKeys)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 26)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, text, 13, false, "Text")
	local keyList = type(colorKeys) == "string" and { colorKeys } or colorKeys
	local chipCount = type(keyList) == "table" and #keyList or 0
	local rightReserve = 50 + chipCount * 24
	label.Size = UDim2.new(1, -rightReserve, 1, 0)

	if chipCount > 0 then
		for index, key in ipairs(keyList) do
			addColorSwatch(row, key, UDim2.new(1, -(36 + chipCount * 24) + (index - 1) * 24, 0.5, -9), UDim2.fromOffset(18, 18))
		end
	end

	local switch = Instance.new("TextButton")
	switch.Size = UDim2.fromOffset(36, 18)
	switch.Position = UDim2.new(1, -36, 0.5, -9)
	switch.Text = ""
	switch.AutoButtonColor = false
	switch.BorderSizePixel = 0
	switch.Parent = row
	addCorner(switch, 9)

	local dot = Instance.new("Frame")
	dot.Size = UDim2.fromOffset(14, 14)
	dot.BorderSizePixel = 0
	dot.BackgroundColor3 = Color3.new(1, 1, 1)
	dot.Parent = switch
	addCorner(dot, 7)

	local function refresh()
		local on = get()
		tween(switch, { BackgroundColor3 = on and theme.Accent or theme.Off })
		tween(dot, { Position = on and UDim2.fromOffset(20, 2) or UDim2.fromOffset(2, 2) })
	end
	switch.MouseButton1Click:Connect(function()
		set(not get())
		refreshAll()
	end)
	table.insert(refreshers, refresh)
	refresh()
	return row
end

local function addSlider(parent, text, minValue, maxValue, get, set, suffix, step, formatValue, editableValue)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 38)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, text, 13, false, "Text")
	label.Size = UDim2.new(1, -60, 0, 18)

	local refresh
	local valueLabel = Instance.new("TextBox")
	valueLabel.BackgroundTransparency = 1
	valueLabel.Font = Enum.Font.GothamBold
	valueLabel.TextSize = 13
	valueLabel.TextXAlignment = Enum.TextXAlignment.Right
	valueLabel.ClearTextOnFocus = false
	valueLabel.Parent = row
	bindTheme(valueLabel, "TextColor3", "SubText")
	local function canEdit()
		if type(editableValue) == "function" then return editableValue() end
		return editableValue ~= false
	end
	valueLabel.Focused:Connect(function()
		if not canEdit() then valueLabel:ReleaseFocus() return end
		valueLabel.Text = ""
	end)
	valueLabel.FocusLost:Connect(function()
		if not canEdit() then refresh() return end
		local entered = tonumber(valueLabel.Text)
		if entered then
			local snapped = entered
			if step then
				snapped = minValue + math.floor((entered - minValue) / step + 0.5) * step
				local precision = step < 1 and 10 or 1
				snapped = math.floor(snapped * precision + 0.5) / precision
			else
				snapped = math.floor(entered + 0.5)
			end
			set(math.clamp(snapped, minValue, maxValue))
		end
		refresh()
	end)
	valueLabel.Size = UDim2.new(0, 60, 0, 18)
	valueLabel.Position = UDim2.new(1, -60, 0, 0)

	local track
	track = Instance.new("TextButton")
	track.Size = UDim2.new(1, 0, 0, 8)
	track.Position = UDim2.new(0, 0, 0, 24)
	track.Text = ""
	track.AutoButtonColor = false
	track.BorderSizePixel = 0
	track.Parent = row
	bindTheme(track, "BackgroundColor3", "Off")
	addCorner(track, 4)

	local fill = Instance.new("Frame")
	fill.BorderSizePixel = 0
	fill.Size = UDim2.new(0, 0, 1, 0)
	fill.Parent = track
	bindTheme(fill, "BackgroundColor3", "Accent")
	addCorner(fill, 4)

	refresh = function()
		local value = get()
		local editable = canEdit()
		fill.Size = UDim2.new((value - minValue) / (maxValue - minValue), 0, 1, 0)
		valueLabel.Text = step and step < 1 and string.format("%.1f", value) or tostring(math.floor(value + 0.5))
		valueLabel.TextEditable = editable
		valueLabel.TextTransparency = editable and 0 or 0.45
		label.TextTransparency = editable and 0 or 0.45
		track.Active = editable
		track.Selectable = editable
		track.BackgroundTransparency = editable and 0 or 0.45
		fill.BackgroundTransparency = editable and 0 or 0.45
	end

	local function setFromX(x)
		if not canEdit() then return end
		local fraction = math.clamp((x - track.AbsolutePosition.X) / math.max(track.AbsoluteSize.X, 1), 0, 1)
		local rawValue = minValue + (maxValue - minValue) * fraction
		local snappedValue
		if step then
			snappedValue = minValue + math.floor((rawValue - minValue) / step + 0.5) * step
			local precision = step < 1 and 10 or 1
			snappedValue = math.floor(snappedValue * precision + 0.5) / precision
		else
			snappedValue = math.floor(rawValue + 0.5)
		end
		set(snappedValue)
		refresh()
	end

	local dragging = false
	track.InputBegan:Connect(function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			dragging = true
			setFromX(input.Position.X)
		end
	end)
	connect(UserInputService.InputChanged, function(input)
		if dragging and (input.UserInputType == Enum.UserInputType.MouseMovement or input.UserInputType == Enum.UserInputType.Touch) then
			setFromX(input.Position.X)
		end
	end)
	connect(UserInputService.InputEnded, function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			dragging = false
		end
	end)

	table.insert(refreshers, refresh)
	refresh()
	return row
end

local function addColorControls(parent, labelText, colorKey)
	local heading = makeLabel(parent, labelText, 12, true, "SubText")
	heading.Size = UDim2.new(1, 0, 0, 18)
	heading.LayoutOrder = nextOrder(parent)
	for _, channel in ipairs({ "r", "g", "b" }) do
		local channelName = string.upper(channel)
		addSlider(parent, channelName, 0, 255,
			function()
				return state.visuals.colors[colorKey][channel]
			end,
			function(value)
				state.visuals.colors[colorKey][channel] = value
				if colorKey == "chamsFill" or colorKey == "chamsOutline" then
					refreshChams()
				end
			end,
			"")
	end
end

local function addCycle(parent, text, options, get, set)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 28)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, text, 13, false, "Text")
	label.Size = UDim2.new(1, -130, 1, 0)

	local chip = Instance.new("TextButton")
	chip.Size = UDim2.fromOffset(120, 24)
	chip.Position = UDim2.new(1, -120, 0.5, -12)
	chip.AutoButtonColor = false
	chip.BorderSizePixel = 0
	chip.Font = Enum.Font.GothamBold
	chip.TextSize = 12
	chip.Parent = row
	bindTheme(chip, "BackgroundColor3", "Element")
	bindTheme(chip, "TextColor3", "Text")
	addCorner(chip, 6)

	local function refresh()
		chip.Text = options[get()]
	end
	chip.MouseButton1Click:Connect(function()
		set((get() % #options) + 1)
		refresh()
	end)
	table.insert(refreshers, refresh)
	refresh()
end

local function addDropdown(parent, text, options, get, set)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 30)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, text, 13, false, "Text")
	label.Size = UDim2.new(1, -140, 1, 0)

	local chip = Instance.new("TextButton")
	chip.Size = UDim2.fromOffset(130, 26)
	chip.Position = UDim2.new(1, -130, 0.5, -13)
	chip.AutoButtonColor = false
	chip.BorderSizePixel = 0
	chip.Font = Enum.Font.Gotham
	chip.TextSize = 12
	chip.TextXAlignment = Enum.TextXAlignment.Center
	chip.Parent = row
	bindTheme(chip, "BackgroundColor3", "Element")
	bindTheme(chip, "TextColor3", "Text")
	addCorner(chip, 6)

	local popup = Instance.new("Frame")
	popup.Name = "TargetPartDropdown"
	popup.Size = UDim2.fromOffset(280, 292)
	popup.Visible = false
	popup.Active = true -- Eat pointer input so controls behind the open dropdown cannot be clicked.
	popup.BorderSizePixel = 0
	popup.ZIndex = 60
	popup.Parent = gui
	bindTheme(popup, "BackgroundColor3", "Panel")
	addCorner(popup, 7)
	local stroke = Instance.new("UIStroke")
	stroke.Thickness = 1
	stroke.Parent = popup
	bindTheme(stroke, "Color", "Off")

	local scroll = Instance.new("ScrollingFrame")
	scroll.Size = UDim2.new(1, -8, 1, -8)
	scroll.Position = UDim2.fromOffset(4, 4)
	scroll.BackgroundTransparency = 1
	scroll.BorderSizePixel = 0
	scroll.ScrollBarThickness = 3
	scroll.CanvasSize = UDim2.new(0, 0, 0, #options * 27)
	scroll.ZIndex = 61
	scroll.Parent = popup
	local layout = Instance.new("UIListLayout")
	layout.Padding = UDim.new(0, 2)
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Parent = scroll

	local function refresh()
		chip.Text = options[get()] or options[1]
	end

	for index, optionName in ipairs(options) do
		local option = Instance.new("TextButton")
		option.Size = UDim2.new(1, -2, 0, 25)
		option.LayoutOrder = index
		option.AutoButtonColor = false
		option.BorderSizePixel = 0
		option.Font = Enum.Font.Gotham
		option.TextSize = 12
		option.TextXAlignment = Enum.TextXAlignment.Left
		option.Text = "  " .. optionName
		option.ZIndex = 62
		option.Parent = scroll
		bindTheme(option, "BackgroundColor3", "Panel")
		bindTheme(option, "TextColor3", "Text")
		addCorner(option, 5)
		option.MouseButton1Click:Connect(function()
			set(index)
			popup.Visible = false
			refresh()
		end)
	end

	chip.MouseButton1Click:Connect(function()
		for _, child in ipairs(gui:GetChildren()) do
			if child.Name == "TargetPartDropdown" and child ~= popup then
				child.Visible = false
			end
		end
		local x = chip.AbsolutePosition.X - gui.AbsolutePosition.X
		local y = chip.AbsolutePosition.Y - gui.AbsolutePosition.Y + chip.AbsoluteSize.Y + 4
		if y + popup.AbsoluteSize.Y > gui.AbsoluteSize.Y then
			y = chip.AbsolutePosition.Y - gui.AbsolutePosition.Y - popup.AbsoluteSize.Y - 4
		end
		popup.Position = UDim2.fromOffset(
			math.clamp(x + chip.AbsoluteSize.X - popup.AbsoluteSize.X, 8, math.max(8, gui.AbsoluteSize.X - popup.AbsoluteSize.X - 8)),
			math.clamp(y, 8, math.max(8, gui.AbsoluteSize.Y - popup.AbsoluteSize.Y - 8))
		)
		popup.Visible = not popup.Visible
	end)

	table.insert(refreshers, refresh)
	refresh()
end

-- Keybind row: key chip plus a Hold / Toggle / Always On selector.
local function addKeybind(parent, text, bind)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 62)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, text, 13, false, "Text")
	label.Size = UDim2.new(1, -130, 0, 24)

	local chip = Instance.new("TextButton")
	chip.Size = UDim2.fromOffset(120, 24)
	chip.Position = UDim2.new(1, -120, 0, 0)
	chip.AutoButtonColor = false
	chip.BorderSizePixel = 0
	chip.Font = Enum.Font.GothamBold
	chip.TextSize = 12
	chip.Parent = row
	bindTheme(chip, "BackgroundColor3", "Element")
	bindTheme(chip, "TextColor3", "Text")
	addCorner(chip, 6)

	local segment = Instance.new("Frame")
	segment.Size = UDim2.new(1, 0, 0, 26)
	segment.Position = UDim2.new(0, 0, 0, 30)
	segment.BorderSizePixel = 0
	segment.Parent = row
	bindTheme(segment, "BackgroundColor3", "Element")
	addCorner(segment, 6)
	addPadding(segment, 2, 2, 2, 2)
	local segmentLayout = Instance.new("UIListLayout")
	segmentLayout.FillDirection = Enum.FillDirection.Horizontal
	segmentLayout.SortOrder = Enum.SortOrder.LayoutOrder
	segmentLayout.Padding = UDim.new(0, 2)
	segmentLayout.Parent = segment

	local modeButtons = {}
	for index, modeName in ipairs(MODES) do
		local button = Instance.new("TextButton")
		button.Size = UDim2.new(1 / #MODES, -2, 1, 0)
		button.LayoutOrder = index
		button.AutoButtonColor = false
		button.BorderSizePixel = 0
		button.Font = Enum.Font.GothamBold
		button.TextSize = 12
		button.Text = modeName
		button.Parent = segment
		addCorner(button, 5)
		button.MouseButton1Click:Connect(function()
			bind.mode = modeName
			resetBind(bind)
			refreshAll()
		end)
		modeButtons[modeName] = button
	end

	chip.MouseButton1Click:Connect(function()
		capturingBind = bind
		resetBind(bind)
		refreshAll()
	end)

	local function refresh()
		chip.Text = (capturingBind == bind) and "press a key..." or bind.key.Name
		for modeName, button in pairs(modeButtons) do
			local selected = bind.mode == modeName
			button.BackgroundColor3 = selected and theme.Accent or theme.Element
			button.TextColor3 = selected and Color3.new(1, 1, 1) or theme.SubText
		end
	end
	table.insert(refreshers, refresh)
	refresh()
end

local function addNote(parent, text, height)
	local note = makeLabel(parent, text, 12, false, "SubText")
	note.Size = UDim2.new(1, 0, 0, height or 30)
	note.LayoutOrder = nextOrder(parent)
	return note
end

local function addDynamicDropdown(parent, labelText, optionsGetter, get, set)
	local row = Instance.new("Frame")
	row.Size = UDim2.new(1, 0, 0, 30)
	row.BackgroundTransparency = 1
	row.LayoutOrder = nextOrder(parent)
	row.Parent = parent

	local label = makeLabel(row, labelText, 13, false, "Text")
	label.Size = UDim2.new(1, -130, 1, 0)

	local chip = Instance.new("TextButton")
	chip.Size = UDim2.fromOffset(120, 24)
	chip.Position = UDim2.new(1, -120, 0.5, -12)
	chip.AutoButtonColor = false
	chip.BorderSizePixel = 0
	chip.Font = Enum.Font.Gotham
	chip.TextSize = 12
	chip.TextXAlignment = Enum.TextXAlignment.Left
	chip.TextTruncate = Enum.TextTruncate.AtEnd
	chip.Parent = row
	bindTheme(chip, "BackgroundColor3", "Element")
	bindTheme(chip, "TextColor3", "Text")
	addCorner(chip, 7)

	local popup = Instance.new("Frame")
	popup.Name = "TargetPartDropdown"
	popup.Size = UDim2.fromOffset(280, 292)
	popup.Visible = false
	popup.Active = true -- Eat pointer input so controls behind the open dropdown cannot be clicked.
	popup.BorderSizePixel = 0
	popup.ZIndex = 60
	popup.Parent = gui
	bindTheme(popup, "BackgroundColor3", "Panel")
	addCorner(popup, 9)
	local stroke = Instance.new("UIStroke")
	stroke.Thickness = 1
	stroke.Parent = popup
	bindTheme(stroke, "Color", "Off")

	local search = Instance.new("TextBox")
	search.Size = UDim2.new(1, -16, 0, 32)
	search.Position = UDim2.fromOffset(8, 8)
	search.BorderSizePixel = 0
	search.ClearTextOnFocus = false
	search.PlaceholderText = "Search " .. string.lower(labelText) .. "..."
	search.Text = ""
	search.Font = Enum.Font.Gotham
	search.TextSize = 12
	search.TextXAlignment = Enum.TextXAlignment.Left
	search.ZIndex = 62
	search.Parent = popup
	bindTheme(search, "BackgroundColor3", "Element")
	bindTheme(search, "TextColor3", "Text")
	addCorner(search, 6)

	local scroll = Instance.new("ScrollingFrame")
	scroll.Size = UDim2.new(1, -16, 0, 34)
	scroll.Position = UDim2.fromOffset(8, 42)
	scroll.BackgroundTransparency = 1
	scroll.BorderSizePixel = 0
	scroll.ScrollBarThickness = 3
	scroll.CanvasSize = UDim2.new()
	scroll.ZIndex = 61
	scroll.Parent = popup
	local layout = Instance.new("UIListLayout")
	layout.Padding = UDim.new(0, 3)
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Parent = scroll

	local function refresh()
		local selected = get()
		chip.Text = "  " .. (selected ~= nil and tostring(selected) ~= "" and tostring(selected) or "Select...")
	end

	local function rebuildOptions()
		for _, child in ipairs(scroll:GetChildren()) do
			if child:IsA("TextButton") or child:IsA("TextLabel") then child:Destroy() end
		end
		local options = optionsGetter() or {}
		local filter = string.lower(search.Text or "")
		local count = 0
		for _, optionName in ipairs(options) do
			local optionText = tostring(optionName)
			if filter == "" or string.find(string.lower(optionText), filter, 1, true) then
				count = count + 1
				local selected = optionName == get()
				local option = Instance.new("TextButton")
				option.Size = UDim2.new(1, -2, 0, 30)
				option.LayoutOrder = count
				option.AutoButtonColor = true
				option.BorderSizePixel = 0
				option.Font = selected and Enum.Font.GothamBold or Enum.Font.Gotham
				option.TextSize = 12
				option.TextXAlignment = Enum.TextXAlignment.Left
				option.TextTruncate = Enum.TextTruncate.AtEnd
				option.Text = "  " .. optionText
				option.ZIndex = 62
				option.Parent = scroll
				bindTheme(option, "BackgroundColor3", selected and "Accent" or "Element")
				bindTheme(option, "TextColor3", "Text")
				addCorner(option, 6)
				option.MouseButton1Click:Connect(function()
					set(optionName)
					popup.Visible = false
					search.Text = ""
					refresh()
				end)
			end
		end
		if count == 0 then
			local empty = Instance.new("TextLabel")
			empty.Size = UDim2.new(1, -2, 0, 34)
			empty.BackgroundTransparency = 1
			empty.Font = Enum.Font.Gotham
			empty.TextSize = 12
			empty.Text = #options == 0 and "No options available" or "No matches"
			empty.ZIndex = 62
			empty.Parent = scroll
			bindTheme(empty, "TextColor3", "SubText")
		end
		local rowsHeight = count > 0 and (count * 30 + math.max(0, count - 1) * 3) or 34
		local visibleRowsHeight = math.min(rowsHeight, 242)
		scroll.CanvasSize = UDim2.new(0, 0, 0, rowsHeight)
		scroll.Size = UDim2.new(1, -16, 0, visibleRowsHeight)
		popup.Size = UDim2.fromOffset(280, 50 + visibleRowsHeight)
	end

	search:GetPropertyChangedSignal("Text"):Connect(rebuildOptions)
	chip.MouseButton1Click:Connect(function()
		for _, child in ipairs(gui:GetChildren()) do
			if child.Name == "TargetPartDropdown" and child ~= popup then child.Visible = false end
		end
		if not popup.Visible then
			search.Text = ""
			rebuildOptions()
		end
		local x = chip.AbsolutePosition.X - gui.AbsolutePosition.X
		local y = chip.AbsolutePosition.Y - gui.AbsolutePosition.Y + chip.AbsoluteSize.Y + 4
		if y + popup.AbsoluteSize.Y > gui.AbsoluteSize.Y then
			y = chip.AbsolutePosition.Y - gui.AbsolutePosition.Y - popup.AbsoluteSize.Y - 4
		end
		popup.Position = UDim2.fromOffset(
			math.clamp(x + chip.AbsoluteSize.X - popup.AbsoluteSize.X, 8, math.max(8, gui.AbsoluteSize.X - popup.AbsoluteSize.X - 8)),
			math.clamp(y, 8, math.max(8, gui.AbsoluteSize.Y - popup.AbsoluteSize.Y - 8))
		)
		popup.Visible = not popup.Visible
		if popup.Visible then search:CaptureFocus() end
	end)

	table.insert(refreshers, function()
		refresh()
		if popup.Visible then rebuildOptions() end
	end)
	refresh()
	return row
end

local function addButton(parent, text, danger, callback)
	local button = Instance.new("TextButton")
	button.Size = UDim2.new(1, 0, 0, 28)
	button.LayoutOrder = nextOrder(parent)
	button.AutoButtonColor = true
	button.BorderSizePixel = 0
	button.Font = Enum.Font.GothamBold
	button.TextSize = 13
	button.Text = text
	button.TextColor3 = Color3.new(1, 1, 1)
	button.Parent = parent
	if danger then
		button.BackgroundColor3 = Color3.fromRGB(190, 62, 62)
	else
		bindTheme(button, "BackgroundColor3", "Accent")
	end
	addCorner(button, 6)
	button.MouseButton1Click:Connect(callback)
	return button
end


-- Client-side weapon cosmetics. The source project uses native memory writes;
-- this Lua adaptation swaps the same live client templates and definition entries.
local weaponChanger = {
	weapons = {}, skins = {}, skinsByWeapon = {}, skinByName = {}, wraps = {},
	selectedWeapon = "", selectedSkin = "", selectedWrapFrom = "", selectedWrapTo = "",
	selectedSkins = {}, skinApplied = {}, wrapApplied = {},
	skinStatus = "Waiting for weapon assets", wrapStatus = "Waiting for wrap data",
	viewmodels = nil, weaponModels = nil, cosmetics = nil, inventory = nil,
	nativeCosmeticLibrary = nil, nativeEnumLibrary = nil,
}

local weaponSkinOwners = {
	["10B Visits"] = "Assault Rifle",
	["AK-47"] = "Assault Rifle",
	["AKEY-47"] = "Assault Rifle",
	["Aces"] = "Daggers",
	["Advanced Satchel"] = "Satchel",
	["Air Horn"] = "War Horn",
	["Anchor"] = "Scythe",
	["Apex Pistols"] = "Energy Pistols",
	["Apex Rifle"] = "Energy Rifle",
	["Aqua Burst"] = "Burst Rifle",
	["Arcade Claw"] = "Grappler",
	["Arcane Warper"] = "Warper",
	["Arch Crossbow"] = "Crossbow",
	["Arch Katana"] = "Katana",
	["Arch Molotov"] = "Molotov",
	["Arch Uzi"] = "Uzi",
	["Augmented Rifle"] = "Assault Rifle",
	["Bag o' Money"] = "Satchel",
	["Balance"] = "Smoke Grenade",
	["Balisong"] = "Knife",
	["Balloon Axe"] = "Battle Axe",
	["Balloon Bow"] = "Bow",
	["Balloon Launcher"] = "Grenade Launcher",
	["Balloon Shorty"] = "Shorty",
	["Balloon Shotgun"] = "Shotgun",
	["Ban Axe"] = "Battle Axe",
	["Ban Hammer"] = "Maul",
	["Banana Flare"] = "Flare Gun",
	["Bat Bow"] = "Bow",
	["Bat Daggers"] = "Daggers",
	["Bat Scythe"] = "Scythe",
	["Beach Ball"] = "Smoke Grenade",
	["Beloved Bow"] = "Bow",
	["Birthday Candle"] = "Knife",
	["Blaster"] = "Handgun",
	["Blobsaw"] = "Chainsaw",
	["Boba Gun"] = "Paintball Gun",
	["Boneblade"] = "Gunblade",
	["Boneclaw Horn"] = "War Horn",
	["Boneclaw Revolver"] = "Revolver",
	["Boneclaw Rifle"] = "Assault Rifle",
	["Boneclaw Spray"] = "Spray",
	["Boneshot"] = "Slingshot",
	["Bounce House"] = "Jump Pad",
	["Box of Chocolates"] = "Medkit",
	["Boxing Gloves"] = "Fists",
	["Brain Gun"] = "Paintball Gun",
	["Brass Knuckles"] = "Fists",
	["Briefcase"] = "Medkit",
	["Broken Hearts"] = "Daggers",
	["Broken Surfboard"] = "Riot Shield",
	["Broomstick"] = "Shotgun",
	["Bubble Distortion"] = "Distortion",
	["Bubble Ray"] = "Freeze Ray",
	["Bubble Shorty"] = "Shorty",
	["Bubbler"] = "Warper",
	["Bubblethrower"] = "Flamethrower",
	["Bucket of Candy"] = "Medkit",
	["Bug Net"] = "Scythe",
	["Bullpup Burst"] = "Burst Rifle",
	["Buzzsaw"] = "Chainsaw",
	["Cactus Shotgun"] = "Shotgun",
	["Caladbolg"] = "Knife",
	["Camera"] = "Flashbang",
	["Campfire Crossbow"] = "Crossbow",
	["Campfire Sniper"] = "Sniper",
	["Campfire Spray"] = "Spray",
	["Candy Cane"] = "Knife",
	["Cannon Shorty"] = "Shorty",
	["Cerulean Axe"] = "Battle Axe",
	["Chancla"] = "Knife",
	["Chark Kebab"] = "Spear",
	["Clown Hammer"] = "Maul",
	["Coconut Launcher"] = "Grenade Launcher",
	["Coffee"] = "Molotov",
	["Compound Bow"] = "Bow",
	["Cookies"] = "Daggers",
	["Cooler"] = "Freeze Ray",
	["Crab Claws"] = "Fists",
	["Crossbone"] = "Crossbow",
	["Crude Gunblade"] = "Gunblade",
	["Cruise Revolver"] = "Revolver",
	["Cryo Scythe"] = "Scythe",
	["Crystal Daggers"] = "Daggers",
	["Crystal Katana"] = "Katana",
	["Crystal Scythe"] = "Scythe",
	["Cuddle Bomb"] = "Grenade",
	["Cupcake Launcher"] = "RPG",
	["Cutlass"] = "Katana",
	["Cyber Distortion"] = "Distortion",
	["Cyber Warpstone"] = "Warpstone",
	["DIY Tripmine"] = "Subspace Tripmine",
	["Demon Shorty"] = "Shorty",
	["Demon Uzi"] = "Uzi",
	["Desert Eagle"] = "Revolver",
	["Dev-in-the-Box"] = "Subspace Tripmine",
	["Disco Ball"] = "Flashbang",
	["Don't Press"] = "Subspace Tripmine",
	["Door"] = "Riot Shield",
	["Dream Bow"] = "Bow",
	["Drum Gun"] = "Assault Rifle",
	["Ducky Uzi"] = "Uzi",
	["Dynamite"] = "Grenade",
	["Dynamite Gun"] = "Flare Gun",
	["Electro Rifle"] = "Burst Rifle",
	["Electro Uzi"] = "Uzi",
	["Electropunk Distortion"] = "Distortion",
	["Electropunk Warper"] = "Warper",
	["Electropunk Warpstone"] = "Warpstone",
	["Elf's Gunblade"] = "Gunblade",
	["Emoji Cloud"] = "Smoke Grenade",
	["Energy Shield"] = "Riot Shield",
	["Enerkey Pistols"] = "Energy Pistols",
	["Enerkey Rifle"] = "Energy Rifle",
	["Event Horizon"] = "Sniper",
	["Evil Trident"] = "Katana",
	["Excalibur"] = "Maul",
	["Exogourd"] = "Exogun",
	["Experiment D15"] = "Distortion",
	["Experiment W4"] = "Warper",
	["Extinguisher"] = "Flamethrower",
	["Eyeball"] = "Smoke Grenade",
	["Eyething Sniper"] = "Sniper",
	["Festive Buzzsaw"] = "Chainsaw",
	["Festive Fists"] = "Fists",
	["Fighter Jet"] = "Minigun",
	["Firework Gun"] = "Flare Gun",
	["Firework Launcher"] = "RPG",
	["Fishing Rod"] = "Grappler",
	["Fist"] = "Fists",
	["Fists of Hurt"] = "Fists",
	["Fizz Bomb"] = "Grenade",
	["Fork"] = "Spear",
	["Frost Warper"] = "Warper",
	["Frostbite Bow"] = "Bow",
	["Frostbite Crossbow"] = "Crossbow",
	["Frozen Grenade"] = "Grenade",
	["Garden Shovel"] = "Trowel",
	["Gearnade Launcher"] = "Grenade Launcher",
	["Genie Lamp"] = "Grappler",
	["Giant Pencil"] = "Spear",
	["Giant Popsicle"] = "Maul",
	["Gingerbread Augmented Rifle"] = "Assault Rifle",
	["Gingerbread Handgun"] = "Handgun",
	["Gingerbread Sniper"] = "Sniper",
	["Glitter Warper"] = "Warper",
	["Glitterthrower"] = "Flamethrower",
	["Glorious Assault Rifle"] = "Assault Rifle",
	["Glorious Battle Axe"] = "Battle Axe",
	["Glorious Bow"] = "Bow",
	["Glorious Burst Rifle"] = "Burst Rifle",
	["Glorious Chainsaw"] = "Chainsaw",
	["Glorious Crossbow"] = "Crossbow",
	["Glorious Daggers"] = "Daggers",
	["Glorious Distortion"] = "Distortion",
	["Glorious Energy Pistols"] = "Energy Pistols",
	["Glorious Energy Rifle"] = "Energy Rifle",
	["Glorious Exogun"] = "Exogun",
	["Glorious Fists"] = "Fists",
	["Glorious Flamethrower"] = "Flamethrower",
	["Glorious Flare Gun"] = "Flare Gun",
	["Glorious Flashbang"] = "Flashbang",
	["Glorious Freeze Ray"] = "Freeze Ray",
	["Glorious Grappler"] = "Grappler",
	["Glorious Grenade"] = "Grenade",
	["Glorious Grenade Launcher"] = "Grenade Launcher",
	["Glorious Gunblade"] = "Gunblade",
	["Glorious Handgun"] = "Handgun",
	["Glorious Jump Pad"] = "Jump Pad",
	["Glorious Katana"] = "Katana",
	["Glorious Knife"] = "Knife",
	["Glorious Maul"] = "Maul",
	["Glorious Medkit"] = "Medkit",
	["Glorious Minigun"] = "Minigun",
	["Glorious Molotov"] = "Molotov",
	["Glorious Paintball Gun"] = "Paintball Gun",
	["Glorious Permafrost"] = "Permafrost",
	["Glorious RPG"] = "RPG",
	["Glorious Revolver"] = "Revolver",
	["Glorious Riot Shield"] = "Riot Shield",
	["Glorious Satchel"] = "Satchel",
	["Glorious Scythe"] = "Scythe",
	["Glorious Shorty"] = "Shorty",
	["Glorious Shotgun"] = "Shotgun",
	["Glorious Slingshot"] = "Slingshot",
	["Glorious Smoke Grenade"] = "Smoke Grenade",
	["Glorious Sniper"] = "Sniper",
	["Glorious Spear"] = "Spear",
	["Glorious Spray"] = "Spray",
	["Glorious Subspace Tripmine"] = "Subspace Tripmine",
	["Glorious Trowel"] = "Trowel",
	["Glorious Uzi"] = "Uzi",
	["Glorious War Horn"] = "War Horn",
	["Glorious Warper"] = "Warper",
	["Glorious Warpstone"] = "Warpstone",
	["Glorious Wildcat"] = "Wildcat",
	["Goalpost"] = "Slingshot",
	["Gum Ray"] = "Freeze Ray",
	["Gumball Handgun"] = "Handgun",
	["Gunsaw"] = "Gunblade",
	["Hacker Pistols"] = "Energy Pistols",
	["Hacker Rifle"] = "Energy Rifle",
	["Hand Gun"] = "Handgun",
	["Handsaws"] = "Chainsaw",
	["Harp"] = "Slingshot",
	["Harpoon Crossbow"] = "Crossbow",
	["Hazard Sign"] = "Subspace Tripmine",
	["Hot Coals"] = "Molotov",
	["Hotel Bell"] = "Warper",
	["Hourglass"] = "Smoke Grenade",
	["Hydro Pistols"] = "Energy Pistols",
	["Hydro Rifle"] = "Energy Rifle",
	["Hyper Gunblade"] = "Gunblade",
	["Hyper Shotgun"] = "Shotgun",
	["Hyper Sniper"] = "Sniper",
	["Hyperlaser Guns"] = "Energy Pistols",
	["Ice Cream"] = "Medkit",
	["Ice Maul"] = "Maul",
	["Ice Permafrost"] = "Permafrost",
	["Jack O'Thrower"] = "Flamethrower",
	["Jingle Grenade"] = "Grenade",
	["Jolly Man"] = "Jump Pad",
	["Karambit"] = "Knife",
	["Ketchup Gun"] = "Paintball Gun",
	["Key Bow"] = "Bow",
	["Key Spray"] = "Spray",
	["Keyblade"] = "Gunblade",
	["Keylisong"] = "Knife",
	["Keynade"] = "Grenade",
	["Keynais"] = "Daggers",
	["Keyper"] = "Sniper",
	["Keyrambit"] = "Knife",
	["Keyshot"] = "Slingshot",
	["Keyst Rifle"] = "Burst Rifle",
	["Keytana"] = "Katana",
	["Keythe"] = "Scythe",
	["Keythrower"] = "Flamethrower",
	["Keyttle Axe"] = "Battle Axe",
	["Keyvolver"] = "Revolver",
	["Keyzi"] = "Uzi",
	["Kraken Sniper"] = "Sniper",
	["Lamethrower"] = "Flamethrower",
	["Laptop"] = "Medkit",
	["Lasergun 3000"] = "Minigun",
	["Lasso"] = "Grappler",
	["Lava Lamp"] = "Molotov",
	["Lemonade Gun"] = "Paintball Gun",
	["Lifeguard Grappler"] = "Grappler",
	["Lifeguard Satchel"] = "Satchel",
	["Lifeguard Whistle"] = "War Horn",
	["Light Fifty"] = "Sniper",
	["Lightbulb"] = "Flashbang",
	["Lightning Bolt"] = "Katana",
	["Linked Sword"] = "Katana",
	["Lovely Shorty"] = "Shorty",
	["Lovely Spray"] = "Spray",
	["Lucky Horseshoe"] = "Slingshot",
	["Machete"] = "Knife",
	["Magma Distortion"] = "Distortion",
	["Mammoth Horn"] = "War Horn",
	["Masterpiece"] = "Riot Shield",
	["Medkitty"] = "Medkit",
	["Mega Drill"] = "Chainsaw",
	["Megaphone"] = "War Horn",
	["Midnight Festive Exogun"] = "Exogun",
	["Milk & Cookies"] = "Medkit",
	["Mimic Axe"] = "Battle Axe",
	["Money Gun"] = "Uzi",
	["Nail Gun"] = "Spray",
	["New Year Energy Pistols"] = "Energy Pistols",
	["New Year Energy Rifle"] = "Energy Rifle",
	["New Year Katana"] = "Katana",
	["Nordic Axe"] = "Battle Axe",
	["Not So Shorty"] = "Shorty",
	["Notebook Satchel"] = "Satchel",
	["Nuke Launcher"] = "RPG",
	["Paintballoon Gun"] = "Paintball Gun",
	["Paintbrush"] = "Trowel",
	["Palm Bow"] = "Bow",
	["Palm Scythe"] = "Scythe",
	["Palmshot"] = "Slingshot",
	["Paper Planes"] = "Daggers",
	["Pearl Exogun"] = "Exogun",
	["Pearl Rifle"] = "Assault Rifle",
	["Pencil"] = "Knife",
	["Pencil Launcher"] = "RPG",
	["Peppergun"] = "Revolver",
	["Peppermint Sheriff"] = "Revolver",
	["Permafrost.rbxm"] = "Permafrost",
	["Permasand"] = "Permafrost",
	["Phoenix Rifle"] = "Assault Rifle",
	["Pine Burst"] = "Burst Rifle",
	["Pine Spray"] = "Spray",
	["Pine Uzi"] = "Uzi",
	["Pirate Hook"] = "Fists",
	["Pixel Burst"] = "Burst Rifle",
	["Pixel Crossbow"] = "Crossbow",
	["Pixel Flamethrower"] = "Flamethrower",
	["Pixel Flashbang"] = "Flashbang",
	["Pixel Handgun"] = "Handgun",
	["Pixel Katana"] = "Katana",
	["Pixel Minigun"] = "Minigun",
	["Pixel Sniper"] = "Sniper",
	["Pizza Box"] = "Satchel",
	["Plasma Distortion"] = "Distortion",
	["Plasma Wildcat"] = "Wildcat",
	["Plastic Flamingo"] = "Scythe",
	["Plastic Shovel"] = "Trowel",
	["Plunger"] = "Spear",
	["Pocket Volcano"] = "Flare Gun",
	["Pot o' Keys"] = "Subspace Tripmine",
	["Potion Satchel"] = "Satchel",
	["Pumpkin Carver"] = "Trowel",
	["Pumpkin Claws"] = "Fists",
	["Pumpkin Handgun"] = "Handgun",
	["Pumpkin Launcher"] = "RPG",
	["Pumpkin Minigun"] = "Minigun",
	["RPKEY"] = "RPG",
	["Rainbowthrower"] = "Flamethrower",
	["Raven Bow"] = "Bow",
	["Ray Gun"] = "Exogun",
	["Reindeer Slingshot"] = "Slingshot",
	["Repulsor"] = "Exogun",
	["Riptide Katana"] = "Katana",
	["Rocket Launcher"] = "RPG",
	["Saber"] = "Katana",
	["Sakura Scythe"] = "Scythe",
	["Sand Bullpup Burst"] = "Burst Rifle",
	["Sandgun"] = "Handgun",
	["Sandwich"] = "Medkit",
	["Scooper"] = "Trowel",
	["Scythe of Death"] = "Scythe",
	["Shady Chicken Sandwich"] = "Jump Pad",
	["Shark Minigun"] = "Minigun",
	["Shark Shotgun"] = "Shotgun",
	["Shark Tooth"] = "Knife",
	["Sharkbite"] = "Gunblade",
	["Sharksaw"] = "Chainsaw",
	["Sheriff"] = "Revolver",
	["Shining Star"] = "Flashbang",
	["Ship In A Bottle"] = "Molotov",
	["Shotkey"] = "Shotgun",
	["Shurikens"] = "Daggers",
	["Singularity"] = "Exogun",
	["Skull Launcher"] = "Grenade Launcher",
	["Skullbang"] = "Flashbang",
	["Sled"] = "Riot Shield",
	["Sleigh Maul"] = "Maul",
	["Sleighstortion"] = "Distortion",
	["Slime Gun"] = "Paintball Gun",
	["Snow Shovel"] = "Trowel",
	["Snowball Gun"] = "Paintball Gun",
	["Snowball Launcher"] = "Grenade Launcher",
	["Snowblower"] = "Flamethrower",
	["Snowglobe"] = "Smoke Grenade",
	["Snowman Permafrost"] = "Permafrost",
	["Sol"] = "Flashbang",
	["Sol Pistols"] = "Energy Pistols",
	["Sol Rifle"] = "Energy Rifle",
	["Soul Grenade"] = "Grenade",
	["Soul Pistols"] = "Energy Pistols",
	["Soul Rifle"] = "Energy Rifle",
	["Spaceship Launcher"] = "RPG",
	["Spectral Burst"] = "Burst Rifle",
	["Spider Ray"] = "Freeze Ray",
	["Spider Web"] = "Jump Pad",
	["Spray Bottle"] = "Spray",
	["Spring"] = "Subspace Tripmine",
	["Spy Gloves"] = "Fists",
	["Squid Launcher"] = "RPG",
	["Starfish"] = "Daggers",
	["Starforge Maul"] = "Maul",
	["Starforge Permafrost"] = "Permafrost",
	["Stealth Handgun"] = "Handgun",
	["Stellar Katana"] = "Katana",
	["Stick"] = "Slingshot",
	["Street Sign"] = "Battle Axe",
	["Studio Light"] = "Spear",
	["Sundae Launcher"] = "RPG",
	["Suspicious Gift"] = "Satchel",
	["Swashbuckler"] = "Grenade Launcher",
	["Swordfish"] = "Katana",
	["Teleport Disc"] = "Warpstone",
	["Temporal Permafrost"] = "Permafrost",
	["Temporal Ray"] = "Freeze Ray",
	["The Shred"] = "Battle Axe",
	["Thunderpike"] = "Spear",
	["Tiki Axe"] = "Battle Axe",
	["Toaster"] = "Daggers",
	["Tombstone Shield"] = "Riot Shield",
	["Too Shorty"] = "Shorty",
	["Torch"] = "Molotov",
	["Towerstone Handgun"] = "Handgun",
	["Trampoline"] = "Jump Pad",
	["Trick or Treat"] = "Subspace Tripmine",
	["Trophy Knife"] = "Knife",
	["Trumpet"] = "War Horn",
	["Unstable Warpstone"] = "Warpstone",
	["Uranium Launcher"] = "Grenade Launcher",
	["Vexed Candle"] = "Molotov",
	["Vexed Flare Gun"] = "Flare Gun",
	["Violin Crossbow"] = "Crossbow",
	["Void Pistols"] = "Energy Pistols",
	["Void Rifle"] = "Energy Rifle",
	["Warp Handgun"] = "Handgun",
	["Warp Juice"] = "Warpstone",
	["Warpbone"] = "Warpstone",
	["Warpeye"] = "Warpstone",
	["Warpstar"] = "Warpstone",
	["Water Balloon"] = "Grenade",
	["Water Uzi"] = "Uzi",
	["Whoopee Cushion"] = "Grenade",
	["Wondergun"] = "Exogun",
	["Wrapped Flare Gun"] = "Flare Gun",
	["Wrapped Freeze Ray"] = "Freeze Ray",
	["Wrapped Minigun"] = "Minigun",
	["Wrapped Shorty"] = "Shorty",
	["Wrapped Shotgun"] = "Shotgun",
	["Shadow Wildcat"] = "Wildcat",
	["Mimic Wildcat"] = "Wildcat",
	["Towerstone Wildcat"] = "Wildcat",
	["Towerstone Fists"] = "Fists",
	["Spider Crossbow"] = "Crossbow",
	["Cursed Daggers"] = "Daggers",
}

-- Reuse a short-lived GC snapshot across weapon swaps. Saved loadouts can
-- apply several skins in quick succession; calling getgc(true) for every skin
-- repeatedly allocates a very large array and can exhaust the executor's
-- available memory. The snapshot expires automatically so late-loaded
-- definitions are still discovered by the retry pass.
local weaponGCCache, weaponGCCacheAt
local function weaponGetGC(forceRefresh)
	if not forceRefresh and type(weaponGCCache) == "table"
		and weaponGCCacheAt and os.clock() - weaponGCCacheAt < 2 then
		return weaponGCCache
	end
	if type(getgc) ~= "function" then return nil end
	local ok, objects = pcall(getgc, true)
	if not ok or type(objects) ~= "table" then ok, objects = pcall(getgc) end
	if not ok or type(objects) ~= "table" then return nil end
	weaponGCCache, weaponGCCacheAt = objects, os.clock()
	task.delay(2, function()
		if weaponGCCache == objects then
			weaponGCCache, weaponGCCacheAt = nil, nil
		end
	end)
	return objects
end

local function weaponFindInventory(objects)
	objects = objects or weaponGetGC()
	if not objects then return nil end
	for _, object in ipairs(objects) do
		if type(object) == "table" then
			local inventory = rawget(object, "WeaponInventory")
			if type(inventory) == "table" then return inventory end
		end
	end
	return nil
end

local function weaponFindCosmeticsTable(objects)
	local function isWrapDefinition(name, definition)
		if type(name) ~= "string" or name == "" or string.lower(name) == "info" then return false end
		if type(definition) ~= "table" then return false end
		local groups = rawget(definition, "WrapGroups")
		if type(groups) ~= "table" then return false end
		-- Metadata records can carry a WrapGroups field in some client builds;
		-- only accept entries with at least one actual group.
		return next(groups) ~= nil
	end
	local function isWrapCatalog(candidate)
		if type(candidate) ~= "table" then return false end
		local count = 0
		for name, definition in pairs(candidate) do
			if isWrapDefinition(name, definition) then
				count += 1
				if count >= 2 then return true end
			end
		end
		return count == 1
	end
	local seen = {}
	local function visit(value, depth)
		local kind = type(value)
		if (kind ~= "table" and kind ~= "function") or seen[value] or depth > 10 then return nil end
		seen[value] = true
		if kind == "table" then
			local direct = rawget(value, "Cosmetics")
			if isWrapCatalog(direct) then return direct end
			if isWrapCatalog(value) then return value end
			for key, child in pairs(value) do
				if key == "Cosmetics" and isWrapCatalog(child) then return child end
				if type(child) == "table" or type(child) == "function" then
					local found = visit(child, depth + 1)
					if found then return found end
				end
			end
		else
			-- WrapController closes over the cosmetics definitions in some builds;
			-- those tables are not necessarily exported by ItemLibrary.
			local function inspectUpvalues(getter)
				if type(getter) ~= "function" then return nil end
				local ok, values = pcall(getter, value)
				if ok and type(values) == "table" then
					for _, child in pairs(values) do
						local found = visit(child, depth + 1)
						if found then return found end
					end
				end
				return nil
			end
			local found = inspectUpvalues(getupvalues)
			if found then return found end
			local dbg = debug
			if type(dbg) == "table" then
				found = inspectUpvalues(dbg.getupvalues)
				if found then return found end
				if type(dbg.getupvalue) == "function" then
					for index = 1, 128 do
						local ok, upvalueName, child = pcall(dbg.getupvalue, value, index)
						if not ok or upvalueName == nil then break end
						found = visit(child, depth + 1)
						if found then return found end
					end
				end
			end
		end
		return nil
	end

	-- The native source gets its wrap names from WrapNames.h and the live
	-- definitions from the controller's closure, not from ItemLibrary.Cosmetics.
	local replicated = game:GetService("ReplicatedStorage")
	local modules = replicated:FindFirstChild("Modules")
	local playerScripts = LocalPlayer and LocalPlayer:FindFirstChild("PlayerScripts")
	local playerModules = playerScripts and playerScripts:FindFirstChild("Modules")
	-- Depending on the client build, WrapController is either replicated with
	-- the shared modules or loaded from the local PlayerScripts module tree.
	local moduleRoots = { modules, replicated, playerModules, playerScripts }
	-- Prefer WrapController's live catalog over ItemLibrary's potentially
	-- stale copy. Both can expose a Cosmetics table, but only the controller's
	-- closure is guaranteed to be the table used by the active wrap renderer.
	for _, preferredName in ipairs({ "WrapController", "ItemLibrary" }) do
		for _, root in ipairs(moduleRoots) do
			if root then
				for _, instance in ipairs(root:GetDescendants()) do
					if instance:IsA("ModuleScript") and instance.Name == preferredName then
						local ok, exported = pcall(require, instance)
						if ok then
							if type(exported) == "table" then
								local direct = rawget(exported, "Cosmetics")
								if isWrapCatalog(direct) then return direct end
							end
							local catalog = visit(exported, 0)
							if catalog then return catalog end
						end
					end
				end
			end
		end
	end

	objects = objects or weaponGetGC()
	if objects then
		for _, object in ipairs(objects) do
			local catalog = visit(object, 0)
			if catalog then return catalog end
		end
	end
	return nil
end
local function weaponInventoryEntry(weaponName)
	local inventory = weaponFindInventory() or weaponChanger.inventory
	weaponChanger.inventory = inventory
	if type(inventory) ~= "table" then return nil end
	for _, entry in pairs(inventory) do
		if type(entry) == "table" and rawget(entry, "Name") == weaponName then return entry end
	end
	return nil
end

local function weaponInventoryCosmetic(weaponName, key)
	local entry = weaponInventoryEntry(weaponName)
	local value = entry and rawget(entry, key)
	if type(value) == "table" then return tostring(rawget(value, "Name") or "") end
	return ""
end

local function weaponSafeSwapTableValues(target, firstKey, secondKey)
	if type(target) ~= "table" then return false end
	local firstValue, secondValue = rawget(target, firstKey), rawget(target, secondKey)
	if firstValue == nil or secondValue == nil then return false end
	local wasReadonly = false
	if type(isreadonly) == "function" then pcall(function() wasReadonly = isreadonly(target) end) end
	if wasReadonly then
		if type(setreadonly) ~= "function" or not pcall(setreadonly, target, false) then return false end
	end
	local ok = pcall(function()
		rawset(target, firstKey, secondValue)
		rawset(target, secondKey, firstValue)
	end)
	if wasReadonly then pcall(setreadonly, target, true) end
	return ok, firstValue, secondValue
end

local weaponDefinitionScanBusy = false
local function weaponFindDefinitionSwaps(fromName, toName, wrapOnly)
	-- Saved loadouts can request several scans at once. Serialize them so
	-- multiple full-client traversals do not compete for the same frame time.
	while weaponDefinitionScanBusy and not unloadStarted do
		task.wait()
	end
	if unloadStarted then return {} end
	weaponDefinitionScanBusy = true

	local records = {}
	local objects = weaponGetGC()
	if objects then
		-- getgc returns a dense object list. Avoid a duplicate hash-set and
		-- yield periodically so a large client scan cannot freeze rendering.
		local scanOk = pcall(function()
			for index, object in ipairs(objects) do
				if type(object) == "table" then
					local fromValue, toValue = rawget(object, fromName), rawget(object, toName)
					local isPair = type(fromValue) == "table" and type(toValue) == "table"
					if isPair then
						if wrapOnly then
							isPair = type(rawget(fromValue, "WrapGroups")) == "table"
								and type(rawget(toValue, "WrapGroups")) == "table"
						else
							isPair = rawget(fromValue, "Image") ~= nil or rawget(toValue, "Image") ~= nil
						end
					end
					if isPair then
						local ok = weaponSafeSwapTableValues(object, fromName, toName)
						if ok then
							table.insert(records, { target = object, from = fromName, to = toName, originalFrom = fromValue, originalTo = toValue })
						end
					end
				end
				if index % 400 == 0 then task.wait() end
			end
		end)
		if not scanOk then records = {} end
	end

	weaponDefinitionScanBusy = false
	return records
end

local function weaponRestoreDefinitionSwaps(records)
	for index = #(records or {}), 1, -1 do
		local record = records[index]
		local target = record.target
		if type(target) == "table" and rawget(target, record.from) == record.originalTo
			and rawget(target, record.to) == record.originalFrom then
			local wasReadonly = false
			if type(isreadonly) == "function" then pcall(function() wasReadonly = isreadonly(target) end) end
			if not wasReadonly or (type(setreadonly) == "function" and pcall(setreadonly, target, false)) then
				pcall(function()
					rawset(target, record.from, record.originalFrom)
					rawset(target, record.to, record.originalTo)
				end)
				if wasReadonly then pcall(setreadonly, target, true) end
			end
		end
	end
end

local function weaponSwapModelContents(first, second)
	if not first or not second or first == second or not first.Parent or not second.Parent then return false end
	local firstChildren, secondChildren = first:GetChildren(), second:GetChildren()
	local firstPrimary, secondPrimary
	local firstScale, secondScale
	pcall(function() firstPrimary = first.PrimaryPart end)
	pcall(function() secondPrimary = second.PrimaryPart end)
	pcall(function() firstScale = first:GetScale() end)
	pcall(function() secondScale = second:GetScale() end)
	local ok = pcall(function()
		-- Complete each model swap without spreading it across multiple frames.
		-- This may produce a brief hitch, but minimizes how long the swap lasts.
		for _, child in ipairs(firstChildren) do
			child.Parent = second
		end
		for _, child in ipairs(secondChildren) do
			child.Parent = first
		end
		if first:IsA("Model") and second:IsA("Model") then
			if secondPrimary and secondPrimary:IsDescendantOf(first) then first.PrimaryPart = secondPrimary end
			if firstPrimary and firstPrimary:IsDescendantOf(second) then second.PrimaryPart = firstPrimary end
			if firstScale and secondScale then
				pcall(function() first:ScaleTo(secondScale); second:ScaleTo(firstScale) end)
			end
		end
	end)
	return ok
end

local function weaponFindCodeFolder(weaponName)
	local scripts = LocalPlayer:FindFirstChild("PlayerScripts")
	local modules = scripts and scripts:FindFirstChild("Modules")
	local viewmodels = modules and modules:FindFirstChild("ViewModels")
	if not viewmodels then return nil end
	return viewmodels:FindFirstChild("Base" .. weaponName) or viewmodels:FindFirstChild(weaponName)
end

local function weaponSwapCodeNames(weaponName, fromName, toName)
	local folder = weaponFindCodeFolder(weaponName)
	if not folder then return nil end
	local fromModule, toModule = folder:FindFirstChild(fromName), folder:FindFirstChild(toName)
	if not fromModule or not toModule or fromModule == toModule then return nil end
	local fromOriginal, toOriginal = fromModule.Name, toModule.Name
	local ok = pcall(function()
		fromModule.Name = "__SuiteCosmeticSwap"
		toModule.Name = fromOriginal
		fromModule.Name = toOriginal
	end)
	if not ok then
		pcall(function() fromModule.Name = fromOriginal; toModule.Name = toOriginal end)
		return nil
	end
	return { first = fromModule, second = toModule, firstName = fromOriginal, secondName = toOriginal }
end

local function weaponRestoreCodeNames(record)
	if not record then return end
	pcall(function()
		record.first.Name = "__SuiteCosmeticRestore"
		record.second.Name = record.secondName
		record.first.Name = record.firstName
	end)
end

local weaponNativeSkinCache = {}

local function weaponRestoreSkin(weaponName)
	local record = weaponChanger.skinApplied[weaponName]
	if not record then return false end
	if record.baseModel and record.skinModel then
		local swappedBack = weaponSwapModelContents(record.baseModel, record.skinModel)
		if swappedBack and record.skinOriginalParent then
			pcall(function() record.skinModel.Parent = record.skinOriginalParent end)
		end
	end
	weaponRestoreDefinitionSwaps(record.definitions)
	weaponRestoreCodeNames(record.codeNames)
	if weaponChanger.selectedSkins[weaponName] == record.skinName then
		weaponChanger.selectedSkins[weaponName] = nil
	end
	weaponNativeSkinCache[weaponName] = nil
	weaponChanger.skinApplied[weaponName] = nil
	return true
end
local function weaponRestoreAllSkins()
	local names = {}
	for name in pairs(weaponChanger.skinApplied) do names[#names + 1] = name end
	for _, name in ipairs(names) do weaponRestoreSkin(name) end
end

local function weaponFindSkinInfo(weaponName, skinName)
	-- Skin names are not globally unique in every asset bundle. Resolve the
	-- model against the selected weapon first instead of trusting the global
	-- name index, which can be overwritten by another weapon's same-named skin.
	for _, info in ipairs(weaponChanger.skins or {}) do
		if info.name == skinName and info.weapon == weaponName
			and info.model and info.model.Parent then
			return info
		end
	end
	local fallback = weaponChanger.skinByName[skinName]
	if fallback and fallback.weapon == weaponName then return fallback end
	return nil
end

local weaponNativeSkinHooksInstalled = false
local weaponNativeSkinConstructing = nil

local function weaponNativeSkinData(weaponName)
	local skinName = weaponChanger.selectedSkins[weaponName]
	if type(skinName) ~= "string" or skinName == "" then return nil end
	local cache = weaponNativeSkinCache[weaponName]
	if cache and cache.name == skinName then return cache.data end
	local library = weaponChanger.nativeCosmeticLibrary
	local cosmetics = type(library) == "table" and rawget(library, "Cosmetics") or nil
	local base = type(cosmetics) == "table" and rawget(cosmetics, skinName) or nil
	if type(base) ~= "table" or (base.Type and base.Type ~= "Skin") then return nil end
	local data = {}
	for key, value in pairs(base) do data[key] = value end
	data.Name = skinName
	data.Type = data.Type or "Skin"
	data.Seed = data.Seed or math.random(1, 1000000)
	local enumLibrary = weaponChanger.nativeEnumLibrary
	if type(enumLibrary) == "table" and type(enumLibrary.ToEnum) == "function" then
		local ok, enumId = pcall(enumLibrary.ToEnum, enumLibrary, skinName)
		if ok and enumId then
			data.Enum = enumId
			data.ObjectID = data.ObjectID or enumId
		end
	end
	weaponNativeSkinCache[weaponName] = { name = skinName, data = data }
	return data
end

local function weaponNativeWriteSkinData(target, weaponName, enumOwner)
	if type(target) ~= "table" then return false end
	local cosmetic = weaponNativeSkinData(weaponName)
	if not cosmetic then return false end
	local dataKey, skinKey, nameKey
	pcall(function()
		dataKey = enumOwner:ToEnum("Data")
		skinKey = enumOwner:ToEnum("Skin")
		nameKey = enumOwner:ToEnum("Name")
	end)
	local nested = dataKey and rawget(target, dataKey) or rawget(target, "Data")
	if type(nested) ~= "table" then
		nested = {}
		if dataKey then target[dataKey] = nested else target.Data = nested end
	end
	nested[skinKey or "Skin"] = cosmetic
	nested[nameKey or "Name"] = cosmetic.Name
	return true
end

local function weaponInstallNativeSkinHooks()
	if weaponNativeSkinHooksInstalled then return true end
	local replicated = game:GetService("ReplicatedStorage")
	local replicatedModules = replicated:FindFirstChild("Modules")
	local cosmeticModule = replicatedModules and replicatedModules:FindFirstChild("CosmeticLibrary")
	local enumModule = replicatedModules and replicatedModules:FindFirstChild("EnumLibrary")
	local classModule = replicatedModules and replicatedModules:FindFirstChild("ReplicatedClass")
	local okCos, cosmeticLibrary = pcall(function() return require(cosmeticModule) end)
	if okCos and type(cosmeticLibrary) == "table" then weaponChanger.nativeCosmeticLibrary = cosmeticLibrary end
	local okEnum, enumLibrary = pcall(function() return require(enumModule) end)
	if okEnum and type(enumLibrary) == "table" then
		weaponChanger.nativeEnumLibrary = enumLibrary
		pcall(function() enumLibrary:WaitForEnumBuilder() end)
	end
	local okClass, replicatedClass = pcall(function() return require(classModule) end)
	if not okClass or type(replicatedClass) ~= "table" then return false end

	local scripts = LocalPlayer:FindFirstChild("PlayerScripts")
	local modules = scripts and scripts:FindFirstChild("Modules")
	local classes = modules and modules:FindFirstChild("ClientReplicatedClasses")
	local fighter = classes and classes:FindFirstChild("ClientFighter")
	local clientItemModule = fighter and fighter:FindFirstChild("ClientItem")
	if not clientItemModule then return false end
	local okItem, clientItem = pcall(require, clientItemModule)
	if not okItem or type(clientItem) ~= "table" then return false end
	local installed = false

	if type(clientItem._CreateViewModel) == "function" and not clientItem.__suiteNativeSkinHook then
		local originalCreate = clientItem._CreateViewModel
		clientItem._CreateViewModel = function(self, viewmodelRef, ...)
			local weaponName = self and self.Name
			local owner = self and self.ClientFighter and self.ClientFighter.Player
			weaponNativeSkinConstructing = owner == LocalPlayer and weaponName or nil
			if owner == LocalPlayer and weaponName then
				pcall(weaponNativeWriteSkinData, viewmodelRef, weaponName, self)
			end
			local ok, result = pcall(originalCreate, self, viewmodelRef, ...)
			weaponNativeSkinConstructing = nil
			if not ok then error(result, 0) end
			return result
		end
		clientItem.__suiteNativeSkinHook = true
		installed = true
	end

	local viewModelModule = clientItemModule:FindFirstChild("ClientViewModel")
	if viewModelModule then
		local okView, clientViewModel = pcall(require, viewModelModule)
		if okView and type(clientViewModel) == "table"
			and type(clientViewModel.new) == "function"
			and not clientViewModel.__suiteNativeSkinHook then
			local originalNew = clientViewModel.new
			clientViewModel.new = function(replicatedData, clientItemObject, ...)
				local owner = clientItemObject and clientItemObject.ClientFighter and clientItemObject.ClientFighter.Player
				local weaponName = weaponNativeSkinConstructing or (clientItemObject and clientItemObject.Name)
				if owner == LocalPlayer and weaponName and type(replicatedData) == "table" then
					pcall(function()
						local cosmetic = weaponNativeSkinData(weaponName)
						if cosmetic then
							local dataKey = replicatedClass:ToEnum("Data")
							local skinKey = replicatedClass:ToEnum("Skin")
							local nameKey = replicatedClass:ToEnum("Name")
							replicatedData[dataKey] = type(replicatedData[dataKey]) == "table" and replicatedData[dataKey] or {}
							replicatedData[dataKey][skinKey] = cosmetic
							replicatedData[dataKey][nameKey] = cosmetic.Name
						end
					end)
				end
				return originalNew(replicatedData, clientItemObject, ...)
			end
			clientViewModel.__suiteNativeSkinHook = true
			installed = true
		end
	end

	weaponNativeSkinHooksInstalled = installed
	return installed
end

-- The game's Cosmetics service owns the skin layer. Resolve it once on
-- demand and retain the object; do not repeatedly walk getgc while playing.

local function weaponApplySkin(weaponName, skinName)
	local skinInfo = weaponFindSkinInfo(weaponName, skinName)
	if not weaponName or weaponName == "" or not skinInfo then
		weaponChanger.skinStatus = "Select a weapon and skin"
		return false
	end
	if weaponChanger.skinApplied[weaponName]
		and weaponChanger.skinApplied[weaponName].skinName == skinName then
		weaponChanger.skinStatus = skinName .. " is already selected"
		return true
	end
	weaponRestoreSkin(weaponName)
	if not weaponInstallNativeSkinHooks() then
		weaponChanger.skinStatus = "Waiting for the game's ClientItem viewmodel modules"
		return false
	end
	local cosmetics = weaponChanger.nativeCosmeticLibrary
	local catalog = type(cosmetics) == "table" and rawget(cosmetics, "Cosmetics") or nil
	local cosmetic = type(catalog) == "table" and rawget(catalog, skinName) or nil
	if type(cosmetic) ~= "table" or (cosmetic.Type and cosmetic.Type ~= "Skin") then
		weaponChanger.skinStatus = "Skin metadata is missing from CosmeticLibrary: " .. skinName
		return false
	end

	-- Keep the selection as cosmetic data. The game's own ClientItem and
	-- ClientViewModel constructors consume it and build the matching model,
	-- animation set, and other skin-specific behavior.
	weaponChanger.selectedSkins[weaponName] = skinName
	weaponNativeSkinCache[weaponName] = nil
	local prepared = weaponNativeSkinData(weaponName)
	if not prepared then
		weaponChanger.selectedSkins[weaponName] = nil
		weaponChanger.skinStatus = "Could not prepare native skin metadata"
		return false
	end
	weaponChanger.skinApplied[weaponName] = {
		skinName = skinName,
		native = true,
		cosmetic = prepared,
	}
	weaponChanger.skinStatus = skinName .. " selected; re-equip the weapon to rebuild its viewmodel"
	return true
end
local function weaponRestoreWrap(fromName)
	local function restoreRecord(record)
		if not record then return false end
	-- Restore only the source entry we redirected; the replacement wrap must
	-- remain untouched and must not be redirected back to the source.
	for index = #(record.records or {}), 1, -1 do
		local item = record.records[index]
		local target = item.target
		if type(target) == "table" and rawget(target, item.from) == item.replacement then
			local wasReadonly = false
			if type(isreadonly) == "function" then pcall(function() wasReadonly = isreadonly(target) end) end
			if not wasReadonly or (type(setreadonly) == "function" and pcall(setreadonly, target, false)) then
				pcall(rawset, target, item.from, item.original)
				if wasReadonly then pcall(setreadonly, target, true) end
			end
		end
	end
	return true
	end
	if fromName then
		local restored = restoreRecord(weaponChanger.wrapApplied[fromName])
		weaponChanger.wrapApplied[fromName] = nil
		return restored
	end
	local restoredAny = false
	for sourceName, record in pairs(weaponChanger.wrapApplied) do
		if type(record) == "table" then
			restoredAny = restoreRecord(record) or restoredAny
			weaponChanger.wrapApplied[sourceName] = nil
		end
	end
	return restoredAny
end

local function weaponRestoreAllWraps()
	return weaponRestoreWrap()
end

local function weaponApplyWrap(fromName, toName, sharedCosmetics, sharedObjects, sharedWrapSet)
	-- Saved-loadout application supplies one shared catalog and GC snapshot so
	-- multiple wrap replacements do not repeat expensive executor-wide discovery.
	local cosmetics = sharedCosmetics or weaponChanger.cosmetics
	if type(cosmetics) ~= "table" then
		local discovered = weaponFindCosmeticsTable()
		if type(discovered) == "table" then
			cosmetics = discovered
			weaponChanger.cosmetics = discovered
		end
	end
	if type(cosmetics) ~= "table" then
		weaponChanger.wrapStatus = "Waiting for live WrapController definitions"
		return false
	end
	local wraps = weaponChanger.wraps or {}
	local wrapSet = sharedWrapSet
	if not wrapSet then
		wrapSet = {}
		wraps = {}
		for name, definition in pairs(cosmetics) do
			local groups = type(definition) == "table" and rawget(definition, "WrapGroups") or nil
			if type(name) == "string" and name ~= "" and string.lower(name) ~= "info"
				and type(groups) == "table" and next(groups) ~= nil then
				wraps[#wraps + 1] = name
				wrapSet[name] = true
			end
		end
		table.sort(wraps)
		weaponChanger.wraps = wraps
	end
	if not fromName or fromName == "" or not toName or toName == "" then
		weaponChanger.wrapStatus = "Select the wrap to replace and its replacement"
		return false
	end
	if sharedWrapSet then
		if not wrapSet[fromName] or not wrapSet[toName] then
			weaponChanger.wrapStatus = "Selected wrap is not in the live WrapController definitions; refresh the list"
			return false
		end
	elseif not table.find(wraps, fromName) or not table.find(wraps, toName) then
		weaponChanger.wrapStatus = "Selected wrap is not in the live WrapController definitions; refresh the list"
		return false
	end
	if fromName == toName then
		weaponChanger.wrapStatus = "Choose two different wraps"
		return false
	end
	weaponRestoreWrap(fromName)
	-- One-way redirect: the selected source wrap now resolves to the selected
	-- replacement. Do not exchange both entries, which would make the target
	-- resolve back to the source and leave the requested cosmetic unchanged.
	local objects = sharedObjects or weaponGetGC() or {}
	-- Include the exact catalog returned by WrapController even on executors
	-- whose getgc(true) snapshot omits that exported table.
	if not sharedObjects then objects[#objects + 1] = cosmetics end
	local records, seen = {}, {}
	if objects then
		for _, object in ipairs(objects) do
			if type(object) == "table" and not seen[object] then
				seen[object] = true
				local original = rawget(object, fromName)
				local replacement = rawget(object, toName)
				if type(original) == "table" and type(replacement) == "table"
					and type(rawget(original, "WrapGroups")) == "table"
					and type(rawget(replacement, "WrapGroups")) == "table" then
					local wasReadonly = false
					if type(isreadonly) == "function" then pcall(function() wasReadonly = isreadonly(object) end) end
					local writable = not wasReadonly or (type(setreadonly) == "function" and pcall(setreadonly, object, false))
					if writable then
						local ok = pcall(rawset, object, fromName, replacement)
						if wasReadonly then pcall(setreadonly, object, true) end
						if ok then records[#records + 1] = {target=object, from=fromName, original=original, replacement=replacement} end
					end
				end
			end
		end
	end
	if #records == 0 then
		weaponChanger.wrapStatus = "No live wrap definition maps contained both selected wraps"
		return false
	end
	weaponChanger.wrapApplied[fromName] = {
		records = records,
		fromName = fromName,
		toName = toName,
	}
	weaponChanger.wrapStatus = fromName .. " now displays as " .. toName
		.. " (" .. tostring(#records) .. " definition table(s))"
	return true
end

local function weaponChangerRescan()
	local scripts = LocalPlayer:FindFirstChild("PlayerScripts")
	local assets = scripts and scripts:FindFirstChild("Assets")
	if not assets then
		local starter = game:GetService("StarterPlayer"):FindFirstChild("StarterPlayerScripts")
		assets = starter and starter:FindFirstChild("Assets")
	end
	local viewmodels = assets and assets:FindFirstChild("ViewModels")
	local weaponModels = viewmodels and viewmodels:FindFirstChild("Weapons")
	weaponChanger.viewmodels, weaponChanger.weaponModels = viewmodels, weaponModels
	local weapons, skins, byWeapon, byName = {}, {}, {}, {}
	local weaponSet = {}
	local moduleSkinOwners = {}
	if not viewmodels or not weaponModels then
		weaponChanger.skinStatus = "Waiting for weapon assets to replicate"
	else
		for _, model in ipairs(weaponModels:GetChildren()) do
			if model.Name ~= "Unobtainable" and (model:IsA("Model") or model:IsA("Folder")) then
				weapons[#weapons + 1] = model.Name
				weaponSet[model.Name] = true
			end
		end
		table.sort(weapons)

	-- The game's code-side catalog is separate from Assets.ViewModels:
	-- Modules.ViewModels.<weapon-or-BaseWeapon> contains one ModuleScript
	-- per cosmetic. Use that catalog as the authoritative owner mapping.
	local codeViewModels = scripts and scripts:FindFirstChild("Modules")
	codeViewModels = codeViewModels and codeViewModels:FindFirstChild("ViewModels")
	if codeViewModels then
		for _, weaponFolder in ipairs(codeViewModels:GetChildren()) do
			if weaponFolder:IsA("Folder") or weaponFolder:IsA("Model") then
				local owner = weaponFolder.Name
				if owner:sub(1, 4) == "Base" and weaponSet[owner:sub(5)] then
					owner = owner:sub(5)
				end
				if weaponSet[owner] then
					for _, cosmeticModule in ipairs(weaponFolder:GetChildren()) do
						if cosmeticModule:IsA("ModuleScript") then
							moduleSkinOwners[cosmeticModule.Name] = moduleSkinOwners[cosmeticModule.Name] or {}
							moduleSkinOwners[cosmeticModule.Name][owner] = true
						end
					end
				end
			end
		end
	end
		local function inferWeapon(folderName, skinName, node)
			local moduleOwners = moduleSkinOwners[skinName]
			if moduleOwners then
				local onlyOwner, ownerCount = nil, 0
				for owner in pairs(moduleOwners) do
					onlyOwner, ownerCount = owner, ownerCount + 1
				end
				if ownerCount == 1 then return onlyOwner end
				if moduleOwners[folderName] then return folderName end
			end
			if weaponSet[folderName] then return folderName end
			-- Some game builds nest cosmetic models under the weapon's own
			-- folder instead of placing them beside the Weapons directory.
			local ancestor = node and node.Parent
			while ancestor and ancestor ~= viewmodels do
				if weaponSet[ancestor.Name] then return ancestor.Name end
				ancestor = ancestor.Parent
			end
			local mapped = weaponSkinOwners[skinName]
			if not mapped then
				local loweredName = string.lower(skinName)
				for knownName, knownWeapon in pairs(weaponSkinOwners) do
					if string.lower(knownName) == loweredName then
						mapped = knownWeapon
						break
					end
				end
			end
			if mapped and weaponSet[mapped] then return mapped end
			local loweredSkinName = string.lower(skinName)
			local bestName, bestLength = nil, 0
			for _, candidate in ipairs(weapons) do
				local suffix = " " .. candidate
				local loweredSuffix = string.lower(suffix)
				if #skinName > #suffix and loweredSkinName:sub(-#loweredSuffix) == loweredSuffix and #candidate > bestLength then
					bestName, bestLength = candidate, #candidate
				end
			end
			return bestName
		end
		-- Process ten top-level asset groups per batch so large ViewModels
		-- catalogs yield regularly instead of monopolizing a single frame.
		local assetGroups = viewmodels:GetChildren()
		for groupStart = 1, #assetGroups, 5 do
			local groupEnd = math.min(groupStart + 4, #assetGroups)
			for groupIndex = groupStart, groupEnd do
				local top = assetGroups[groupIndex]
				local groupNodes = { top }
				local descendants = top:GetDescendants()
				for _, descendant in ipairs(descendants) do
					groupNodes[#groupNodes + 1] = descendant
				end
				for _, node in ipairs(groupNodes) do
					local insideWeaponTemplates = node:IsDescendantOf(weaponModels)
					if not insideWeaponTemplates and (node:IsA("Model") or node:IsA("Folder"))
						and node.Name ~= "Weapons" and node.Name ~= "WIP" and node.Name ~= "Unobtainable"
						and (node:IsA("Model") or #node:GetChildren() > 0) then
						local folderName = top ~= node and top.Name or (node.Parent and node.Parent.Name or "")
						-- Do not list the base weapon models themselves as cosmetic skins.
						if not weaponSet[node.Name] then
							local owner = inferWeapon(folderName, node.Name, node)
							if owner then
								local skinKey = owner .. "\0" .. node.Name
								local current = byName[skinKey]
								if not current or folderName == owner then
									byName[skinKey] = { name=node.Name, weapon=owner, folder=top, model=node }
								end
							end
						end
					end
				end
			end
			task.wait()
		end
		for name, info in pairs(byName) do
			skins[#skins + 1] = info
			byWeapon[info.weapon] = byWeapon[info.weapon] or {}
			byWeapon[info.weapon][#byWeapon[info.weapon] + 1] = info.name
		end
		table.sort(skins, function(a,b) return a.name < b.name end)
		for _, names in pairs(byWeapon) do table.sort(names) end
		weaponChanger.skinStatus = "Loaded " .. #weapons .. " weapons and " .. #skins .. " skins"
	end
	weaponChanger.weapons, weaponChanger.skins = weapons, skins
	weaponChanger.skinsByWeapon, weaponChanger.skinByName = byWeapon, byName
	if #weapons > 0 and (weaponChanger.selectedWeapon == "" or not weaponSet[weaponChanger.selectedWeapon]) then
		weaponChanger.selectedWeapon = weapons[1]
	end
	local selectedOptions = byWeapon[weaponChanger.selectedWeapon] or {}
	if #selectedOptions > 0 and weaponChanger.selectedSkin ~= "" and not table.find(selectedOptions, weaponChanger.selectedSkin) then
		-- Keep the saved selection while assets are still streaming in.
		weaponChanger.selectedSkin = selectedOptions[1]
	end

	-- Inventory and wrap catalogs are stable for the life of this client. Keep
	-- successful discoveries instead of repeating expensive executor-wide GC scans
	-- every time the user presses Rescan or reloads saved picks.
	local gcObjects
	if type(weaponChanger.inventory) ~= "table" or type(weaponChanger.cosmetics) ~= "table" then
		gcObjects = weaponGetGC()
	end
	if type(weaponChanger.inventory) ~= "table" then
		weaponChanger.inventory = weaponFindInventory(gcObjects) or weaponChanger.inventory
	end
	-- Re-query the live WrapController/ItemLibrary on every rescan. The game
	-- can publish its cosmetic modules after PlayerScripts first appears, and a
	-- previously found table may be an incomplete startup snapshot.
	local discoveredCosmetics = weaponFindCosmeticsTable(gcObjects)
	local function countLiveWraps(catalog)
		local count = 0
		if type(catalog) == "table" then
			for name, data in pairs(catalog) do
				local groups = type(data) == "table" and rawget(data, "WrapGroups") or nil
				if type(name) == "string" and name ~= "" and string.lower(name) ~= "info"
					and type(groups) == "table" and next(groups) ~= nil then count += 1 end
			end
		end
		return count
	end
	if type(discoveredCosmetics) == "table"
		and (type(weaponChanger.cosmetics) ~= "table"
			or countLiveWraps(discoveredCosmetics) > countLiveWraps(weaponChanger.cosmetics)) then
		weaponChanger.cosmetics = discoveredCosmetics
	end
	local wraps = {}
	if type(weaponChanger.cosmetics) == "table" then
		for name, data in pairs(weaponChanger.cosmetics) do
			local groups = type(data) == "table" and rawget(data, "WrapGroups") or nil
			if type(name) == "string" and name ~= "" and string.lower(name) ~= "info"
				and type(groups) == "table" and next(groups) ~= nil then
				wraps[#wraps + 1] = name
			end
		end
	end
	table.sort(wraps)
	if #wraps > 0 then
		weaponChanger.wraps = wraps
		if weaponChanger.selectedWrapFrom == "" or not table.find(wraps, weaponChanger.selectedWrapFrom) then weaponChanger.selectedWrapFrom = wraps[1] end
		if weaponChanger.selectedWrapTo == "" or not table.find(wraps, weaponChanger.selectedWrapTo) then weaponChanger.selectedWrapTo = wraps[math.min(2,#wraps)] or wraps[1] end
		weaponChanger.wrapStatus = "Loaded " .. #wraps .. " wraps"
	elseif #weaponChanger.wraps == 0 then
		weaponChanger.wrapStatus = "Waiting for live WrapController definitions"
	end
	-- Retry late module replication without repeatedly walking the whole GC.
	-- Keep the best catalog seen so far; a transient empty/incomplete result
	-- never wipes a working dropdown.
	weaponChanger.wrapRetryToken = (weaponChanger.wrapRetryToken or 0) + 1
	local retryToken = weaponChanger.wrapRetryToken
	local function retryWrapCatalog(attempt)
		if attempt > 5 or weaponChanger.wrapRetryToken ~= retryToken then return end
		task.delay(attempt * 1.25, function()
			if weaponChanger.wrapRetryToken ~= retryToken then return end
			local candidate = weaponFindCosmeticsTable()
			if type(candidate) == "table" and countLiveWraps(candidate) > countLiveWraps(weaponChanger.cosmetics) then
				weaponChanger.cosmetics = candidate
				local refreshed = {}
				for name, data in pairs(candidate) do
					local groups = type(data) == "table" and rawget(data, "WrapGroups") or nil
					if type(name) == "string" and name ~= "" and string.lower(name) ~= "info"
						and type(groups) == "table" and next(groups) ~= nil then refreshed[#refreshed + 1] = name end
				end
				table.sort(refreshed)
				weaponChanger.wraps = refreshed
				if weaponChanger.selectedWrapFrom == "" or not table.find(refreshed, weaponChanger.selectedWrapFrom) then weaponChanger.selectedWrapFrom = refreshed[1] or "" end
				if weaponChanger.selectedWrapTo == "" or not table.find(refreshed, weaponChanger.selectedWrapTo) then weaponChanger.selectedWrapTo = refreshed[math.min(2, #refreshed)] or refreshed[1] or "" end
				weaponChanger.wrapStatus = "Loaded " .. #refreshed .. " wraps"
				if weaponChanger.weaponRefreshUi then pcall(weaponChanger.weaponRefreshUi) end
			end
			retryWrapCatalog(attempt + 1)
		end)
	end
	if #wraps == 0 or #wraps < 2 then retryWrapCatalog(1) end
	weaponInstallNativeSkinHooks()
	if weaponChanger.weaponTryApplySavedConfig then weaponChanger.weaponTryApplySavedConfig() end
	if weaponChanger.weaponRefreshUi then pcall(weaponChanger.weaponRefreshUi) end
	return #weapons > 0
end

weaponsCleanup = function()
	weaponRestoreAllSkins()
	weaponRestoreAllWraps()
end

-- Weapon loadout persistence: one canonical file, independent of normal suite configs.
local WEAPON_CONFIG_PATH = CONFIG_FOLDER .. "/weapon_loadout.json"

local function weaponEnsureConfigFolder()
	if type(isfolder) == "function" and type(makefolder) == "function" then
		local ok, exists = pcall(isfolder, CONFIG_FOLDER)
		if ok and not exists then pcall(makefolder, CONFIG_FOLDER) end
	end
end

local function weaponConfigFileReady()
	return type(readfile) == "function" and type(writefile) == "function"
end

local function weaponBuildLoadout()
	local payload = {
		format = "ObscyraWeaponLoadout",
		version = 2,
		selectedWeapon = tostring(weaponChanger.selectedWeapon or ""),
		selectedSkin = tostring(weaponChanger.selectedSkin or ""),
		skins = {},
		wraps = {},
		wrap = {
			from = tostring(weaponChanger.selectedWrapFrom or ""),
			to = tostring(weaponChanger.selectedWrapTo or ""),
		},
	}
	for sourceName, record in pairs(weaponChanger.wrapApplied or {}) do
		if type(sourceName) == "string" and type(record) == "table"
			and type(record.toName) == "string" and record.toName ~= "" then
			payload.wraps[sourceName] = record.toName
		end
	end
	for weaponName, skinName in pairs(weaponChanger.selectedSkins or {}) do
		if type(weaponName) == "string" and weaponName ~= ""
			and type(skinName) == "string" and skinName ~= "" then
			payload.skins[weaponName] = skinName
		end
	end
	for weaponName, record in pairs(weaponChanger.skinApplied or {}) do
		if type(weaponName) == "string" and type(record) == "table"
			and type(record.skinName) == "string" and record.skinName ~= "" then
			payload.skins[weaponName] = record.skinName
		end
	end
	if payload.selectedWeapon ~= "" and payload.selectedSkin ~= "" then
		payload.skins[payload.selectedWeapon] = payload.selectedSkin
	end
	return payload
end

local function saveWeaponConfig()
	if not weaponConfigFileReady() then
		return false, "File read/write support is unavailable."
	end
	weaponEnsureConfigFolder()
	local payload = weaponBuildLoadout()
	local ok, encoded = pcall(HttpService.JSONEncode, HttpService, payload)
	if not ok then return false, "Could not encode loadout: " .. tostring(encoded) end
	local writeOk, writeError = pcall(writefile, WEAPON_CONFIG_PATH, encoded)
	if not writeOk then return false, "Save failed: " .. tostring(writeError) end
	local readOk, verify = pcall(readfile, WEAPON_CONFIG_PATH)
	if not readOk or verify ~= encoded then
		return false, "Save verification failed for " .. WEAPON_CONFIG_PATH
	end
	weaponChanger.weaponSavedConfig = payload
	local count = 0
	for _ in pairs(payload.skins) do count += 1 end
	local wrapsSaved = next(payload.wraps) ~= nil or (payload.wrap.from ~= "" and payload.wrap.to ~= "")
	return true, "Saved and verified " .. tostring(count) .. " skin choice(s) and "
		.. (wrapsSaved and tostring((function() local n=0 for _ in pairs(payload.wraps) do n+=1 end return n end)()) .. " wrap replacement(s)" or "wrap settings") .. " • " .. WEAPON_CONFIG_PATH
end

weaponChanger.weaponTryApplySavedConfig = function()
	local data = weaponChanger.weaponSavedConfig
	if type(data) ~= "table" then return false, 0, 0, "No loadout is loaded" end
	local skins = type(data.skins) == "table" and data.skins or {}
	local applied, pending, details = 0, 0, {}
	local processedSkins = 0
	for weaponName, skinName in pairs(skins) do
		if type(weaponName) == "string" and type(skinName) == "string" and skinName ~= "" then
			weaponChanger.selectedSkins[weaponName] = skinName
			local skinInfo = weaponFindSkinInfo(weaponName, skinName)
			local hasWeapon = table.find(weaponChanger.weapons, weaponName) ~= nil
			if not hasWeapon then
				pending += 1
				details[#details + 1] = weaponName .. ": weapon asset missing"
			elseif not skinInfo or not skinInfo.model then
				pending += 1
				details[#details + 1] = weaponName .. ": skin asset missing (" .. skinName .. ")"
			else
				local active = weaponChanger.skinApplied[weaponName]
				local success = active and active.skinName == skinName
				if not success then
					local callOk, result = pcall(weaponApplySkin, weaponName, skinName)
					success = callOk and result == true
					if not callOk then
						details[#details + 1] = weaponName .. ": apply error " .. tostring(result)
					elseif not success then
						details[#details + 1] = weaponName .. ": " .. tostring(weaponChanger.skinStatus)
					end
				end
				if success then applied += 1 else pending += 1 end
			end
			processedSkins += 1
		task.wait(0.01)
		end
	end
	local selectedWeapon = type(data.selectedWeapon) == "string" and data.selectedWeapon or ""
	local selectedSkin = type(data.selectedSkin) == "string" and data.selectedSkin or ""
	if selectedWeapon ~= "" and table.find(weaponChanger.weapons, selectedWeapon) then
		weaponChanger.selectedWeapon = selectedWeapon
		weaponChanger.selectedSkin = weaponChanger.selectedSkins[selectedWeapon] or selectedSkin
	elseif weaponChanger.selectedWeapon == "" and #weaponChanger.weapons > 0 then
		weaponChanger.selectedWeapon = weaponChanger.weapons[1]
		weaponChanger.selectedSkin = weaponChanger.selectedSkins[weaponChanger.selectedWeapon] or ""
	end
	local savedWraps = type(data.wraps) == "table" and data.wraps or {}
	-- Backward compatibility with version-2 configs that stored a single pair.
	local legacyWrap = type(data.wrap) == "table" and data.wrap or {}
	if next(savedWraps) == nil and type(legacyWrap.from) == "string"
		and type(legacyWrap.to) == "string" and legacyWrap.from ~= "" and legacyWrap.to ~= "" then
		savedWraps[legacyWrap.from] = legacyWrap.to
	end
	local wrapOk = true
	local processedWraps = 0
	-- Resolve expensive wrap discovery once for the whole saved loadout rather
	-- than once per saved replacement.
	local sharedWrapCosmetics, sharedWrapObjects, sharedWrapSet
	if next(savedWraps) ~= nil then
		sharedWrapCosmetics = weaponChanger.cosmetics
		if type(sharedWrapCosmetics) ~= "table" then
			sharedWrapCosmetics = weaponFindCosmeticsTable()
			if type(sharedWrapCosmetics) == "table" then weaponChanger.cosmetics = sharedWrapCosmetics end
		end
		if type(sharedWrapCosmetics) == "table" then
			sharedWrapSet = {}
			for name, definition in pairs(sharedWrapCosmetics) do
				local groups = type(definition) == "table" and rawget(definition, "WrapGroups") or nil
				if type(name) == "string" and name ~= "" and string.lower(name) ~= "info"
					and type(groups) == "table" and next(groups) ~= nil then
					sharedWrapSet[name] = true
				end
			end
			sharedWrapObjects = weaponGetGC() or {}
			-- Include the exact exported catalog in case getgc omits it.
			sharedWrapObjects[#sharedWrapObjects + 1] = sharedWrapCosmetics
		end
	end
	for fromName, toName in pairs(savedWraps) do
		if type(fromName) == "string" and type(toName) == "string" and fromName ~= "" and toName ~= "" then
			weaponChanger.selectedWrapFrom, weaponChanger.selectedWrapTo = fromName, toName
			local active = weaponChanger.wrapApplied[fromName]
			if not (active and active.toName == toName) and weaponApplyWrap(fromName, toName, sharedWrapCosmetics, sharedWrapObjects, sharedWrapSet) ~= true then
				wrapOk = false
			end
			processedWraps += 1
			-- Wrap application scans live definition tables; yield between wraps.
			task.wait(0.1)
		end
	end
	weaponChanger.weaponAutoApplyPending = pending > 0 or not wrapOk
	local detailText = #details > 0 and (" | " .. table.concat(details, " ; ")) or ""
	if not wrapOk then detailText ..= " | Wrap replacement is waiting for live definitions" end
	return applied > 0, applied, pending, detailText
end

local function loadWeaponConfig(skipRescan)
	if type(readfile) ~= "function" then return false, "File read support is unavailable." end
	local readOk, raw = pcall(readfile, WEAPON_CONFIG_PATH)
	if not readOk or type(raw) ~= "string" or raw == "" then
		return false, "No loadout found at " .. WEAPON_CONFIG_PATH .. ". Save a new loadout first."
	end
	local decodeOk, data = pcall(HttpService.JSONDecode, HttpService, raw)
	if not decodeOk or type(data) ~= "table" or type(data.skins) ~= "table" then
		return false, "Loadout file is invalid or corrupted."
	end
	weaponChanger.weaponSavedConfig = data
	weaponChanger.weaponAutoApplyPending = true
	-- The startup scanner already builds the asset index at ~2 seconds.
	-- Reuse it for the automatic 4-second load instead of walking the entire
	-- ViewModels tree a second time during startup.
	if not skipRescan then
		weaponChangerRescan()
	end
	local _, applied, pending, details = weaponChanger.weaponTryApplySavedConfig()
	local message = "Loaded loadout: " .. tostring(applied) .. " skin(s) applied"
	if pending > 0 then message ..= ", " .. tostring(pending) .. " pending" end
	return true, message .. tostring(details or "") .. " • " .. WEAPON_CONFIG_PATH
end

-- Re-read the saved loadout every second and re-apply any picks that are
-- not currently active. Skip overlapping passes and stop cleanly on unload.
task.spawn(function()
	while not unloadStarted do
		task.wait(1)
		if unloadStarted then break end
		if not weaponChanger.savedPickReloadBusy and type(readfile) == "function" then
			weaponChanger.savedPickReloadBusy = true
			pcall(loadWeaponConfig, true)
			weaponChanger.savedPickReloadBusy = false
		end
	end
end)

-- Window
---------------------------------------------------------------------------

gui = Instance.new("ScreenGui")
gui.Name = "SuiteGui"
gui.ResetOnSpawn = false
gui.IgnoreGuiInset = true
gui.DisplayOrder = 10000
gui.ZIndexBehavior = Enum.ZIndexBehavior.Global
-- Full-screen modal shield: catches pointer/touch input outside the suite window.
modalShield = Instance.new("TextButton")
modalShield.Name = "ModalInputShield"
modalShield.Size = UDim2.fromScale(1, 1)
modalShield.Position = UDim2.fromScale(0, 0)
modalShield.BackgroundTransparency = 1
modalShield.BorderSizePixel = 0
modalShield.Text = ""
modalShield.AutoButtonColor = false
modalShield.Active = true
modalShield.Modal = true
modalShield.Visible = false
modalShield.ZIndex = 1
modalShield.Parent = gui

do
	local ok = pcall(function() gui.Parent = getGuiParent() end)
	if not ok or not gui.Parent then
		gui.Parent = LocalPlayer:WaitForChild("PlayerGui")
	end
end

state.ragebot._statusLabel = Instance.new("TextLabel")
state.ragebot._statusLabel.Name = "RagebotStatus"
state.ragebot._statusLabel.AnchorPoint = Vector2.new(0.5, 0.5)
state.ragebot._statusLabel.Position = UDim2.new(0.5, 0, 0.5, 15)
state.ragebot._statusLabel.Size = UDim2.fromOffset(500, 22)
state.ragebot._statusLabel.BackgroundTransparency = 1
state.ragebot._statusLabel.BorderSizePixel = 0
state.ragebot._statusLabel.Font = Enum.Font.Arcade
state.ragebot._statusLabel.TextSize = 12
state.ragebot._statusLabel.TextColor3 = Color3.new(1, 1, 1)
state.ragebot._statusLabel.TextStrokeColor3 = Color3.new(0, 0, 0)
state.ragebot._statusLabel.TextStrokeTransparency = 0
state.ragebot._statusLabel.TextXAlignment = Enum.TextXAlignment.Center
state.ragebot._statusLabel.TextYAlignment = Enum.TextYAlignment.Center
state.ragebot._statusLabel.Text = "Ragebot searching for target"
state.ragebot._statusLabel.Visible = false
state.ragebot._statusLabel.ZIndex = 100
state.ragebot._statusLabel.Parent = gui

window = Instance.new("Frame")
window.Visible = false
window.Size = UDim2.fromOffset(620, 440)
window.AnchorPoint = Vector2.new(0.5, 0.5)
window.Position = UDim2.fromScale(0.5, 0.5)
window.BorderSizePixel = 0
window.ClipsDescendants = true
window.Parent = gui
bindTheme(window, "BackgroundColor3", "Bg")
addCorner(window, 10)

local buildCommitLabel = Instance.new("TextLabel")
buildCommitLabel.Name = "BuildCommit"
buildCommitLabel.AnchorPoint = Vector2.new(0, 1)
buildCommitLabel.Position = UDim2.new(0, 8, 1, -5)
buildCommitLabel.Size = UDim2.fromOffset(44, 12)
buildCommitLabel.BackgroundTransparency = 1
buildCommitLabel.BorderSizePixel = 0
buildCommitLabel.Font = Enum.Font.Gotham
buildCommitLabel.TextSize = 11
buildCommitLabel.TextColor3 = Color3.fromRGB(125, 125, 125)
buildCommitLabel.TextXAlignment = Enum.TextXAlignment.Left
buildCommitLabel.TextYAlignment = Enum.TextYAlignment.Center
-- UI version: increment once per commit; after patch .9, roll minor and reset patch (1.1.9 -> 1.2.0).
buildCommitLabel.Text = "1.7.2"
buildCommitLabel.ZIndex = 20
buildCommitLabel.Parent = window

local sidebar = Instance.new("Frame")
sidebar.Size = UDim2.new(0, 150, 1, 0)
sidebar.BorderSizePixel = 0
sidebar.Parent = window
bindTheme(sidebar, "BackgroundColor3", "Panel")
addCorner(sidebar, 10)

local logo = makeLabel(sidebar, "SUITE", 24, true, "Accent")
logo.Size = UDim2.new(1, -16, 0, 34)
logo.Position = UDim2.new(0, 8, 0, 10)
logo.Font = Enum.Font.GothamBlack
logo.TextXAlignment = Enum.TextXAlignment.Center

local logoUnderline = Instance.new("Frame")
logoUnderline.Name = "LogoUnderline"
logoUnderline.Size = UDim2.new(0, 58, 0, 2)
logoUnderline.AnchorPoint = Vector2.new(0.5, 0)
logoUnderline.Position = UDim2.new(0.5, 0, 0, 46)
logoUnderline.BorderSizePixel = 0
logoUnderline.Parent = sidebar
bindTheme(logoUnderline, "BackgroundColor3", "Accent")

-- Non-blocking SUITE startup splash. The UI is rebuilt once per execution,
-- including queued teleport executions, so this runs once for each fresh client.
state.showIntroSplash = function()
	if state._introShown then return end
	state._introShown = true

	local splash = Instance.new("Frame")
	splash.Name = "SuiteIntroBackdrop"
	splash.Size = UDim2.fromScale(1, 1)
	splash.Position = UDim2.fromScale(0, 0)
	splash.BackgroundColor3 = Color3.new(0, 0, 0)
	splash.BackgroundTransparency = 1
	splash.BorderSizePixel = 0
	splash.Active = false
	splash.Selectable = false
	splash.ZIndex = 200
	splash.Parent = gui

	local splashLogo = logo:Clone()
	splashLogo.Name = "SuiteIntroLogo"
	splashLogo.AnchorPoint = Vector2.new(0.5, 0.5)
	splashLogo.Position = UDim2.fromScale(0.5, 0.5)
	splashLogo.Size = UDim2.fromOffset(320, 76)
	splashLogo.TextSize = 48
	splashLogo.TextTransparency = 1
	splashLogo.TextStrokeTransparency = 1
	splashLogo.Active = false
	splashLogo.Selectable = false
	splashLogo.ZIndex = 202
	splashLogo.Parent = splash

	local splashUnderline = logoUnderline:Clone()
	splashUnderline.Name = "SuiteIntroUnderline"
	splashUnderline.AnchorPoint = Vector2.new(0.5, 0)
	splashUnderline.Position = UDim2.new(0.5, 0, 0.5, 48)
	splashUnderline.Size = UDim2.fromOffset(116, 4)
	splashUnderline.BackgroundTransparency = 1
	splashUnderline.ZIndex = 202
	splashUnderline.Parent = splash

	local fadeIn = TweenInfo.new(0.5, Enum.EasingStyle.Quad, Enum.EasingDirection.Out)
	local fadeOut = TweenInfo.new(0.5, Enum.EasingStyle.Quad, Enum.EasingDirection.In)
	local backdropIn = TweenService:Create(splash, fadeIn, { BackgroundTransparency = 0.5 })
	local logoIn = TweenService:Create(splashLogo, fadeIn, { TextTransparency = 0, TextStrokeTransparency = 0 })
	local underlineIn = TweenService:Create(splashUnderline, fadeIn, { BackgroundTransparency = 0 })
	backdropIn:Play()
	logoIn:Play()
	underlineIn:Play()
	-- All three fade-in tweens share the same duration and start together.
	-- Wait on one completion signal only; waiting on the others afterward can miss
	-- events that have already fired and leave the intro stuck forever.
	backdropIn.Completed:Wait()

	task.wait(2)

	local backdropOut = TweenService:Create(splash, fadeOut, { BackgroundTransparency = 1 })
	local logoOut = TweenService:Create(splashLogo, fadeOut, { TextTransparency = 1, TextStrokeTransparency = 1 })
	local underlineOut = TweenService:Create(splashUnderline, fadeOut, { BackgroundTransparency = 1 })
	backdropOut:Play()
	logoOut:Play()
	underlineOut:Play()
	-- All fade-out tweens share the same duration and start together.
	backdropOut.Completed:Wait()
	splash:Destroy()
	state.introComplete = true

	-- Begin autosave loading immediately after the startup logo has disappeared.
	if state.loadStartupAutosaves then
		task.spawn(state.loadStartupAutosaves)
	end
end

local tabHolder = Instance.new("Frame")
tabHolder.Size = UDim2.new(1, -16, 1, -112)
tabHolder.Position = UDim2.new(0, 8, 0, 62)
tabHolder.BackgroundTransparency = 1
tabHolder.Parent = sidebar
addList(tabHolder, 4)

local contentArea = Instance.new("Frame")
contentArea.Size = UDim2.new(1, -150, 1, 0)
contentArea.Position = UDim2.fromOffset(150, 0)
contentArea.BackgroundTransparency = 1
contentArea.Parent = window

local pageTitle = makeLabel(contentArea, "", 16, true, "Text")
pageTitle.Size = UDim2.new(1, -40, 0, 40)
pageTitle.Position = UDim2.fromOffset(20, 4)

local pageHolder = Instance.new("Frame")
pageHolder.Size = UDim2.new(1, -24, 1, -52)
pageHolder.Position = UDim2.fromOffset(12, 44)
pageHolder.BackgroundTransparency = 1
pageHolder.Parent = contentArea

local pages = {}
local tabButtons = {}
local fixedPageBars = {}
local activeTab = nil

local function makePage(name)
	local page = Instance.new("ScrollingFrame")
	page.Size = UDim2.new(1, 0, 1, 0)
	page.BackgroundTransparency = 1
	page.BorderSizePixel = 0
	page.ScrollBarThickness = 3
	page.CanvasSize = UDim2.new()
	page.AutomaticCanvasSize = Enum.AutomaticSize.Y
	page.Visible = false
	page.Parent = pageHolder
	addList(page, 10)
	addPadding(page, 0, 8, 8, 0)
	pages[name] = page
	return page
end

local function showTab(name)
	if activeTab == name then return end
	activeTab = name
	pageTitle.Text = name
	for pageName, page in pairs(pages) do
		local selected = pageName == name
		local fixedBar = fixedPageBars[page]
		if selected then
			page.Visible = true
			local fixedBarOffset = fixedBar and 42 or 0
			page.Position = UDim2.new(0, 0, 0, fixedBarOffset + 5)
			-- Keep the scrolling page transparent; tweening this to 0 exposed
			-- Roblox's default grey ScrollingFrame background behind the cards.
			page.BackgroundTransparency = 1
			TweenService:Create(page, TweenInfo.new(0.18, Enum.EasingStyle.Quart, Enum.EasingDirection.Out), {
				Position = UDim2.new(0, 0, 0, fixedBarOffset)
			}):Play()
		else
			page.Visible = false
		end
		if fixedBar then fixedBar.Visible = selected end
	end
	refreshAll()
end

local function makeTab(name)
	local button = Instance.new("TextButton")
	button.Size = UDim2.new(1, 0, 0, 34)
	button.LayoutOrder = nextOrder(tabHolder)
	button.AutoButtonColor = false
	button.BorderSizePixel = 0
	button.Font = Enum.Font.GothamBold
	button.TextSize = 13
	button.Text = name
	button.TextXAlignment = Enum.TextXAlignment.Center
	button.Parent = tabHolder
	addCorner(button, 7)
	button.MouseButton1Click:Connect(function() showTab(name) end)
	button.MouseEnter:Connect(function()
		if activeTab ~= name then
			TweenService:Create(button, TweenInfo.new(0.12, Enum.EasingStyle.Quad, Enum.EasingDirection.Out), { TextColor3 = theme.Text }):Play()
		end
	end)
	button.MouseLeave:Connect(function()
		if activeTab ~= name then
			TweenService:Create(button, TweenInfo.new(0.16, Enum.EasingStyle.Quad, Enum.EasingDirection.Out), { TextColor3 = theme.SubText }):Play()
		end
	end)
	tabButtons[name] = button
	table.insert(refreshers, function()
		local selected = activeTab == name
		button.BackgroundColor3 = selected and theme.Element or theme.Panel
		button.TextColor3 = selected and theme.Accent or theme.SubText
	end)
end

-- Smooth, frame-rate-independent window dragging.
do
	local handle = Instance.new("TextButton")
	handle.Size = UDim2.new(1, 0, 0, 40)
	handle.BackgroundTransparency = 1
	handle.Text = ""
	handle.ZIndex = 5
	handle.Parent = window
	local dragging, dragStart, windowStart = false, Vector3.zero, window.Position
	local targetPosition = window.Position
	handle.InputBegan:Connect(function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			dragging, dragStart, windowStart = true, input.Position, window.Position
			targetPosition = window.Position
		end
	end)
	connect(UserInputService.InputChanged, function(input)
		if dragging and (input.UserInputType == Enum.UserInputType.MouseMovement or input.UserInputType == Enum.UserInputType.Touch) then
			local delta = input.Position - dragStart
			targetPosition = UDim2.new(windowStart.X.Scale, windowStart.X.Offset + delta.X, windowStart.Y.Scale, windowStart.Y.Offset + delta.Y)
		end
	end)
	connect(RunService.RenderStepped, function(dt)
		if dragging then
			window.Position = window.Position:Lerp(targetPosition, 1 - math.exp(-dt * 22))
		end
	end)
	connect(UserInputService.InputEnded, function(input)
		if input.UserInputType == Enum.UserInputType.MouseButton1 or input.UserInputType == Enum.UserInputType.Touch then
			dragging = false
			window.Position = targetPosition
		end
	end)
end

---------------------------------------------------------------------------
-- Pages
-- Device spoofing: present a selected control platform to the game's
-- control replication path, and restore the original controller upvalue on disable.
local DEVICE_SPOOF_PLATFORMS = {
	{ name = "Desktop", value = "MouseKeyboard" },
	{ name = "Mobile", value = "Touch" },
	{ name = "Console", value = "Gamepad" },
	{ name = "VR", value = "VR" },
}
local deviceSpoofRestore = nil
local deviceSpoofReplicate = nil
local deviceSpoofOriginalPlatform = nil
setDeviceSpoofEnabled = function(enabled)
	local ok, err = pcall(function()
		if not deviceSpoofRestore then
			assert(type(debug) == "table" and type(debug.getupvalues) == "function"
				and type(debug.getupvalue) == "function" and type(debug.setupvalue) == "function",
				"Kicia's device spoof requires debug.getupvalues, debug.getupvalue, and debug.setupvalue")
			-- Match Kicia's module resolver: it clonerefs the PlayerScripts
			-- hierarchy before requiring controller modules. Mixing a raw
			-- Instance reference with a cloned reference can produce a different
			-- module identity in some executors.
			local cloneReference = cloneref
			if type(cloneReference) ~= "function" then
				local env = getgenv and getgenv() or nil
				cloneReference = env and env.cloneref or nil
			end
			if type(cloneReference) ~= "function" then
				cloneReference = function(instance) return instance end
			end
			-- Kicia starts from a cloneref'd Players service and LocalPlayer,
			-- then clones every node while traversing the module path.
			local playersService = cloneReference(game:GetService("Players"))
			local spoofLocalPlayer = playersService.LocalPlayer
			local playerScripts = cloneReference(spoofLocalPlayer:WaitForChild("PlayerScripts"))
			local controllers = cloneReference(playerScripts:WaitForChild("Controllers"))
			local controlsModule = cloneReference(controllers:WaitForChild("ControlsController"))
			local fighterModule = cloneReference(controllers:WaitForChild("FighterController"))
			local controlsController = require(controlsModule)
			local fighterController = require(fighterModule)
			local controllerMeta = getmetatable(fighterController)
			local indexTable = controllerMeta and controllerMeta.__index
			local replicateControls = type(indexTable) == "table" and rawget(indexTable, "_ReplicateControls")
			assert(type(replicateControls) == "function", "FighterController._ReplicateControls was not found")

			-- Match Kicia's generalized-iterator scan exactly. In Luau,
			-- debug.getupvalues may return an iterator tuple rather than a table;
			-- treating it as a plain table silently misses every capture.
			local upvalueIndex, originalValue
			local compatibleIndex, compatibleValue
			local scanOk, scanError = pcall(function()
				for index, value in debug.getupvalues(replicateControls) do
					if value == controlsController then
						upvalueIndex, originalValue = index, value
						break
					end
					-- Some executor/module-cache combinations expose a second
					-- table identity for the controller capture. Only accept a
					-- fallback that demonstrably has the ControlsController
					-- CurrentControls field with a recognized platform value.
					if compatibleIndex == nil and type(value) == "table" then
						local currentControls
						local readOk = pcall(function()
							currentControls = value.CurrentControls
						end)
						if readOk and (currentControls == "MouseKeyboard"
							or currentControls == "Touch" or currentControls == "Gamepad"
							or currentControls == "VR") then
							compatibleIndex, compatibleValue = index, value
						end
					end
				end
			end)
			assert(scanOk, "Could not enumerate _ReplicateControls upvalues: " .. tostring(scanError))
			if upvalueIndex == nil then
				upvalueIndex, originalValue = compatibleIndex, compatibleValue
			end
			assert(upvalueIndex ~= nil and type(originalValue) == "table",
				"Could not identify the ControlsController capture in _ReplicateControls (no exact module match or compatible CurrentControls table)")
			-- Preserve the exact platform active before spoofing, independently of
			-- any later control replication performed while the proxy is installed.
			-- Capture the real platform once for this script execution. Never
			-- refresh this value when configs load or the spoof toggle changes.
			if deviceSpoofOriginalPlatform == nil then
				deviceSpoofOriginalPlatform = originalValue.CurrentControls
				local platformName = tostring(deviceSpoofOriginalPlatform)
				for _, platform in ipairs(DEVICE_SPOOF_PLATFORMS) do
					if platform.value == deviceSpoofOriginalPlatform then
						platformName = platform.name
						break
					end
				end
				print("[SUITE] Original device: " .. platformName .. " (" .. tostring(deviceSpoofOriginalPlatform) .. ")")
			end
			local originalControlsPlatform = deviceSpoofOriginalPlatform
			local spoofedControls = setmetatable({}, {
				__index = function(_, key)
					if key == "CurrentControls" then
						if state.world.deviceSpoofEnabled then
							local platform = DEVICE_SPOOF_PLATFORMS[state.world.deviceSpoofType]
							if platform then return platform.value end
						end
						return originalControlsPlatform
					end
					return originalValue[key]
				end,
			})
			-- Executor implementations differ: some return the upvalue name,
			-- while others return nil even when the assignment succeeds.
			-- Verify the actual captured value instead of treating the return
			-- value as the success signal.
			local setupOk, setupError = pcall(debug.setupvalue, replicateControls, upvalueIndex, spoofedControls)
			assert(setupOk, "Could not write ControlsController upvalue: " .. tostring(setupError))
			local verifyOk, verifyError = pcall(function()
				local foundReplacement = false
				for index, value in debug.getupvalues(replicateControls) do
					if index == upvalueIndex and value == spoofedControls then
						foundReplacement = true
						break
					end
				end
				assert(foundReplacement, "executor did not retain the replacement upvalue")
			end)
			assert(verifyOk, "Could not verify ControlsController upvalue replacement: " .. tostring(verifyError))
			deviceSpoofReplicate = function()
				-- Kicia invokes _ReplicateControls through its identity wrapper
				-- (thread identity 2). A plain call from the executor thread can
				-- fail permission checks and make the toggle appear inert.
				local getIdentity = getthreadidentity or getidentity
				local setIdentity = setthreadidentity or setidentity
				local oldIdentity
				if type(getIdentity) == "function" then
					pcall(function() oldIdentity = getIdentity() end)
				end
				if type(setIdentity) == "function" then
					local identityOk, identityError = pcall(setIdentity, 2)
					assert(identityOk, "Could not set Kicia control replication identity: " .. tostring(identityError))
				end
				local callOk, callError = pcall(replicateControls, fighterController)
				if type(setIdentity) == "function" and oldIdentity ~= nil then
					pcall(setIdentity, oldIdentity)
				end
				assert(callOk, "FighterController._ReplicateControls failed: " .. tostring(callError))
			end
			deviceSpoofRestore = function()
				-- Restore the original controller object only when the suite unloads.
				local restoreOk, restoreError = pcall(debug.setupvalue, replicateControls, upvalueIndex, originalValue)
				assert(restoreOk, "Could not restore ControlsController upvalue: " .. tostring(restoreError))
				pcall(function() originalValue.CurrentControls = originalControlsPlatform end)
				if deviceSpoofReplicate then
					pcall(deviceSpoofReplicate)
				else
					pcall(replicateControls, fighterController)
				end
			end
		end

		-- Off means "present the platform captured at startup", not "remove
		-- the hook". Keep the proxy installed across config changes.
		-- The hook must be followed by a real replication pass; swapping the
		-- captured table alone does not update the active fighter controls.
		assert(type(deviceSpoofReplicate) == "function", "Control replication callback was not initialized")
		deviceSpoofReplicate()
	end)

	if not ok then
		if deviceSpoofRestore then pcall(deviceSpoofRestore) end
		deviceSpoofRestore = nil
		deviceSpoofReplicate = nil
		deviceSpoofOriginalPlatform = nil
		state.world.deviceSpoofEnabled = false
		if type(warn) == "function" then
			warn("[SUITE] Device Spoof failed: " .. tostring(err))
		end
		return false, tostring(err)
	end
	return true
end

-- Explicitly remove the persistent proxy only when the suite itself unloads.
restoreDeviceSpoofHook = function()
	if deviceSpoofRestore then
		local restoreOk, restoreError = pcall(deviceSpoofRestore)
		deviceSpoofRestore = nil
		deviceSpoofReplicate = nil
		if not restoreOk then
			warn("[SUITE] Device Spoof cleanup failed: " .. tostring(restoreError))
		end
	end
end

-- Capture and log the real platform once during startup. The proxy remains
-- installed even while the feature is off, so config loads always resolve to
-- this immutable startup platform instead of the last spoofed value.
do
	local captured, captureError = setDeviceSpoofEnabled(false)
	if not captured then
		warn("[SUITE] Could not capture original device: " .. tostring(captureError))
	end
end

-- Reconcile again after a respawn, when the active fighter state is rebuilt.
connect(LocalPlayer.CharacterAdded, function()
	task.delay(1, function()
		if state.world.deviceSpoofEnabled then
			local ok = setDeviceSpoofEnabled(true)
			if not ok then state.world.deviceSpoofEnabled = false end
		end
	end)
end)

---------------------------------------------------------------------------

makeTab("Combat")
makeTab("Visuals")
makeTab("World")
makeTab("Misc")
makeTab("Player")
makeTab("Settings")

local combatPage = makePage("Combat")
local visualsPage = makePage("Visuals")
local worldPage = makePage("World")
local deviceSpoofPage = makePage("Misc")
local playerPage = makePage("Player")
local settingsPage = makePage("Settings")

local playerMovementContent = Instance.new("Frame")
playerMovementContent.Size = UDim2.new(1, 0, 0, 0)
playerMovementContent.AutomaticSize = Enum.AutomaticSize.Y
playerMovementContent.BackgroundTransparency = 1
playerMovementContent.LayoutOrder = nextOrder(playerPage)
playerMovementContent.Parent = playerPage
addList(playerMovementContent, 10)

local function makeSubtabGroup(parent, names, defaultName)
	-- Keep the subtab navigation outside the ScrollingFrame so it stays pinned
	-- while the page contents move underneath it.
	local bar = Instance.new("Frame")
	bar.Name = "PinnedSubtabBar"
	bar.Size = UDim2.new(1, 0, 0, 36)
	bar.Position = UDim2.new(0, 0, 0, -6)
	bar.BackgroundTransparency = 1
	bar.BorderSizePixel = 0
	bar.Visible = parent.Visible
	bar.ZIndex = 10
	bar.Parent = parent.Parent
	parent.Position = UDim2.new(0, 0, 0, 42)
	parent.Size = UDim2.new(1, 0, 1, -42)
	fixedPageBars[parent] = bar
	local layout = Instance.new("UIListLayout")
	layout.FillDirection = Enum.FillDirection.Horizontal
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Padding = UDim.new(0, 7)
	layout.VerticalAlignment = Enum.VerticalAlignment.Center
	layout.Parent = bar
	local containers, buttons = {}, {}
	for index, name in ipairs(names) do
		local container = Instance.new("Frame")
		container.Name = name .. "Content"
		container.Size = UDim2.new(1, 0, 0, 0)
		container.AutomaticSize = Enum.AutomaticSize.Y
		container.BackgroundTransparency = 1
		container.Visible = name == defaultName
		container.LayoutOrder = index
		container.Parent = parent
		addList(container, 10)
		containers[name] = container
		local button = Instance.new("TextButton")
		button.Name = name .. "Tab"
		button.Size = UDim2.new(0, 0, 1, 0)
		button.AutomaticSize = Enum.AutomaticSize.X
		button.BackgroundTransparency = 1
		button.BorderSizePixel = 0
		button.AutoButtonColor = false
		button.Font = Enum.Font.GothamSemibold
		button.TextSize = 13
		button.ZIndex = 11
		button.Text = name
		button.TextXAlignment = Enum.TextXAlignment.Left
		button.TextColor3 = theme.SubText
		button.LayoutOrder = index
		button.Parent = bar
		local subtabPadding = Instance.new("UIPadding")
		subtabPadding.PaddingLeft = UDim.new(0, 7)
		subtabPadding.PaddingRight = UDim.new(0, 7)
		subtabPadding.Parent = button
		local underline = Instance.new("Frame")
		underline.Name = "ActiveUnderline"
		underline.AnchorPoint = Vector2.new(0.5, 1)
		underline.Position = UDim2.new(0.5, 0, 1, -1)
		underline.Size = UDim2.fromOffset(50, 2)
		underline.BorderSizePixel = 0
		underline.Visible = name == defaultName
		underline.ZIndex = 12
		underline.Parent = button
		bindTheme(underline, "BackgroundColor3", "Accent")
		buttons[name] = button
		button.MouseButton1Click:Connect(function()
			for tabName, frame in pairs(containers) do
				local selected = tabName == name
				frame.Visible = selected
				if selected then
					frame.Position = UDim2.new(0, 0, 0, 4)
					TweenService:Create(frame, TweenInfo.new(0.16, Enum.EasingStyle.Quart, Enum.EasingDirection.Out), {
						Position = UDim2.new(0, 0, 0, 0)
					}):Play()
				end
			end
			refreshAll()
		end)
		button.MouseEnter:Connect(function()
			if not containers[name].Visible then
				TweenService:Create(button, TweenInfo.new(0.12, Enum.EasingStyle.Quad, Enum.EasingDirection.Out), { TextColor3 = theme.Text }):Play()
			end
		end)
		button.MouseLeave:Connect(function()
			if not containers[name].Visible then
				TweenService:Create(button, TweenInfo.new(0.16, Enum.EasingStyle.Quad, Enum.EasingDirection.Out), { TextColor3 = theme.SubText }):Play()
			end
		end)
		table.insert(refreshers, function()
			local selected = containers[name].Visible
			button.BackgroundTransparency = 1
			button.TextColor3 = selected and theme.Text or theme.SubText
			local underline = button:FindFirstChild("ActiveUnderline")
			if underline then underline.Visible = selected end
		end)
	end
	for name, button in pairs(buttons) do
		local selected = name == defaultName
		button.BackgroundColor3 = selected and theme.Element or theme.Panel
		button.TextColor3 = selected and theme.Accent or theme.SubText
	end
	return containers
end

local combatSubtabs = makeSubtabGroup(combatPage, {"Targeting", "Rage"}, "Targeting")
local visualsSubtabs = makeSubtabGroup(visualsPage, {"Overlays", "Weapons"}, "Overlays")
local worldEnvironmentContent = worldPage
local deviceSpoofContent = deviceSpoofPage

-- Misc: knife modifiers
do
	local section = makeSection(deviceSpoofContent, "KNIFE")
	addToggle(section, "Always Backstab", function() return state.alwaysBackstab.enabled end, function(v)
		state.alwaysBackstab.enabled = v
	end)
	addToggle(section, "Hitbox expander", function() return state.extendMeleeRange.enabled end, function(v)
		state.extendMeleeRange.enabled = v
		if extendMeleeRangeSlider then extendMeleeRangeSlider.Visible = v end
	end)
	extendMeleeRangeSlider = addSlider(section, "Range", 5, 50, function() return state.extendMeleeRange.range end, function(v)
		state.extendMeleeRange.range = math.clamp(tonumber(v) or 10, 5, 50)
	end, " studs", 1)
	extendMeleeRangeSlider.Visible = state.extendMeleeRange.enabled
end
local combatTargetingContent = combatSubtabs.Targeting
local ragePage = combatSubtabs.Rage
local visualsOverlayContent = visualsSubtabs.Overlays
local playerWeaponsContent = visualsSubtabs.Weapons

-- Combat: Aimbot
do
	local section = makeSection(combatTargetingContent, "Aimbot")
	addToggle(section, "Enabled", function() return state.combat.enabled end, function(v)
		state.combat.enabled = v
		resetBind(state.combat.bind)
	end)
	addKeybind(section, "Aimbot key", state.combat.bind)
	addToggle(section, "Sticky aim", function() return state.combat.stickyAim end, function(v)
		state.combat.stickyAim = v
		if not v then combatTargetPlayer = nil end
	end)
	addSlider(section, "Smoothness (%)", 0, 100, function() return state.combat.smoothness end, function(v) state.combat.smoothness = v end, "%")
	addDropdown(section, "Target part", TARGET_PARTS, function() return state.combat.targetPartIndex end, function(i) state.combat.targetPartIndex = i end)
	addToggle(section, "Team check", function() return state.combat.teamCheck end, function(v) state.combat.teamCheck = v end)
	addToggle(section, "Wall check", function() return state.combat.wallCheck end, function(v) state.combat.wallCheck = v end)
	addToggle(section, "Show FOV circle", function() return state.combat.fovEnabled end, function(v) state.combat.fovEnabled = v end, "fovAim")
	addSlider(section, "FOV radius (px)", 20, 800, function() return state.combat.fovRadius end, function(v) state.combat.fovRadius = v end)
end

-- Combat: Triggerbot
do
	local section = makeSection(combatTargetingContent, "Triggerbot")
	addToggle(section, "Enabled", function() return state.combat.triggerbotEnabled end, function(v)
		state.combat.triggerbotEnabled = v
		triggerbotLastTarget = nil
		triggerbotPendingTarget = nil
		triggerbotPendingSince = nil
		if not v then triggerbotReset() end
	end)
	addKeybind(section, "Triggerbot key", state.combat.triggerbotBind)
	addToggle(section, "Team check", function() return state.combat.triggerbotTeamCheck end, function(v) state.combat.triggerbotTeamCheck = v end)
	addToggle(section, "Wall check", function() return state.combat.triggerbotWallCheck end, function(v) state.combat.triggerbotWallCheck = v end)
	addToggle(section, "Scope check", function() return state.combat.triggerbotScopeCheck end, function(v) state.combat.triggerbotScopeCheck = v end)
	addSlider(section, "Reaction time (ms)", 0, 500, function() return state.combat.triggerbotReactionTimeMs end, function(v)
		state.combat.triggerbotReactionTimeMs = math.floor(v + 0.5)
	end, "ms", 1, function(v) return tostring(math.floor(v + 0.5)) .. "ms" end)
end

-- Combat: Silent aim
do
	local section = makeSection(combatTargetingContent, "Silent aim")
	addToggle(section, "Enabled", function() return state.silent.enabled end, function(v)
		state.silent.enabled = v
		resetBind(state.silent.bind)
		if v then
			ensureSilentHooks()
		end
	end)
	addKeybind(section, "Silent aim key", state.silent.bind)
	addToggle(section, "Sticky aim", function() return state.silent.stickyAim end, function(v)
		state.silent.stickyAim = v
		if not v then silentTargetPlayer = nil end
	end)
	addDropdown(section, "Target part", TARGET_PARTS, function() return state.silent.targetPartIndex end, function(i) state.silent.targetPartIndex = i end)
	addToggle(section, "Team check", function() return state.silent.teamCheck end, function(v) state.silent.teamCheck = v end)
	addToggle(section, "Wall check", function() return state.silent.wallCheck end, function(v) state.silent.wallCheck = v end)
	addToggle(section, "Show FOV circle", function() return state.silent.fovEnabled end, function(v) state.silent.fovEnabled = v end, "fovSilent")
	addSlider(section, "FOV radius (px)", 20, 800, function() return state.silent.fovRadius end, function(v) state.silent.fovRadius = v end)
end

-- Rage: Ragebot
do
	local section = makeSection(ragePage, "RAGEBOT")
	-- Shared setters are the single source of truth for both UI interaction and config loading.
	-- Applying a config calls these same handlers in UI order instead of bulk-merging Ragebot state.
	state.ragebot._configSetters = {
		enabled = function(v) state.ragebot.enabled = v == true end,
		statusEnabled = function(v) state.ragebot.statusEnabled = v == true end,
		adapt = function(v)
			state.ragebot.adapt = v == true
			state.ragebot._adaptLastAttackState = nil
			state.ragebot._adaptCurrentAttackStartedAt = nil
			state.ragebot._adaptAttackStarts = {}
			state.ragebot._adaptAttackDurations = {}
			state.ragebot._adaptAttackReady = false
			state.ragebot._adaptVulnerableUntil = 0
			state.ragebot._ragebotPhase = "hide"
			state.ragebot._ragebotPhaseEndsAt = os.clock() + (state.ragebot.adapt and math.random(493, 2101) or math.clamp(tonumber(state.ragebot.hideIntervalMs) or 0, 0, 5000)) / 1000
			state.ragebot.ragebotSetClickSpam(false)
		end,
		hideIntervalMs = function(v) state.ragebot.hideIntervalMs = math.clamp(tonumber(v) or 0, 0, 5000) end,
		attackIntervalMs = function(v) state.ragebot.attackIntervalMs = math.clamp(tonumber(v) or 80, 0, 5000) end,
		shootAutomatically = function(v) state.ragebot.shootAutomatically = v == true end,
		hideDuringAttack = function(v)
			state.ragebot.hideDuringAttack = v == true
			if v == true then state.ragebot.knifeBackstab = false end
		end,
		knifeBackstab = function(v)
			state.ragebot.knifeBackstab = v == true
			if v == true then state.ragebot.hideDuringAttack = false end
		end,
		voidhide = function(v) state.ragebot.voidhide = v == true end,
		distanceFromPlayer = function(v) state.ragebot.distanceFromPlayer = math.clamp(tonumber(v) or 0, -10, 30) end,
		maxDistanceEnabled = function(v) state.ragebot.maxDistanceEnabled = v == true end,
		maxDistance = function(v) state.ragebot.maxDistance = math.clamp(tonumber(v) or 1000, 0, 10000) end,
	}
	addToggle(section, "Enabled", function() return state.ragebot.enabled end, state.ragebot._configSetters.enabled)
	addKeybind(section, "Keybind", state.ragebot.bind)
	addToggle(section, "Status", function() return state.ragebot.statusEnabled end, state.ragebot._configSetters.statusEnabled)
	addToggle(section, "Auto interval", function() return state.ragebot.adapt end, state.ragebot._configSetters.adapt)
	addSlider(section, "Hide interval (ms)", 0, 5000, function() return state.ragebot.hideIntervalMs end, state.ragebot._configSetters.hideIntervalMs, " ms", nil, nil, function() return not state.ragebot.adapt end)
	addSlider(section, "Attack interval (ms)", 0, 5000, function() return state.ragebot.attackIntervalMs end, state.ragebot._configSetters.attackIntervalMs, " ms", nil, nil, function() return not state.ragebot.adapt end)
	addToggle(section, "Shoot automatically", function() return state.ragebot.shootAutomatically end, state.ragebot._configSetters.shootAutomatically)
	local hideDuringAttackRow = addToggle(section, "Hide during attack", function() return state.ragebot.hideDuringAttack end, state.ragebot._configSetters.hideDuringAttack)
	local knifeBackstabRow = addToggle(section, "Knife", function() return state.ragebot.knifeBackstab end, state.ragebot._configSetters.knifeBackstab)
	addToggle(section, "Voidhide", function() return state.ragebot.voidhide end, state.ragebot._configSetters.voidhide)
	local distanceSlider = addSlider(section, "Distance from player (studs)", -10, 30, function() return state.ragebot.distanceFromPlayer end, state.ragebot._configSetters.distanceFromPlayer, " studs", 0.1)
	local maxDistanceToggle = addToggle(section, "Limit enemy distance", function() return state.ragebot.maxDistanceEnabled end, state.ragebot._configSetters.maxDistanceEnabled)
	local maxDistanceSlider = addSlider(section, "Max enemy distance (studs)", 0, 10000, function() return state.ragebot.maxDistance end, state.ragebot._configSetters.maxDistance, "", 1, nil, true)
	local function refreshRagebotModeControls()
		hideDuringAttackRow.Visible = not state.ragebot.knifeBackstab
		knifeBackstabRow.Visible = not state.ragebot.hideDuringAttack
		distanceSlider.Visible = not state.ragebot.hideDuringAttack and not state.ragebot.knifeBackstab
		maxDistanceToggle.Visible = true
		maxDistanceSlider.Visible = state.ragebot.maxDistanceEnabled
	end
	table.insert(refreshers, refreshRagebotModeControls)
	refreshRagebotModeControls()
end

-- Rage: Rapid fire (kept at the bottom of the Rage page)
do
	local section = makeSection(ragePage, "RAPID FIRE")
	addToggle(section, "Enabled", function() return state.rapidFire.enabled end, function(v) state.rapidFire.enabled = v end)
	addSlider(section, "Interval (ms)", 10, 100, function() return state.rapidFire.intervalMs end, function(v) state.rapidFire.intervalMs = v end, "ms")
end

-- ESP overlays
do
	local section = makeSection(visualsOverlayContent, "ESP")
	if not HAS_DRAWING then
		addNote(section, "This executor does not expose the Drawing library, so ESP is disabled.", 30)
	end
	addToggle(section, "ESP enabled", function() return state.visuals.espEnabled end, function(v) state.visuals.espEnabled = v end)
	addToggle(section, "Box", function() return state.visuals.box end, function(v) state.visuals.box = v end, "box")
	addToggle(section, "Skeleton", function() return state.visuals.skeleton end, function(v) state.visuals.skeleton = v end, "skeleton")
	addToggle(section, "Health bar", function() return state.visuals.healthBar end, function(v) state.visuals.healthBar = v end, {"healthBar", "healthBarBack"})
	addToggle(section, "Name tag", function() return state.visuals.nameTag end, function(v) state.visuals.nameTag = v end, "nameTag")
	addToggle(section, "Distance", function() return state.visuals.distance end, function(v) state.visuals.distance = v end, "distance")
	addToggle(section, "Tracer", function() return state.visuals.tracer end, function(v) state.visuals.tracer = v end, "tracer")
	addToggle(section, "Chams (Highlight)", function() return state.visuals.chams end, function(v)
		state.visuals.chams = v
		refreshChams()
	end, {"chamsFill", "chamsOutline"})
	addToggle(section, "Team check", function() return state.visuals.teamCheck end, function(v)
		state.visuals.teamCheck = v
		refreshChams()
	end)
	addSlider(section, "Max ESP distance (studs)", 100, 5000, function() return state.visuals.maxDistance end, function(v) state.visuals.maxDistance = v end)

end

-- World
do
	local ambience = makeSection(worldEnvironmentContent, "Ambience")
	addToggle(ambience, "Ambience override", function() return state.world.ambienceEnabled end, function(v) state.world.ambienceEnabled = v end, "worldAmbience")
	addSlider(ambience, "Ambience strength (%)", 0, 100, function() return state.world.ambienceStrength end, function(v) state.world.ambienceStrength = v end, "%")
	local exposure = makeSection(worldEnvironmentContent, "Exposure")
	addToggle(exposure, "Exposure", function() return state.world.exposureEnabled end, function(v) state.world.exposureEnabled = v end)
	addSlider(exposure, "Exposure level (x)", 0.5, 2, function() return state.world.exposure end, function(v) state.world.exposure = v end, "x", 0.1, function(v) return string.format("%.1fx", v) end)
	local weather = makeSection(worldEnvironmentContent, "Weather")
	addToggle(weather, "Snow", function() return state.world.snowEnabled end, function(v) state.world.snowEnabled = v end)
	addSlider(weather, "Snow amount (%)", 0, 100, function() return state.world.snowAmount end, function(v) state.world.snowAmount = v end, "%")
	addToggle(weather, "Rain", function() return state.world.rainEnabled end, function(v) state.world.rainEnabled = v end)
	addSlider(weather, "Rain amount (%)", 0, 100, function() return state.world.rainAmount end, function(v) state.world.rainAmount = v end, "%")
	local fog = makeSection(worldEnvironmentContent, "Fog")
	addToggle(fog, "Fog", function() return state.world.fogEnabled end, function(v) state.world.fogEnabled = v end)
	addSlider(fog, "Fog intensity (%)", 0, 100, function() return state.world.fogIntensity end, function(v) state.world.fogIntensity = v end, "%")
end


-- Device Spoof: dedicated top-level page.
do
	local section = makeSection(deviceSpoofContent, "Device Spoof")
	addToggle(section, "Enabled", function() return state.world.deviceSpoofEnabled end, function(v)
		state.world.deviceSpoofEnabled = v
		local ok, err = setDeviceSpoofEnabled(v)
		if not ok then
			state.world.deviceSpoofEnabled = false
			if type(warn) == "function" then warn("[SUITE] Device Spoof toggle: " .. tostring(err)) end
		end
	end)
	addDynamicDropdown(section, "Presented platform", function()
		return {"Desktop", "Mobile", "Console", "VR"}
	end, function()
		return ({"Desktop", "Mobile", "Console", "VR"})[state.world.deviceSpoofType]
	end, function(value)
		for index, name in ipairs({"Desktop", "Mobile", "Console", "VR"}) do
			if name == value then
				state.world.deviceSpoofType = index
				if state.world.deviceSpoofEnabled then
					local ok = setDeviceSpoofEnabled(true)
					if not ok then state.world.deviceSpoofEnabled = false end
				end
				break
			end
		end
	end)
end

-- UI rule: Do not add explanatory grey helper text beneath features. Keep the interface limited to feature names and controls.
-- Player
 do
	local section = makeSection(playerMovementContent, "Fly")
	addToggle(section, "Enabled", function() return state.movement.enabled end, function(v)
		state.movement.enabled = v
		resetBind(state.movement.bind)
		if not v and stopFlight then stopFlight() end
	end)
	addKeybind(section, "Fly key", state.movement.bind)
	addSlider(section, "Fly speed (studs/s)", 10, 180, function() return state.movement.speed end, function(v) state.movement.speed = v end)
	addSlider(section, "Smoothness (%)", 1, 100, function() return 101 - state.movement.responsiveness end, function(v) state.movement.responsiveness = 101 - v end)
	-- No grey instructional/helper text beneath Fly (see the UI rule above).
end

do
	local section = makeSection(playerMovementContent, "WALKSPEED")
	addToggle(section, "Enabled", function() return state.movement.walkSpeedEnabled end, function(v)
		state.movement.walkSpeedEnabled = v
		resetBind(state.movement.walkSpeedBind)
	end)
	addKeybind(section, "Walkspeed key", state.movement.walkSpeedBind)
	addSlider(section, "Multiplier (x)", 1, 5,
		function() return state.movement.walkSpeedMultiplier end,
		function(v) state.movement.walkSpeedMultiplier = v end,
		"x", 0.1)
end

do
	local section = makeSection(playerMovementContent, "SLIDE MULTIPLIER")
	addToggle(section, "Enabled", function() return state.movement.slideEnabled end, function(v)
		state.movement.slideEnabled = v
		resetBind(state.movement.slideBind)
	end)
	addKeybind(section, "Slide key", state.movement.slideBind)
	addSlider(section, "Multiplier (x)", 1, 5,
		function() return state.movement.slideMultiplier end,
		function(v) state.movement.slideMultiplier = v end,
		"x", 0.1)
end

do
	local section = makeSection(playerMovementContent, "NOCLIP")
	addToggle(section, "Enabled", function() return state.movement.noclipEnabled end, function(v)
		state.movement.noclipEnabled = v
		resetBind(state.movement.noclipBind)
		if not v and restoreNoclipParts then
			local restored = restoreNoclipParts()
			
		end
	end)
	addKeybind(section, "Noclip key", state.movement.noclipBind)
end



-- Legacy loader compatibility markers: SKIN CHANGER and WRAP CHANGER.
-- Visuals > Weapons cosmetics
do
	-- Catalog discovery can traverse large asset trees and executor GC state.
	-- Run it after the UI is visible, in the background startup worker below.

	local skinSection = makeSection(playerWeaponsContent, "WEAPON SKINS")
	addNote(skinSection, "Pick a weapon, then a skin. Each weapon remembers its own choice.", 34)
	local skinStatus = addNote(skinSection, weaponChanger.skinStatus, 36)
	local function refreshSkinStatus()
		skinStatus.Text = weaponChanger.skinStatus
	end
	local function autoApplySelectedSkin()
		local weaponName, skinName = weaponChanger.selectedWeapon, weaponChanger.selectedSkin
		if weaponName == "" or skinName == "" then
			weaponChanger.skinStatus = "Waiting for weapon and skin assets..."
		else
			weaponChanger.selectedSkins[weaponName] = skinName
			local ok, result = pcall(weaponApplySkin, weaponName, skinName)
			if not ok then
				weaponChanger.skinStatus = "Apply error: " .. tostring(result)
			elseif result then
				weaponChanger.skinStatus = skinName .. " applied to " .. weaponName
			end
		end
		refreshSkinStatus()
	end

	addDynamicDropdown(skinSection, "WEAPON", function()
		return weaponChanger.weapons
	end, function()
		return weaponChanger.selectedWeapon
	end, function(value)
		weaponChanger.selectedWeapon = value
		local remembered = weaponChanger.selectedSkins[value]
		local choices = weaponChanger.skinsByWeapon[value] or {}
		if remembered then
			weaponChanger.selectedSkin = remembered
		elseif not table.find(choices, weaponChanger.selectedSkin) then
			weaponChanger.selectedSkin = choices[1] or ""
		end
		refreshAll()
		autoApplySelectedSkin()
		local saved, message = saveWeaponConfig()
		if not saved then weaponChanger.skinStatus ..= " • " .. tostring(message); refreshSkinStatus() end
	end)

	addDynamicDropdown(skinSection, "SKIN", function()
		return weaponChanger.skinsByWeapon[weaponChanger.selectedWeapon] or {}
	end, function()
		return weaponChanger.selectedSkin
	end, function(value)
		weaponChanger.selectedSkin = value
		if weaponChanger.selectedWeapon ~= "" then
			weaponChanger.selectedSkins[weaponChanger.selectedWeapon] = value
		end
		autoApplySelectedSkin()
		local saved, message = saveWeaponConfig()
		if not saved then weaponChanger.skinStatus ..= " • " .. tostring(message); refreshSkinStatus() end
	end)

	addButton(skinSection, "RESTORE THIS WEAPON", false, function()
		local weaponName = weaponChanger.selectedWeapon
		local restored = weaponRestoreSkin(weaponName)
		weaponChanger.skinStatus = restored and ("Restored " .. weaponName) or ("No active skin on " .. weaponName)
		refreshSkinStatus()
	end)
	addButton(skinSection, "RESTORE ALL WEAPONS", true, function()
		weaponRestoreAllSkins()
		weaponChanger.skinStatus = "All active weapon skins restored"
		refreshSkinStatus()
	end)

	local wrapSection = makeSection(playerWeaponsContent, "WRAP REPLACEMENT")
	addNote(wrapSection, "Choose a source wrap and a replacement. Both choices are saved separately from suite settings.", 34)
	local wrapStatus = addNote(wrapSection, weaponChanger.wrapStatus, 36)
	local function refreshWrapStatus()
		wrapStatus.Text = weaponChanger.wrapStatus
	end
	local function autoApplyWrap()
		local fromName, toName = weaponChanger.selectedWrapFrom, weaponChanger.selectedWrapTo
		if fromName == "" or toName == "" then
			weaponChanger.wrapStatus = "Choose both wraps to apply the replacement automatically."
			refreshWrapStatus()
			return
		end
		if fromName == toName then
			weaponChanger.wrapStatus = "Choose two different wraps."
			refreshWrapStatus()
			return
		end
		local ok, result = pcall(weaponApplyWrap, fromName, toName)
		if not ok then
			weaponChanger.wrapStatus = "Apply error: " .. tostring(result)
		elseif result then
			local saved, message = saveWeaponConfig()
			if not saved then weaponChanger.wrapStatus ..= " • " .. tostring(message) end
		end
		refreshWrapStatus()
	end
	addDynamicDropdown(wrapSection, "REPLACE THIS WRAP", function()
		return weaponChanger.wraps
	end, function()
		return weaponChanger.selectedWrapFrom
	end, function(value)
		weaponChanger.selectedWrapFrom = value
		autoApplyWrap()
	end)
	addDynamicDropdown(wrapSection, "WITH THIS WRAP", function()
		return weaponChanger.wraps
	end, function()
		return weaponChanger.selectedWrapTo
	end, function(value)
		weaponChanger.selectedWrapTo = value
		autoApplyWrap()
	end)
	addButton(wrapSection, "REMOVE SELECTED WRAP PAIR", false, function()
		local fromName = weaponChanger.selectedWrapFrom
		local restored = weaponRestoreWrap(fromName)
		local saved, message = saveWeaponConfig()
		weaponChanger.wrapStatus = restored and ("Removed replacement for " .. fromName) or ("No active replacement for " .. fromName)
		if not saved then weaponChanger.wrapStatus ..= " • " .. tostring(message) end
		refreshWrapStatus()
	end)
	addButton(wrapSection, "RESTORE ALL WRAP PAIRS", false, function()
		local restored = weaponRestoreAllWraps()
		local saved, message = saveWeaponConfig()
		weaponChanger.wrapStatus = restored and "All wrap replacements restored" or "No active wrap replacements"
		if not saved then weaponChanger.wrapStatus ..= " • " .. tostring(message) end
		refreshWrapStatus()
	end)

	local loadoutSection = makeSection(playerWeaponsContent, "LOADOUT")
	local loadoutStatus = addNote(loadoutSection, "A separate weapon_loadout.json stores all skin picks and both wrap selections. Changes auto-save.", 42)
	addButton(loadoutSection, "SAVE SKINS + WRAPS", false, function()
		local _, message = saveWeaponConfig()
		loadoutStatus.Text = message
	end)
	addButton(loadoutSection, "RELOAD SAVED PICKS", false, function()
		loadoutStatus.Text = "Reloading saved picks..."
		task.spawn(function()
			local ok, message = pcall(loadWeaponConfig, true)
			loadoutStatus.Text = ok and tostring(message) or ("Reload failed: " .. tostring(message))
			refreshSkinStatus()
			refreshWrapStatus()
			refreshAll()
		end)
	end)
	addButton(loadoutSection, "RESCAN NOW", false, function()
		loadoutStatus.Text = "Rescanning assets..."
		task.spawn(function()
			local ok, err = pcall(weaponChangerRescan)
			if not ok then weaponChanger.skinStatus = "Rescan failed: " .. tostring(err) end
			loadoutStatus.Text = ok and "Rescan complete." or ("Rescan failed: " .. tostring(err))
			refreshSkinStatus()
			refreshWrapStatus()
			refreshAll()
		end)
	end)

	weaponChanger.weaponRefreshUi = function()
		refreshSkinStatus()
		refreshWrapStatus()
	end
end


-- Keep weapon discovery completely out of the startup path. The ViewModels
-- tree and executor GC can be very large; scanning them during intro/loading
-- causes avoidable client stalls. Discovery now happens only after an explicit
-- RESCAN NOW or RELOAD SAVED PICKS action.
weaponChanger._initialScanComplete = true
task.spawn(function()
	if type(readfile) == "function" then weaponEnsureConfigFolder() end
	if weaponChanger.weaponRefreshUi then pcall(weaponChanger.weaponRefreshUi) end
end)

-- Settings
do
	local themeNames = {}
	for _, t in ipairs(THEMES) do
		table.insert(themeNames, t.Name)
	end

	local interface = makeSection(settingsPage, "Interface")
	addNote(interface, "Choose the key or mouse button used to show or hide the suite.", 30)

	-- Match the compact key chip used by the Aimbot/Silent Aim bind rows.
	local menuBindRow = Instance.new("Frame")
	menuBindRow.Size = UDim2.new(1, 0, 0, 30)
	menuBindRow.BackgroundTransparency = 1
	menuBindRow.LayoutOrder = nextOrder(interface)
	menuBindRow.Parent = interface

	local menuBindLabel = makeLabel(menuBindRow, "Toggle UI key", 13, false, "Text")
	menuBindLabel.Size = UDim2.new(1, -130, 0, 24)

	menuKeyButton = Instance.new("TextButton")
	menuKeyButton.Size = UDim2.fromOffset(120, 24)
	menuKeyButton.Position = UDim2.new(1, -120, 0, 0)
	menuKeyButton.AutoButtonColor = false
	menuKeyButton.BorderSizePixel = 0
	menuKeyButton.Font = Enum.Font.GothamBold
	menuKeyButton.TextSize = 12
	menuKeyButton.Parent = menuBindRow
	bindTheme(menuKeyButton, "BackgroundColor3", "Element")
	bindTheme(menuKeyButton, "TextColor3", "Text")
	addCorner(menuKeyButton, 6)

	local function inputDisplayName(value)
		return value.Name
	end

	local function refreshMenuKeyButton()
		menuKeyButton.Text = (capturingMenuKey and "press a key..." or inputDisplayName(MENU_KEY))
	end
	menuKeyButton.MouseButton1Click:Connect(function()
		capturingMenuKey = true
		refreshMenuKeyButton()
	end)
	refreshMenuKeyButton()

	local appearance = makeSection(settingsPage, "Appearance")
	addCycle(appearance, "Theme", themeNames, function() return state.settings.themeIndex end, function(i)
		state.settings.themeIndex = i
		applyTheme()
	end)

	local configs = makeSection(settingsPage, "Configs")
	if not HAS_FS then
		addNote(configs, "This executor has no file functions, so configs cannot be saved to disk.", 30)
	end

	local nameHolder = Instance.new("Frame")
	nameHolder.Size = UDim2.new(1, 0, 0, 28)
	nameHolder.BorderSizePixel = 0
	nameHolder.LayoutOrder = nextOrder(configs)
	nameHolder.Parent = configs
	bindTheme(nameHolder, "BackgroundColor3", "Element")
	addCorner(nameHolder, 6)

	local nameBox = Instance.new("TextBox")
	nameBox.Size = UDim2.new(1, -20, 1, 0)
	nameBox.Position = UDim2.fromOffset(10, 0)
	nameBox.BackgroundTransparency = 1
	nameBox.Font = Enum.Font.Gotham
	nameBox.TextSize = 13
	nameBox.PlaceholderText = "New config name"
	nameBox.Text = ""
	nameBox.ClearTextOnFocus = false
	nameBox.TextXAlignment = Enum.TextXAlignment.Left
	nameBox.Parent = nameHolder
	bindTheme(nameBox, "TextColor3", "Text")
	bindTheme(nameBox, "PlaceholderColor3", "SubText")

	local statusLabel = addNote(configs, "", 18)

	local autoloadSection

	local autoloadButton = Instance.new("TextButton")
	autoloadButton.Size = UDim2.new(1, 0, 0, 30)
	autoloadButton.BorderSizePixel = 0
	autoloadButton.Font = Enum.Font.Gotham
	autoloadButton.TextSize = 12
	autoloadButton.TextXAlignment = Enum.TextXAlignment.Left
	autoloadButton.Text = "  " .. (autoloadConfigName or "None")
	autoloadButton.LayoutOrder = nextOrder(configs)
	autoloadButton.Parent = autoloadSection
	bindTheme(autoloadButton, "BackgroundColor3", "Element")
	bindTheme(autoloadButton, "TextColor3", "Text")
	addCorner(autoloadButton, 6)

	local autoloadOptions = Instance.new("Frame")
	autoloadOptions.Size = UDim2.new(1, 0, 0, 0)
	autoloadOptions.AutomaticSize = Enum.AutomaticSize.Y
	autoloadOptions.BackgroundTransparency = 1
	autoloadOptions.Visible = false
	autoloadOptions.LayoutOrder = nextOrder(configs)
	autoloadOptions.Parent = autoloadSection
	addList(autoloadOptions, 3)

	local function refreshAutoloadDropdown()
		for _, child in ipairs(autoloadOptions:GetChildren()) do
			if child:IsA("TextButton") then child:Destroy() end
		end
		local available = listConfigs()
		local valid = autoloadConfigName == nil
		for _, name in ipairs(available) do
			if name == autoloadConfigName then valid = true end
		end
		if not valid then
			autoloadConfigName = nil
			writeAutoloadConfig(nil)
		end
		autoloadButton.Text = "  " .. (autoloadConfigName or "None") .. "  ▼"
		local options = {"None"}
		for _, name in ipairs(available) do table.insert(options, name) end
		for index, name in ipairs(options) do
			local option = Instance.new("TextButton")
			option.Size = UDim2.new(1, 0, 0, 26)
			option.BorderSizePixel = 0
			option.Font = Enum.Font.Gotham
			option.TextSize = 12
			option.TextXAlignment = Enum.TextXAlignment.Left
			option.Text = "  " .. name
			option.LayoutOrder = index
			option.Parent = autoloadOptions
			bindTheme(option, "BackgroundColor3", "Panel")
			bindTheme(option, "TextColor3", "Text")
			addCorner(option, 5)
			option.MouseButton1Click:Connect(function()
				if name == "None" then
					autoloadConfigName = nil
				else
					autoloadConfigName = name
				end
				writeAutoloadConfig(autoloadConfigName)
				autoloadButton.Text = "  " .. (autoloadConfigName or "None") .. "  ▼"
				autoloadOptions.Visible = false
				statusLabel.Text = autoloadConfigName and ("Autoload set to \"" .. autoloadConfigName .. "\".") or "Autoload disabled."
			end)
		end
	end

	autoloadButton.MouseButton1Click:Connect(function()
		autoloadOptions.Visible = not autoloadOptions.Visible
	end)
	refreshAutoloadDropdown()

	local listHolder = Instance.new("Frame")
	listHolder.Size = UDim2.new(1, 0, 0, 0)
	listHolder.AutomaticSize = Enum.AutomaticSize.Y
	listHolder.BackgroundTransparency = 1

	local function refreshConfigList()
		for _, child in ipairs(listHolder:GetChildren()) do
			if child:IsA("Frame") then child:Destroy() end
		end
		for _, configName in ipairs(listConfigs()) do
			local entry = Instance.new("Frame")
			entry.Size = UDim2.new(1, 0, 0, 30)
			entry.BorderSizePixel = 0
			entry.LayoutOrder = nextOrder(listHolder)
			entry.Parent = listHolder
			bindTheme(entry, "BackgroundColor3", "Element")
			addCorner(entry, 6)

			local nameLabel = makeLabel(entry, configName, 12, false, "Text")
			nameLabel.Size = UDim2.new(1, -214, 1, 0)
			nameLabel.Position = UDim2.fromOffset(10, 0)
			nameLabel.TextTruncate = Enum.TextTruncate.AtEnd

			local renameBox = Instance.new("TextBox")
			renameBox.Size = UDim2.new(1, -214, 1, 0)
			renameBox.Position = UDim2.fromOffset(10, 0)
			renameBox.BackgroundTransparency = 1
			renameBox.Font = Enum.Font.Gotham
			renameBox.TextSize = 12
			renameBox.Text = configName
			renameBox.ClearTextOnFocus = false
			renameBox.TextXAlignment = Enum.TextXAlignment.Left
			renameBox.Visible = false
			renameBox.Parent = entry
			bindTheme(renameBox, "TextColor3", "Text")

			local function makeActionButton(text, width, xOffset, danger)
				local button = Instance.new("TextButton")
				button.Size = UDim2.fromOffset(width, 22)
				button.Position = UDim2.new(1, xOffset, 0.5, -11)
				button.BorderSizePixel = 0
				button.Font = Enum.Font.GothamBold
				button.TextSize = 10
				button.Text = text
				button.TextColor3 = Color3.new(1, 1, 1)
				button.Parent = entry
				if danger then
					button.BackgroundColor3 = Color3.fromRGB(190, 62, 62)
				else
					bindTheme(button, "BackgroundColor3", "Accent")
				end
				addCorner(button, 5)
				return button
			end

			local saveButton = makeActionButton("Save", 39, -207, false)
			local loadButton = makeActionButton("Load", 39, -164, false)
			local deleteButton = makeActionButton("Delete", 48, -121, true)
			local renameButton = makeActionButton("Rename", 57, -68, false)
			local confirmButton = makeActionButton("OK", 30, -93, false)
			local cancelButton = makeActionButton("Cancel", 48, -58, true)
			confirmButton.Visible, cancelButton.Visible = false, false

			local function setRenaming(enabled)
				nameLabel.Visible, renameBox.Visible = not enabled, enabled
				saveButton.Visible, loadButton.Visible = not enabled, not enabled
				deleteButton.Visible, renameButton.Visible = not enabled, not enabled
				confirmButton.Visible, cancelButton.Visible = enabled, enabled
				if enabled then
					renameBox.Text = configName
					renameBox:CaptureFocus()
					renameBox.CursorPosition = #renameBox.Text + 1
				end
			end

			saveButton.MouseButton1Click:Connect(function()
				local callOk, ok, message = pcall(saveConfig, configName)
				if not callOk then
					local errorText = "Unknown save error"
					local stringifyOk, stringified = pcall(tostring, ok)
					if stringifyOk and type(stringified) == "string" then
						errorText = stringified
					end
					statusLabel.Text = "Save failed: " .. errorText
					
					return
				end
				statusLabel.Text = message or (ok and ("Saved \"" .. configName .. "\".") or "Save failed.")
				if ok then refreshConfigList() end
			end)
			loadButton.MouseButton1Click:Connect(function()
				local ok, message = loadConfig(configName)
				statusLabel.Text = message
				if ok then applyTheme() end
			end)
			deleteButton.MouseButton1Click:Connect(function()
				local _, message = deleteConfig(configName)
				statusLabel.Text = message
				refreshConfigList()
			end)
			renameButton.MouseButton1Click:Connect(function() setRenaming(true) end)
			confirmButton.MouseButton1Click:Connect(function()
				local ok, message = renameConfig(configName, renameBox.Text)
				statusLabel.Text = message
				if ok then refreshConfigList() else setRenaming(false) end
			end)
			cancelButton.MouseButton1Click:Connect(function() setRenaming(false) end)
			renameBox.FocusLost:Connect(function(enterPressed)
				if enterPressed and renameBox.Visible then
					local ok, message = renameConfig(configName, renameBox.Text)
					statusLabel.Text = message
					if ok then refreshConfigList() else setRenaming(false) end
				end
			end)
		end
		refreshAutoloadDropdown()
	end

	addButton(configs, "Create config", false, function()
		local callOk, ok, message = pcall(createConfig, nameBox.Text)
		if not callOk then
			statusLabel.Text = "Create failed: " .. tostring(ok)
			return
		end
		statusLabel.Text = message or (ok and "Config created." or "Could not create config.")
		if ok then
			nameBox.Text = ""
			refreshConfigList()
		end
	end)
	listHolder.LayoutOrder = nextOrder(configs)
	listHolder.Parent = configs
	addList(listHolder, 4)
	refreshConfigList()

	autoloadSection = makeSection(settingsPage, "AUTOLOAD")
	autoloadButton.Parent = autoloadSection
	autoloadButton.LayoutOrder = nextOrder(autoloadSection)
	autoloadOptions.Parent = autoloadSection
	autoloadOptions.LayoutOrder = nextOrder(autoloadSection)

	local danger = makeSection(settingsPage, "Danger zone")
	addButton(danger, "Unload everything", true, function()
	local activeGui = gui
	local activeParent = activeGui and activeGui.Parent
	
	local ok, err = xpcall(unload, debug.traceback)
	
	if activeGui then
		local destroyOk, destroyErr = pcall(function() activeGui:Destroy() end)
		
	end
	task.defer(function()
		local roots = {}
		local function addRoot(root)
			if root and not table.find(roots, root) then roots[#roots + 1] = root end
		end
		addRoot(Players.LocalPlayer and Players.LocalPlayer:FindFirstChildOfClass("PlayerGui"))
		pcall(function() addRoot(game:GetService("CoreGui")) end)
		if type(gethui) == "function" then pcall(function() addRoot(gethui()) end) end
		local found = 0
		for _, root in ipairs(roots) do
			local objects = {}
			pcall(function() objects = root:GetDescendants() end)
			for _, object in ipairs(objects) do
				if object:IsA("ScreenGui") and object.Name == "SuiteGui" then
					found += 1
					pcall(function() object:Destroy() end)
				end
			end
		end
		
	end)
end)
end

---------------------------------------------------------------------------
-- Input
---------------------------------------------------------------------------

local function menuModalAction(_, inputState, inputObject)
	if inputState == Enum.UserInputState.Begin
		and ((MENU_KEY.EnumType == Enum.KeyCode and inputObject.KeyCode == MENU_KEY)
			or (MENU_KEY.EnumType == Enum.UserInputType and inputObject.UserInputType == MENU_KEY)) then
		return Enum.ContextActionResult.Pass
	end
	return Enum.ContextActionResult.Sink
end

state.loadStartupAutosaves = function()
	-- Run once per script execution, triggered by the startup logo rather than menu visibility.
	if weaponChanger.firstOpenAutoLoadsDone then return end
	weaponChanger.firstOpenAutoLoadsDone = true
	if autoloadConfigName then
		local configOk, configMessage = loadConfig(autoloadConfigName)
		if configOk then
			-- Re-apply after the first UI layout/render passes as well. On some
			-- clients the autoload finishes while themed controls are still being
			-- created, so a single immediate pass can leave mixed default colors.
			task.spawn(function()
				for _, delaySeconds in ipairs({0, 0.15, 0.4, 0.8}) do
					if unloadStarted or not hookAlive then break end
					if delaySeconds > 0 then task.wait(delaySeconds) end
					pcall(applyTheme)
				end
			end)
		else
			if type(warn) == "function" then
				warn("[SUITE] Config autoload failed: " .. tostring(configMessage))
			end
		end
	end
	task.spawn(function()
		while not weaponChanger._initialScanComplete and not unloadStarted and hookAlive do
			task.wait(0.05)
		end
		if unloadStarted or not hookAlive then return end

		-- Intro completion is the startup gate: rebuild the live weapon/skin
		-- catalog first, then read and apply the saved picks against that catalog.
		local scanOk, scanResult = pcall(weaponChangerRescan)
		if not scanOk then
			weaponChanger.skinStatus = "Auto-apply scan failed: " .. tostring(scanResult)
		end
		if unloadStarted or not hookAlive then return end

		local weaponOk, weaponMessage = pcall(loadWeaponConfig, true)
		if not weaponOk then
			weaponChanger.skinStatus = "Loadout read failed: " .. tostring(weaponMessage)
		elseif weaponMessage then
			weaponChanger.skinStatus = tostring(weaponMessage)
		end
		refreshChams()
		state.autoloadReady = true
		if weaponChanger.weaponRefreshUi then
			pcall(weaponChanger.weaponRefreshUi)
		end
	end)
end

local menuTransitionId = 0
local menuIsOpen = false
local menuOpenSize = UDim2.fromOffset(620, 440)
local function setMenuVisible(visible)
	if visible and not state.introComplete then return end
	if menuIsOpen == visible then return end
	menuIsOpen = visible
	menuTransitionId += 1
	local transitionId = menuTransitionId
	if not visible and gui then
		for _, child in ipairs(gui:GetChildren()) do
			if child.Name == "TargetPartDropdown" then child.Visible = false end
		end
	end
	if visible then
		releaseMouseForMenu()
		modalShield.Visible = true
		window.Visible = true
		window.Size = UDim2.fromOffset(570, 405)
		window.BackgroundTransparency = 1
		TweenService:Create(window, TweenInfo.new(0.24, Enum.EasingStyle.Back, Enum.EasingDirection.Out), {
			Size = menuOpenSize, BackgroundTransparency = 0
		}):Play()
		ContextActionService:BindActionAtPriority(
			"SuiteModalInputBlock", menuModalAction, false,
			Enum.ContextActionPriority.High.Value + 1000,
			Enum.UserInputType.Keyboard, Enum.UserInputType.MouseButton1,
			Enum.UserInputType.MouseButton2, Enum.UserInputType.MouseButton3,
			Enum.UserInputType.MouseWheel, Enum.UserInputType.Touch,
			Enum.UserInputType.Gamepad1, Enum.UserInputType.Gamepad2,
			Enum.UserInputType.Gamepad3, Enum.UserInputType.Gamepad4
		)
	else
		ContextActionService:UnbindAction("SuiteModalInputBlock")
		restoreMouseAfterMenu()
		local closeTween = TweenService:Create(window, TweenInfo.new(0.17, Enum.EasingStyle.Quad, Enum.EasingDirection.In), {
			Size = UDim2.fromOffset(570, 405), BackgroundTransparency = 1
		})
		closeTween:Play()
		task.spawn(function()
			closeTween.Completed:Wait()
			if menuTransitionId == transitionId and not menuIsOpen then
				window.Visible = false
				modalShield.Visible = false
				window.Size = menuOpenSize
				window.BackgroundTransparency = 0
			end
		end)
	end
end

local function bindMatches(bind, input)
	if bind.key.EnumType == Enum.KeyCode then
		return input.KeyCode == bind.key
	end
	return input.UserInputType == bind.key
end

local allBinds = { state.combat.bind, state.combat.triggerbotBind, state.silent.bind, state.ragebot.bind, state.movement.bind, state.movement.walkSpeedBind, state.movement.slideBind }

local flightAttachment, flightVelocity, flightRoot, flightHumanoid
local flightLastVelocity = Vector3.zero
local flightRaycastParams = RaycastParams.new()
flightRaycastParams.FilterType = Enum.RaycastFilterType.Exclude
flightRaycastParams.RespectCanCollide = true

stopFlight = function()
	if flightVelocity then pcall(function() flightVelocity:Destroy() end) end
	if flightAttachment then pcall(function() flightAttachment:Destroy() end) end
	if flightHumanoid and flightHumanoid.Parent then
		pcall(function() flightHumanoid:ChangeState(Enum.HumanoidStateType.GettingUp) end)
	end
	flightAttachment, flightVelocity, flightRoot, flightHumanoid = nil, nil, nil, nil
	flightLastVelocity = Vector3.zero
end

local function flightStep(dt)
	local movement = state.movement
	local active = movement.enabled and state.windowFocused and bindActive(movement.bind)
		and not (window and window.Visible)
	if not active then
		if flightVelocity then stopFlight() end
		return
	end

	local character = LocalPlayer.Character
	local humanoid = character and character:FindFirstChildOfClass("Humanoid")
	local root = character and character:FindFirstChild("HumanoidRootPart")
	if not (character and humanoid and root and humanoid.Health > 0) then
		if flightVelocity then stopFlight() end
		return
	end

	if flightRoot ~= root then
		if flightVelocity then stopFlight() end
		local attachment = Instance.new("Attachment")
		attachment.Name = "SuiteFlyAttachment"
		attachment.Parent = root

		local velocity = Instance.new("LinearVelocity")
		velocity.Name = "SuiteFlyVelocity"
		velocity.Attachment0 = attachment
		velocity.RelativeTo = Enum.ActuatorRelativeTo.World
		velocity.VelocityConstraintMode = Enum.VelocityConstraintMode.Vector
		velocity.MaxForce = math.max(root.AssemblyMass * workspace.Gravity * 8, 50000)
		velocity.VectorVelocity = Vector3.zero
		velocity.Parent = root

		flightAttachment, flightVelocity = attachment, velocity
		flightRoot, flightHumanoid = root, humanoid
		flightRaycastParams.FilterDescendantsInstances = { character }
		humanoid:ChangeState(Enum.HumanoidStateType.Freefall)
	end

	local moveDirection = humanoid.MoveDirection
	local vertical = 0
	if UserInputService:IsKeyDown(Enum.KeyCode.Space) then vertical = vertical + 1 end
	if UserInputService:IsKeyDown(Enum.KeyCode.LeftControl) then vertical = vertical - 1 end
	local desired = moveDirection + Vector3.new(0, vertical, 0)
	if desired.Magnitude > 1 then desired = desired.Unit end
	local targetVelocity = desired * movement.speed

	-- Sweep the full character collision volume, but slide along walls instead
	-- of cancelling all movement when one axis is blocked. The sweep still
	-- prevents tunnelling; only the component entering the surface is removed.
	local castVelocity = targetVelocity
	local deltaTime = math.max(dt, 1 / 240)
	if targetVelocity.Magnitude > 0.01 then
		local castDistance = targetVelocity.Magnitude * deltaTime + 0.1
		local castDirection = targetVelocity.Unit * castDistance
		local boundsCFrame, boundsSize = character:GetBoundingBox()
		local castSize = Vector3.new(
			math.max(boundsSize.X * 0.9, 1),
			math.max(boundsSize.Y * 0.9, 1),
			math.max(boundsSize.Z * 0.9, 1)
		)
		local castOk, hit = pcall(function()
			return workspace:Blockcast(boundsCFrame, castSize, castDirection, flightRaycastParams)
		end)
		if not castOk then
			-- Fail closed: if the collision sweep is unavailable, do not move.
			castVelocity = Vector3.zero
		elseif hit then
			local intoSurface = castVelocity:Dot(hit.Normal)
			if intoSurface < 0 then
				castVelocity = castVelocity - hit.Normal * intoSurface
			end
			-- If the character is almost touching the surface, avoid retaining
			-- any residual velocity directed into it while preserving wall-slide.
			local safeDistance = math.max(0, hit.Distance - 0.05)
			if safeDistance <= 0 then
				local normalSpeed = castVelocity:Dot(hit.Normal)
				if normalSpeed < 0 then
					castVelocity = castVelocity - hit.Normal * normalSpeed
				end
			end
		end
	end

	local response = math.clamp(movement.responsiveness / 100, 0.01, 1)
	local alpha = 1 - math.pow(1 - response, math.max(dt, 0) * 60)
	flightLastVelocity = flightLastVelocity:Lerp(castVelocity, alpha)
	-- Project any smoothed residual velocity off a blocking surface as well.
	-- This keeps the controller from pushing into a wall and feeling frozen.
	if targetVelocity.Magnitude > 0.01 then
		local boundsCFrame, boundsSize = character:GetBoundingBox()
		local castSize = Vector3.new(
			math.max(boundsSize.X * 0.9, 1),
			math.max(boundsSize.Y * 0.9, 1),
			math.max(boundsSize.Z * 0.9, 1)
		)
		local ok, hit = pcall(function()
			return workspace:Blockcast(
				boundsCFrame,
				castSize,
				targetVelocity.Unit * (targetVelocity.Magnitude * deltaTime + 0.1),
				flightRaycastParams
			)
		end)
		if ok and hit then
			local intoSurface = flightLastVelocity:Dot(hit.Normal)
			if intoSurface < 0 then
				flightLastVelocity = flightLastVelocity - hit.Normal * intoSurface
			end
		end
	end
	flightVelocity.VectorVelocity = flightLastVelocity
end

-- CFrame-based WalkSpeed modifier. It reads the game's base WalkSpeed but never changes it.
local walkSpeedHumanoid, walkSpeedRoot

-- Directional noclip: only temporarily disables collision on solid parts
-- detected directly ahead of the character at torso/head height. The rays are
-- horizontal, so floors and terrain beneath the player are never disabled.
-- Keep strong references until restoration completes. A weak-key table could
-- discard a tracked part before cleanup if it temporarily leaves the scene.
local noclipOriginalCollision = {}
local noclipWasFlying = false

restoreNoclipParts = function()
	local restored = 0
	for part, originalCanCollide in pairs(noclipOriginalCollision) do
		if part and part.Parent and originalCanCollide == true then
			local ok = pcall(function()
				part.CanCollide = true
			end)
			if ok then restored += 1 end
		end
	end
	-- Clear only after attempting every restoration, including when the
	-- noclip switch is turned off while its bind is set to Always On.
	table.clear(noclipOriginalCollision)
	noclipWasFlying = false
	return restored
end

local function noclipStep()
	local movement = state.movement
	local active = movement.noclipEnabled
		and state.windowFocused
		and bindActive(movement.noclipBind)
		and not (window and window.Visible)
	local character = LocalPlayer.Character
	local humanoid = character and character:FindFirstChildOfClass("Humanoid")
	local root = character and character:FindFirstChild("HumanoidRootPart")
	if not (active and character and humanoid and root and humanoid.Health > 0) then
		noclipWasFlying = false
		restoreNoclipParts()
		return
	end

	local flying = movement.enabled
		and state.windowFocused
		and bindActive(movement.bind)
		and not (window and window.Visible)

	-- On the exact frame Fly is switched off, restore every part that was
	-- made non-collidable for flight. The ground is then excluded from the
	-- on-foot scan below.
	if noclipWasFlying and not flying then
		restoreNoclipParts()
	end
	noclipWasFlying = flying

	local excluded = { character }
	for _, otherPlayer in ipairs(Players:GetPlayers()) do
		if otherPlayer ~= LocalPlayer and otherPlayer.Character then
			table.insert(excluded, otherPlayer.Character)
		end
	end

	local detected = {}
	local overlap = OverlapParams.new()
	overlap.FilterType = Enum.RaycastFilterType.Exclude
	overlap.FilterDescendantsInstances = excluded
	-- Zero means unlimited results; a low cap can omit the wall directly
	-- ahead when many decorative parts are nearby.
	overlap.MaxParts = 0

	if flying then
		-- While flying, nearby solid parts are cleared in every direction,
		-- including beneath the player and through the ground.
		local ok, nearbyParts = pcall(function()
			return workspace:GetPartBoundsInBox(
				root.CFrame,
				Vector3.new(9, 9, 9),
				overlap
			)
		end)
		if ok and nearbyParts then
			for _, part in ipairs(nearbyParts) do
				-- A part already disabled by this script must remain in the
				-- detected set. Checking CanCollide alone loses it on the next
				-- frame and immediately restores collision, making noclip flicker.
				if part:IsA("BasePart")
					and (part.CanCollide or noclipOriginalCollision[part] == true) then
					detected[part] = true
				end
			end
		end
	else
		-- On foot, use a broad horizontal overlap around the character rather
		-- than short directional rays. This detects walls on every side before
		-- the character has to press into them. A vertical ground-plane filter
		-- prevents floors below the feet from being disabled.
		local moveDirection = humanoid.MoveDirection
		local horizontalMove = Vector3.new(moveDirection.X, 0, moveDirection.Z)
		local lookDirection = root.CFrame.LookVector
		local horizontalLook = Vector3.new(lookDirection.X, 0, lookDirection.Z)
		local scanDirection = horizontalMove.Magnitude > 0.05
			and horizontalMove.Unit
			or (horizontalLook.Magnitude > 0.05 and horizontalLook.Unit or Vector3.zero)
		-- Extend the scan volume ahead of movement, not just around the root,
		-- so collision is cleared before the character reaches the wall.
		local scanCenter = root.Position + Vector3.new(0, 1.0, 0) + scanDirection * 3.5
		local boxCFrame = CFrame.new(scanCenter, scanCenter + (scanDirection.Magnitude > 0 and scanDirection or Vector3.new(0, 0, -1)))
		local ok, nearbyParts = pcall(function()
			return workspace:GetPartBoundsInBox(
				boxCFrame,
				Vector3.new(13, 4.5, 13),
				overlap
			)
		end)
		if ok and nearbyParts then
			local feetClearance = math.max(1.5, root.Size.Y * 0.5 + 0.5)
			local groundLimit = root.Position.Y - feetClearance
			for _, part in ipairs(nearbyParts) do
				-- Keep parts we already disabled in the scan set. Otherwise the
				-- next frame sees CanCollide=false, drops the part, restores it,
				-- and the character gets blocked after only a tiny amount of travel.
				if part:IsA("BasePart")
					and (part.CanCollide or noclipOriginalCollision[part] == true) then
					local partTop = part.Position.Y + part.Size.Y * 0.5
					if partTop > groundLimit then
						detected[part] = true
					end
				end
			end
		end
	end

	-- Restore parts that have moved outside the scan volume, then disable
	-- only currently detected parts. Original CanCollide values are preserved.
	for part, originalCanCollide in pairs(noclipOriginalCollision) do
		if not detected[part] then
			if part and part.Parent then
				pcall(function() part.CanCollide = originalCanCollide end)
			end
			noclipOriginalCollision[part] = nil
		end
	end
	for part in pairs(detected) do
		if noclipOriginalCollision[part] == nil then
			noclipOriginalCollision[part] = part.CanCollide
		end
		pcall(function() part.CanCollide = false end)
	end
end

local function walkSpeedStep(dt)
	local character = LocalPlayer.Character
	local humanoid = character and character:FindFirstChildOfClass("Humanoid")
	local root = character and character:FindFirstChild("HumanoidRootPart")
	if not (humanoid and root and humanoid.Health > 0) then
		walkSpeedHumanoid, walkSpeedRoot = nil, nil
		return
	end

	if walkSpeedHumanoid ~= humanoid or walkSpeedRoot ~= root then
		walkSpeedHumanoid, walkSpeedRoot = humanoid, root
	end

	local active = state.movement.walkSpeedEnabled
		and state.windowFocused
		and bindActive(state.movement.walkSpeedBind)
		and not (window and window.Visible)
	if not active then
		return
	end

	local multiplier = math.clamp(tonumber(state.movement.walkSpeedMultiplier) or 1, 1, 5)
	local baseSpeed = math.max(tonumber(humanoid.WalkSpeed) or 16, 0)
	local moveDirection = humanoid.MoveDirection
	local horizontal = Vector3.new(moveDirection.X, 0, moveDirection.Z)
	if horizontal.Magnitude > 0.001 and multiplier > 1 then
		local extraDistance = baseSpeed * (multiplier - 1) * math.clamp(dt, 0, 1 / 20)
		local offset = horizontal.Unit * extraDistance
		local ok = pcall(function()
			root.CFrame = root.CFrame + offset
		end)
		if not ok then
			walkSpeedHumanoid, walkSpeedRoot = nil, nil
		end
	end
end

-- RIVALS slide detection uses the four Action-priority animation IDs observed
-- in live diagnostics: two phases for Shift and two phases for E.
local SLIDE_ANIMATION_IDS = {
	["17702562791"] = true,
	["17702566891"] = true,
	["17704241464"] = true,
	["17704252963"] = true,
	["18887315202"] = true,
	["18887323938"] = true,
	["18887328608"] = true,
	["18887331786"] = true,
	["18887335228"] = true,
	["18887339224"] = true,
}

local slideRoot, slideHumanoid

local function hasRivalsSlideAnimation(humanoid)
	local animator = humanoid:FindFirstChildOfClass("Animator")
	if not animator then return false end

	for _, track in ipairs(animator:GetPlayingAnimationTracks()) do
		local animation = track.Animation
		local animationId = animation and tostring(animation.AnimationId):match("%d+") or nil
		if animationId
			and SLIDE_ANIMATION_IDS[animationId]
			and track.IsPlaying
			and track.WeightCurrent >= 0.2 then
			return true
		end
	end

	return false
end

local function slideMultiplierStep(dt)
	local movement = state.movement
	if not (movement.slideEnabled and state.windowFocused and bindActive(movement.slideBind)
		and not (window and window.Visible)) then
		slideRoot, slideHumanoid = nil, nil
		return
	end

	local character = LocalPlayer.Character
	local humanoid = character and character:FindFirstChildOfClass("Humanoid")
	local root = character and character:FindFirstChild("HumanoidRootPart")
	if not (character and humanoid and root and humanoid.Health > 0) then
		slideRoot, slideHumanoid = nil, nil
		return
	end

	if slideRoot ~= root or slideHumanoid ~= humanoid then
		slideRoot, slideHumanoid = root, humanoid
	end

	-- Do not infer sliding from a keypress, speed, HipHeight, or falling.
	-- The game's own slide animation is the state signal.
	if not hasRivalsSlideAnimation(humanoid) then
		return
	end

	local multiplier = math.clamp(tonumber(movement.slideMultiplier) or 1, 1, 5)
	if multiplier <= 1 then return end

	local velocity = root.AssemblyLinearVelocity
	local horizontalVelocity = Vector3.new(velocity.X, 0, velocity.Z)
	if horizontalVelocity.Magnitude < 1 then return end

	-- Add only the extra distance for this frame. Using velocity * dt avoids
	-- feeding our previous CFrame correction back into the next frame's delta.
	local extraOffset = horizontalVelocity * math.clamp(dt, 0, 1 / 20) * (multiplier - 1)
	if extraOffset.Magnitude <= 0.001 then return end

	pcall(function()
		root.CFrame = root.CFrame + extraOffset
	end)
end

---------------------------------------------------------------------------
-- Ragebot cycle
---------------------------------------------------------------------------

state.ragebot._ragebotPhase = "hide"
state.ragebot._ragebotRoundActive = false
state.ragebot._ragebotResultLatched = false
state.ragebot._ragebotDeathLatched = false
-- A fresh execution may begin before the first round timer is rendered.
-- Permit the first observed 1:30, then require a post-result timer transition
-- before any later round can arm.
state.ragebot._roundSawTimerOffStart = true
state.ragebot._ragebotAttackIntroPending = false
state.ragebot._ragebotAttackIntroUntil = 0
state.ragebot._ragebotAttackFireAfter = 0
state.ragebot._ragebotAttackPart = nil
state.ragebot._ragebotPhaseEndsAt = 0
state.ragebot._ragebotWasActive = false
state.ragebot._ragebotEngaged = false
state.ragebot._ragebotOriginalCFrame = nil
state.ragebot._ragebotVoidHidePosition = nil
state.ragebot._ragebotReturnedToOriginal = false
state.ragebot._ragebotMouseHeld = false
state.ragebot._ragebotHidePart = nil
state.ragebot._ragebotLastHealth = nil
state.ragebot._ragebotNoclipOriginal = {}
state.ragebot._ragebotOverlapParams = OverlapParams.new()
state.ragebot._ragebotOverlapParams.FilterType = Enum.RaycastFilterType.Exclude
state.ragebot._ragebotOverlapParams.RespectCanCollide = true
state.ragebot._ragebotOverlapParams.MaxParts = 0
state.ragebot._ragebotRaycastParams = RaycastParams.new()
state.ragebot._ragebotRaycastParams.FilterType = Enum.RaycastFilterType.Exclude
state.ragebot._ragebotRaycastParams.RespectCanCollide = true

(function()
-- Kicia-compatible root-desync bridge.
-- Kicia's CharacterController is a wrapper created by its own Fighters/Context
-- registries; it is not exposed by FighterController:GetFighter(). The actual
-- primitive is the root-part desync object, reproduced here against the live
-- HumanoidRootPart so Suite does not depend on Kicia's private registries.
state.ragebot._serverVoidDesync = nil
state.ragebot._serverVoidOrigin = nil
state.ragebot._serverVoidLastError = nil
state.ragebot._serverCFrameGeneration = 0
state.ragebot._serverCFrameClearPending = nil

local SERVER_VOID_BIND_ID = "SUITE_ServerVoid_" .. tostring(LocalPlayer.UserId)

local function serverVoidSetError(message)
	local rage = state.ragebot
	if rage._serverVoidLastError ~= message and message and type(warn) == "function" then
		warn("[SUITE] Server void: " .. tostring(message))
	end
	rage._serverVoidLastError = message
end

local function serverVoidRenderRestore(desync)
	local oldCFrame = desync and desync._oldCFrame
	if oldCFrame ~= nil then
		local root = desync._rootPart
		if root and root.Parent then
			pcall(function() root.CFrame = oldCFrame end)
		end
		desync._oldCFrame = nil
	end
end

local function serverVoidDestroyDesync()
	local rage = state.ragebot
	local desync = rage._serverVoidDesync
	if not desync then return end
	-- Match Kicia's SetServerCFrame(nil) / Destroy restoration order.
	desync._cframe = nil
	serverVoidRenderRestore(desync)
	pcall(function() RunService:UnbindFromRenderStep(SERVER_VOID_BIND_ID) end)
	rage._serverVoidDesync = nil
end

local function serverVoidCreateDesync(root)
	serverVoidDestroyDesync()
	local desync = {
		_rootPart = root,
		_cframe = nil,
		_oldCFrame = nil,
	}
	-- Kicia binds this at RenderPriority.First. It restores the saved client
	-- transform and clears the snapshot after the Heartbeat-side application.
	local ok, err = pcall(function()
		RunService:BindToRenderStep(SERVER_VOID_BIND_ID, Enum.RenderPriority.First.Value, function()
			serverVoidRenderRestore(desync)
		end)
	end)
	if not ok then return nil, "RenderStep bind failed: " .. tostring(err) end
	local rage = state.ragebot
	rage._serverVoidDesync = desync
	return desync
end

local function serverVoidSetCFrame(desync, cframe)
	if not desync then return false end
	desync._cframe = cframe
	local oldCFrame = desync._oldCFrame
	if oldCFrame ~= nil then
		local root = desync._rootPart
		if root and root.Parent then
			local ok = pcall(function() root.CFrame = cframe or oldCFrame end)
			return ok
		end
	end
	return true
end

local function serverVoidHeartbeatUpdate(desync)
	if not desync or desync._cframe == nil then return end
	local root = desync._rootPart
	if not root or not root.Parent then return end
	if desync._oldCFrame == nil then
		desync._oldCFrame = root.CFrame
	end
	root.CFrame = desync._cframe
end

state.ragebot.pivotTo = function(root, destination, serverDestination)
	if not root or not root.Parent or typeof(destination) ~= "CFrame" then return false end
	local character = root:FindFirstAncestorOfClass("Model")
	if not character then return false end
	local delta = destination * root.CFrame:Inverse()
	character:PivotTo(delta * character:GetPivot())
	-- While void is active, keep the desync target in step with Ragebot's
	-- requested server transform. The Heartbeat handler owns the actual cycle.
	if state.ragebot.serverVoidEnabled and typeof(serverDestination) == "CFrame" then
		local desync = state.ragebot._serverVoidDesync
		if desync then serverVoidSetCFrame(desync, serverDestination) end
	end
	return true
end

state.ragebot.clearServerCFrame = function()
	if state.ragebot.serverVoidEnabled then return end
	serverVoidDestroyDesync()
end

-- Exact Kicia root-desync cycle: Heartbeat snapshots the client CFrame once
-- and applies the stored target; RenderStep restores the snapshot and clears it.
state.ragebot._serverVoidHeartbeat = connect(RunService.Heartbeat, function()
	local rage = state.ragebot
	if not rage.serverVoidEnabled then
		serverVoidDestroyDesync()
		rage._serverVoidOrigin = nil
		rage._serverVoidAppliedCharacter = nil
		rage._serverVoidAppliedCFrame = nil
		serverVoidSetError(nil)
		return
	end

	local character = LocalPlayer.Character
	local root = character and character:FindFirstChild("HumanoidRootPart")
	if not root then
		serverVoidDestroyDesync()
		rage._serverVoidOrigin = nil
		return
	end

	local desync = rage._serverVoidDesync
	if not desync or desync._rootPart ~= root then
		desync = nil
		local createError
		desync, createError = serverVoidCreateDesync(root)
		if not desync then
			serverVoidSetError(createError or "Could not initialize root desync")
			return
		end
		rage._serverVoidOrigin = root.Position
		rage._serverVoidAppliedCharacter = character
		rage._serverVoidAppliedCFrame = nil
		local clientCFrame = root.CFrame
		local destination = CFrame.new(rage._serverVoidOrigin + Vector3.new(0, 5000000, 0)) * clientCFrame.Rotation
		serverVoidSetCFrame(desync, destination)
		rage._serverVoidAppliedCFrame = destination
		rage._serverCFrameGeneration += 1
	end

	local ok, err = pcall(serverVoidHeartbeatUpdate, desync)
	if not ok then
		serverVoidSetError("HeartbeatUpdate failed: " .. tostring(err))
		serverVoidDestroyDesync()
		return
	end
	serverVoidSetError(nil)
end)

end)()

state.ragebot.ragebotSetMouseHeld = function(held)
	if state.ragebot._ragebotMouseHeld == held then return end
	local mousePosition = UserInputService:GetMouseLocation()
	if held then
		state.ragebot.mouseButton = state.ragebot.knifeBackstab and 1 or 0
	end
	local button = state.ragebot.mouseButton or 0
	local ok = pcall(function()
		VIM:SendMouseButtonEvent(mousePosition.X, mousePosition.Y, button, held, game, 0)
	end)
	if ok then
		state.ragebot._ragebotMouseHeld = held
		if not held then state.ragebot.mouseButton = nil end
	end
end

-- Native UseItem dispatch adapted from the uploaded Unnamed Enhancements source.
-- The source confirms the six-component CFrame serializer and the exact
-- StartAiming/HeavyAttackN versus StartShooting/AttackN action split.
state.ragebot.fireNativeAttack = function()
	local rage = state.ragebot
	local now = tick()
	if now < (tonumber(rage._ragebotNextNativeAttackAt) or 0) then return false end

	local item = rage._equippedTool
	if not item then return false end

	local targetPart = silentHookState.ragebotTarget
	if not targetPart or typeof(targetPart) ~= "Instance" or not targetPart:IsA("BasePart") or not targetPart.Parent then
		local targetRoot = rage._attackTargetRoot
		if not targetRoot or not targetRoot.Parent or not targetRoot:IsA("BasePart") then return false end
		targetPart = targetRoot
	end

	local knifeMode = rage.knifeBackstab == true

	-- Only ranged weapons with shooting-specific cooldown metadata use the
	-- ClientFighter shooting dispatcher. Knives and other melee weapons must
	-- retain the original UseItem AttackN / HeavyAttackN path below.
	local inner = item.Inner
	local info = item.Info or (inner and inner.Info)
	local isGun = info and (
		info.ShootCooldown ~= nil
		or info.ShootBurst ~= nil
		or info.ShootBurstCooldown ~= nil
		or info.QuickShotCooldown ~= nil
	)
	if not knifeMode and isGun then
		local clientFighter = item.ClientFighter or (inner and inner.ClientFighter)
		local input = clientFighter and clientFighter.Input
		if type(input) ~= "function" then
			rage._nativeAttackError = "native ClientFighter:Input unavailable"
			return false
		end

		ensureSilentHooks()
		local previousTarget = silentHookState.target
		silentHookState.target = targetPart
		local okInput, inputResult = pcall(input, clientFighter, "StartShooting")
		silentHookState.target = previousTarget
		if not okInput then
			rage._nativeAttackError = "native ClientFighter input failed: " .. tostring(inputResult)
			return false
		end
		if inputResult == false then
			rage._nativeAttackError = "native input dispatcher rejected StartShooting"
			return false
		end

		rage._nativeAttackError = nil
		local burst = math.max(tonumber(info and info.ShootBurst) or 1, 1)
		local burstCooldown = tonumber(info and info.ShootBurstCooldown) or 0
		local cooldown = (burst - 1) * burstCooldown
			+ math.max(tonumber(info and info.ShootCooldown) or 0, burstCooldown)
		if tostring(rage._equippedWeapon or item.Name or "") == "Revolver"
			and tonumber(info and info.QuickShotCooldown) then
			cooldown = tonumber(info.QuickShotCooldown)
		end
		rage._ragebotNextNativeAttackAt = now + math.max(0.04, cooldown)
		return true
	end

	if type(item.Get) ~= "function" then return false end
	local okId, objectId = pcall(function() return item:Get("ObjectID") end)
	if not okId or objectId == nil then return false end

	local animationGroup = knifeMode and "HeavyAttack" or "Attack"
	local animationField = knifeMode and "_heavy_attack_num" or "_attack_num"
	local viewModel = item.ViewModel
	if not viewModel or type(viewModel.GetAnimationKeys) ~= "function" then return false end
	local okKeys, animationKeys = pcall(viewModel.GetAnimationKeys, viewModel, animationGroup)
	if not okKeys or type(animationKeys) ~= "table" or #animationKeys == 0 then return false end

	local animationIndex = (tonumber(item[animationField]) or 0) % #animationKeys + 1
	item[animationField] = animationIndex

	local attackCFrame
	if knifeMode then
		attackCFrame = targetPart.CFrame * CFrame.new(0, 0, 3)
	else
		attackCFrame = CFrame.new(targetPart.Position + Vector3.new(0, 3, 0), targetPart.Position)
	end

	local function serializeCFrame(value)
		local rx, ry, rz = value:ToOrientation()
		return {
			["\0"] = value.X,
			["\1"] = value.Y,
			["\2"] = value.Z,
			["\3"] = rx,
			["\4"] = ry,
			["\5"] = rz,
		}
	end

	local encodedPosition = {
		["\0"] = serializeCFrame(attackCFrame),
		["\1"] = serializeCFrame(attackCFrame + Vector3.one * 0.01),
		["\2"] = targetPart,
		["\3"] = serializeCFrame(CFrame.new(math.random() * 0.1, math.random() * 0.1, math.random() * 0.1)),
	}
	local actionArguments = {
		["\1"] = encodedPosition,
		["\2"] = nil,
	}

	local replicated = game:GetService("ReplicatedStorage")
	local modules = replicated:FindFirstChild("Modules")
	local enumModule = modules and modules:FindFirstChild("EnumLibrary")
	local remotes = replicated:FindFirstChild("Remotes")
	local replication = remotes and remotes:FindFirstChild("Replication")
	local fighterRemotes = replication and replication:FindFirstChild("Fighter")
	local useItemRemote = rage._nativeUseItemRemote
	if not useItemRemote or not useItemRemote.Parent then
		useItemRemote = fighterRemotes and fighterRemotes:FindFirstChild("UseItem")
		rage._nativeUseItemRemote = useItemRemote
	end
	if not enumModule or not useItemRemote or not useItemRemote:IsA("RemoteEvent") then return false end

	local enumLibrary = rage._nativeEnumLibrary
	if not enumLibrary then
		local okEnum, loadedEnum = pcall(require, enumModule)
		if not okEnum or type(loadedEnum) ~= "table" then return false end
		enumLibrary = loadedEnum
		rage._nativeEnumLibrary = enumLibrary
		if type(enumLibrary.WaitForEnumBuilder) == "function" then
			pcall(enumLibrary.WaitForEnumBuilder, enumLibrary)
		end
	end
	if type(enumLibrary.ToEnum) ~= "function" then return false end

	local actionName = knifeMode and "StartAiming" or "StartShooting"
	local animationName = animationGroup .. tostring(animationIndex)
	local okAction, actionEnum = pcall(enumLibrary.ToEnum, enumLibrary, actionName)
	local okAnimation, animationEnum = pcall(enumLibrary.ToEnum, enumLibrary, animationName)
	if not okAction or not okAnimation or actionEnum == nil or animationEnum == nil then return false end
	actionArguments["\2"] = animationEnum

	local okFire, fireError = pcall(function()
		useItemRemote:FireServer(objectId, actionEnum, actionArguments, nil)
	end)
	if not okFire then
		rage._nativeAttackError = tostring(fireError)
		return false
	end
	rage._nativeAttackError = nil
	local delay = 1 / 60
	if knifeMode then
		local info = item.Info
		local heavyCooldown = info and tonumber(info.HeavyAttackCooldown) or 0.4
		delay = math.max(0.05, heavyCooldown * 0.75)
	end
	rage._ragebotNextNativeAttackAt = now + delay
	return true
end

state.ragebot._ragebotClickSpamActive = false
state.ragebot._ragebotClickSpamGeneration = 0
state.ragebot.ragebotSetClickSpam = function(enabled)
	if enabled then
		if state.ragebot._ragebotClickSpamActive then return end
		state.ragebot._ragebotClickSpamGeneration += 1
		local generation = state.ragebot._ragebotClickSpamGeneration
		state.ragebot._ragebotClickSpamActive = true
		task.spawn(function()
			while generation == state.ragebot._ragebotClickSpamGeneration and state.ragebot._ragebotClickSpamActive
				and state.ragebot._ragebotRoundActive and state.ragebot._roundGate
				and state.ragebot.enabled and state.ragebot.shootAutomatically
				and state.ragebot._ragebotPhase == "attack" do
				-- Dispatch the game's native action: HeavyAttack only in Knife mode,
				-- otherwise use the normal Attack animation for the equipped weapon.
				state.ragebot.fireNativeAttack()
				task.wait(state.ragebot.knifeBackstab and 0.02 or 0.005)
			end
			-- An old worker must never clear the active flag belonging to a
			-- newer config/cycle or continue sending input after a config switch.
			if generation == state.ragebot._ragebotClickSpamGeneration then
				state.ragebot.ragebotSetMouseHeld(false)
				state.ragebot._ragebotClickSpamActive = false
			end
		end)
	else
		state.ragebot._ragebotClickSpamGeneration += 1
		state.ragebot._ragebotClickSpamActive = false
		state.ragebot.ragebotSetMouseHeld(false)
	end
end

state.ragebot.ragebotSetNoclip = function(enabled, character)
	if enabled and character then
		for _, descendant in ipairs(character:GetDescendants()) do
			if descendant:IsA("BasePart") then
				if state.ragebot._ragebotNoclipOriginal[descendant] == nil then
					state.ragebot._ragebotNoclipOriginal[descendant] = descendant.CanCollide
				end
				if descendant.CanCollide then
					pcall(function() descendant.CanCollide = false end)
				end
			end
		end
		return
	end
	for part, originalCanCollide in pairs(state.ragebot._ragebotNoclipOriginal) do
		if part and part.Parent then
			pcall(function() part.CanCollide = originalCanCollide end)
		end
		state.ragebot._ragebotNoclipOriginal[part] = nil
	end
end

state.ragebot.ragebotFindHidePart = function(root, character, searchPosition, excludedPart, excludedCharacter)
	searchPosition = typeof(searchPosition) == "Vector3" and searchPosition or root.Position
	state.ragebot._ragebotOverlapParams.FilterDescendantsInstances = { character }
	local ok, parts = pcall(function()
		return workspace:GetPartBoundsInRadius(searchPosition, 300, state.ragebot._ragebotOverlapParams)
	end)
	if not ok or type(parts) ~= "table" then return nil end

	local bestPart, bestDistance = nil, math.huge
	for _, part in ipairs(parts) do
		if part:IsA("BasePart") and part ~= excludedPart and part.CanCollide
			and part.Transparency < 1 and part.LocalTransparencyModifier < 1
			and not part:IsDescendantOf(character)
			and not (excludedCharacter and part:IsDescendantOf(excludedCharacter))
			and part.Size.X >= 5 and part.Size.Y >= 5 and part.Size.Z >= 5 then
			local distance = (part.Position - searchPosition).Magnitude
			if distance < bestDistance then
				bestPart, bestDistance = part, distance
			end
		end
	end
	return bestPart
end
state.ragebot.ragebotTeleportToHidePart = function(root, character)
	local part = state.ragebot._ragebotHidePart
	if not (part and part.Parent and part:IsA("BasePart") and part.CanCollide
		and part.Transparency < 1 and part.LocalTransparencyModifier < 1
		and part.Size.X >= 5 and part.Size.Y >= 5 and part.Size.Z >= 5) then
		local searchPosition = state.ragebot._ragebotOriginalCFrame and state.ragebot._ragebotOriginalCFrame.Position or root.Position
		part = state.ragebot.ragebotFindHidePart(root, character, searchPosition)
		state.ragebot._ragebotHidePart = part
	end
	if not part or not part.Parent then return false end
	return pcall(function()
		-- Use the normal local character teleport.
		local destination = CFrame.new(part.Position) * root.CFrame.Rotation
		state.ragebot.pivotTo(root, destination)
		root.AssemblyLinearVelocity = Vector3.zero
	end)
end

state.ragebot.attackPartFits = function(part)
	if not part or not part:IsA("BasePart") then return false end
	local dimensions = { part.Size.X, part.Size.Y, part.Size.Z }
	table.sort(dimensions, function(a, b) return a > b end)
	return dimensions[1] >= 5 and dimensions[2] >= 4 and dimensions[3] >= 2
end

state.ragebot.attackPartCFrame = function(part)
	-- Align the avatar's height, width and depth with the part's three local axes.
	-- Pivot the whole model so every body part shares this orientation.
	local axes = {
		{ size = part.Size.X, direction = part.CFrame.RightVector },
		{ size = part.Size.Y, direction = part.CFrame.UpVector },
		{ size = part.Size.Z, direction = -part.CFrame.LookVector },
	}
	table.sort(axes, function(a, b) return a.size > b.size end)
	local up = axes[1].direction
	local right = axes[2].direction
	local back = right:Cross(up).Unit
	return CFrame.fromMatrix(part.Position, right, up, back)
end

state.ragebot.teleportToNearestEnemyPart = function(root, character, targetRoot)
	if not targetRoot or not targetRoot.Parent or not character or not character.Parent then return false end
	local enemyCharacter = targetRoot.Parent
	local enemyHead = enemyCharacter:FindFirstChild("Head")
	local referencePosition = enemyHead and enemyHead:IsA("BasePart") and enemyHead.Position or targetRoot.Position

	-- Query world parts out to 2,000 studs. Measure from each part's CENTER
	-- to the enemy head, not from its surface or bounding-box edge.
	state.ragebot._ragebotOverlapParams.FilterDescendantsInstances = { character, enemyCharacter }
	local ok, nearbyParts = pcall(function()
		return workspace:GetPartBoundsInRadius(referencePosition, 2000, state.ragebot._ragebotOverlapParams)
	end)
	if not ok or type(nearbyParts) ~= "table" then return false end

	local nearestFittingPart, nearestFittingDistance = nil, math.huge
	local nearestAnyPart, nearestAnyDistance = nil, math.huge
	for _, candidate in ipairs(nearbyParts) do
		if candidate:IsA("BasePart")
			and not candidate:IsDescendantOf(character)
			and not candidate:IsDescendantOf(enemyCharacter) then
			local centerDistance = (candidate.Position - referencePosition).Magnitude
			if centerDistance <= 2000 and centerDistance < nearestAnyDistance then
				nearestAnyPart, nearestAnyDistance = candidate, centerDistance
			end
			if centerDistance <= 20 and state.ragebot.attackPartFits(candidate)
				and centerDistance < nearestFittingDistance then
				nearestFittingPart, nearestFittingDistance = candidate, centerDistance
			end
		end
	end

	-- Prefer a 5x4x2-or-larger part within 20 studs of the enemy head.
	-- Otherwise choose the closest-center part of any size within 2,000 studs.
	local part = nearestFittingPart or nearestAnyPart
	if not part or not part.Parent then
		state.ragebot._ragebotAttackPart = nil
		return false
	end
	state.ragebot._ragebotAttackPart = part

	-- Noclip before moving; pivot the entire avatar to the part center and
	-- clear linear/angular velocity on every frame of the attack interval.
	state.ragebot.ragebotSetNoclip(true, character)
	local attackRotation = state.ragebot._ragebotAttackRotation or root.CFrame.Rotation
	local destination = CFrame.new(part.Position) * attackRotation
	local moved = pcall(function()
		state.ragebot.pivotTo(root, destination)
		root.AssemblyLinearVelocity = Vector3.zero
	end)
	return moved
end
state.ragebot.zeroVelocity = function(root)
	if not root then return end
	pcall(function()
		root.AssemblyLinearVelocity = Vector3.zero
	end)
end

-- Read the target fighter's equipped melee IsAttacking() state. The
-- reference's MeleeView implementation checks tick() < _attack_cooldown.
state.ragebot.isEnemyMeleeAttacking = function(targetRoot)
	if not targetRoot or not targetRoot.Parent then return nil end
	local model = targetRoot:FindFirstAncestorOfClass("Model")
	local targetPlayer = model and Players:GetPlayerFromCharacter(model)
	if not targetPlayer then return nil end
	local controller = state.ragebot._fighterController
	if not controller then
		pcall(function()
			local globalEnv = type(getgenv) == "function" and getgenv() or nil
			controller = globalEnv and rawget(globalEnv, "FighterController") or nil
		end)
		if not controller then
			local scripts = LocalPlayer:FindFirstChild("PlayerScripts")
			local controllers = scripts and scripts:FindFirstChild("Controllers")
			local module = controllers and controllers:FindFirstChild("FighterController")
			if module and module:IsA("ModuleScript") then pcall(function() controller = require(module) end) end
		end
		if controller then state.ragebot._fighterController = controller end
	end
	if not controller then return nil end
	local fighter
	pcall(function()
		if type(controller.GetFighter) == "function" then fighter = controller:GetFighter(targetPlayer) end
		if not fighter and controller.StateByPlayer then
			local byPlayer = controller.StateByPlayer
			if type(byPlayer.Get) == "function" then fighter = byPlayer:Get(targetPlayer)
			elseif type(byPlayer.GetState) == "function" then fighter = byPlayer:GetState(targetPlayer) end
		end
	end)
	if not fighter then return nil end
	local contexts = { fighter }
	pcall(function() if fighter.Inner then table.insert(contexts, fighter.Inner) end end)
	pcall(function() if fighter.Context then table.insert(contexts, fighter.Context) end end)
	for _, context in ipairs(contexts) do
		local equipped
		pcall(function()
			local behaviors = context.ItemBehaviors
			if behaviors and type(behaviors.GetEquipped) == "function" then equipped = behaviors:GetEquipped() end
		end)
		if not equipped then
			pcall(function()
				local observer = context.ItemObserver
				if observer and type(observer.EquippedItemAsMelee) == "function" then equipped = observer:EquippedItemAsMelee() end
			end)
		end
		if equipped and type(equipped.IsAttacking) == "function" then
			local ok, value = pcall(equipped.IsAttacking, equipped)
			if ok and type(value) == "boolean" then return value end
		end
	end
	return nil
end

-- Match Kicia's enemy melee check: resolve the target's fighter, obtain its
-- equipped melee through ItemObserver, then use the game's IsDeflecting state.
state.ragebot.isEnemyKatanaDeflecting = function(targetRoot)
	if not targetRoot or not targetRoot.Parent then return false end
	local characterModel = targetRoot:FindFirstAncestorOfClass("Model")
	if not characterModel then return false end
	local targetPlayer = Players:GetPlayerFromCharacter(characterModel)
	if not targetPlayer then return false end

	-- Kicia's target-condition path reads the target fighter's *inner context*,
	-- then asks ItemBehaviors:GetEquipped():IsDeflecting(). ItemObserver is a
	-- different layer and is not consistently present on remote fighters.
	local fighterController = state.ragebot._fighterController
	if not fighterController then
		pcall(function()
			local globalEnv = type(getgenv) == "function" and getgenv() or nil
			local globalController = globalEnv and rawget(globalEnv, "FighterController")
			if globalController then fighterController = globalController end
		end)
		if not fighterController then
			local playerScripts = LocalPlayer:FindFirstChild("PlayerScripts")
			local controllers = playerScripts and playerScripts:FindFirstChild("Controllers")
			local controllerModule = controllers and controllers:FindFirstChild("FighterController")
			if controllerModule and controllerModule:IsA("ModuleScript") then
				pcall(function() fighterController = require(controllerModule) end)
			end
		end
		if fighterController then state.ragebot._fighterController = fighterController end
	end
	if not fighterController then
		state.ragebot._katanaDeflectCheckAvailable = false
		return false
	end

	local fighter
	pcall(function()
		if type(fighterController.GetFighter) == "function" then
			fighter = fighterController:GetFighter(targetPlayer)
		end
		if not fighter and fighterController.StateByPlayer then
			local byPlayer = fighterController.StateByPlayer
			if type(byPlayer.Get) == "function" then
				fighter = byPlayer:Get(targetPlayer)
			elseif type(byPlayer.GetState) == "function" then
				fighter = byPlayer:GetState(targetPlayer)
			end
		end
	end)

	local function checkEquipped(item)
		if not item then return nil end
		local ok, result = pcall(function()
			if type(item.IsDeflecting) == "function" then
				return item:IsDeflecting()
			end
			return nil
		end)
		if ok and type(result) == "boolean" then return result end
		return nil
	end

	if fighter then
		-- Kicia's exact route: innerContext.ItemBehaviors:GetEquipped().
		local contexts = { fighter }
		pcall(function() if fighter.Inner then table.insert(contexts, fighter.Inner) end end)
		pcall(function() if fighter.Context then table.insert(contexts, fighter.Context) end end)
		for _, context in ipairs(contexts) do
			local equipped
			pcall(function()
				local behaviors = context.ItemBehaviors
				if behaviors and type(behaviors.GetEquipped) == "function" then
					equipped = behaviors:GetEquipped()
				end
			end)
			local result = checkEquipped(equipped)
			if result ~= nil then
				state.ragebot._katanaDeflectCheckAvailable = true
				return result
			end

			-- Compatibility with builds exposing the older ItemObserver surface.
			pcall(function()
				local observer = context.ItemObserver
				if observer and type(observer.EquippedItemAsMelee) == "function" then
					equipped = observer:EquippedItemAsMelee()
				end
			end)
			result = checkEquipped(equipped)
			if result ~= nil then
				state.ragebot._katanaDeflectCheckAvailable = true
				return result
			end
		end
	end

	-- Last-resort replicated state fallback for clients without the context API.
	local rawOk, rawResult = pcall(function()
		local playerToFighter = fighterController._player_to_fighter
		local rawFighter = type(playerToFighter) == "table"
			and (playerToFighter[targetPlayer] or playerToFighter[targetPlayer.UserId]) or nil
		local equippedItem = rawFighter and rawFighter.EquippedItem
		local info = equippedItem and equippedItem.Info
		local deflectCooldownEnd = equippedItem and equippedItem._deflect_cooldown
		local deflectCooldown = info and info.DeflectCooldown
		if info and info.Type == "Melee"
			and type(deflectCooldownEnd) == "number"
			and type(deflectCooldown) == "number" then
			return tick() < deflectCooldownEnd - deflectCooldown
		end
		return nil
	end)
	if rawOk and type(rawResult) == "boolean" then
		state.ragebot._katanaDeflectCheckAvailable = true
		return rawResult
	end

	state.ragebot._katanaDeflectCheckAvailable = false
	return false
end

state.ragebot.findNearestEnemy = function(root)
	if not root or not root.Parent then return nil end
	local configuredDistance = state.ragebot.maxDistanceEnabled
		and math.clamp(tonumber(state.ragebot.maxDistance) or 1000, 0, 10000) or 0
	local roundStartCFrame = state.ragebot._roundStartCFrame
	local searchPosition = roundStartCFrame and roundStartCFrame.Position or root.Position
	local bestRoot, bestDistance = nil, configuredDistance == 0 and math.huge or configuredDistance
	for _, player in ipairs(Players:GetPlayers()) do
		-- Exclude confirmed teammates, but do not discard a player merely
		-- because this game build has not replicated a comparable team field.
		local relation = player ~= LocalPlayer and getTeamRelation(LocalPlayer, player) or "teammate"
		local teamAllowed = not state.visuals.teamCheck or relation ~= "teammate"
		if player ~= LocalPlayer and teamAllowed then
			local character = player.Character
			local humanoid = character and character:FindFirstChildOfClass("Humanoid")
			local targetRoot = character and character:FindFirstChild("HumanoidRootPart")
			if humanoid and humanoid.Health > 0 and targetRoot and targetRoot:IsA("BasePart") then
				-- Preserve the round-start search origin. When the optional
				-- distance cap is disabled, no range limit is applied.
				local distance = (targetRoot.Position - searchPosition).Magnitude
				if distance <= bestDistance then
					bestRoot, bestDistance = targetRoot, distance
				end
			end
		end
	end
	return bestRoot
end

state.ragebot.aimAt = function(targetRoot, forceFacingDirection)
	-- The menu's hide pause must not steer the mouse toward the target.
	-- Resume the normal aim path as soon as the menu closes.
	if window and window.Visible then
		state.ragebot._mouseResidual = Vector2.zero
		return
	end
	local localCharacter = LocalPlayer.Character
	local localHumanoid = localCharacter and localCharacter:FindFirstChildOfClass("Humanoid")
	local localRoot = localCharacter and localCharacter:FindFirstChild("HumanoidRootPart")
	if not localHumanoid or localHumanoid.Health <= 0 or not localRoot then return end
	if not targetRoot or not targetRoot.Parent or not Camera then return end
	local character = targetRoot.Parent
	local error
	local desiredDirection
	if state.ragebot.knifeBackstab or forceFacingDirection then
		desiredDirection = targetRoot.CFrame.LookVector
		local localDirection = Camera.CFrame:VectorToObjectSpace(desiredDirection)
		local yaw = math.atan2(localDirection.X, -localDirection.Z)
		local pitch = math.atan2(localDirection.Y,
			math.sqrt(localDirection.X * localDirection.X + localDirection.Z * localDirection.Z))
		local viewport = Camera.ViewportSize
		local focalLength = viewport.Y / (2 * math.tan(math.rad(Camera.FieldOfView) / 2))
		error = Vector2.new(yaw * focalLength, -pitch * focalLength)
	else
		local aimPart = character:FindFirstChild("Head")
			or character:FindFirstChild("HumanoidRootPart")
			or targetRoot
		if not aimPart or not aimPart:IsA("BasePart") then return end
		desiredDirection = aimPart.Position - Camera.CFrame.Position
		if desiredDirection.Magnitude <= 1e-6 then return end
		desiredDirection = desiredDirection.Unit
		local screen = Camera:WorldToViewportPoint(aimPart.Position)
		if screen.Z > 0 then
			error = Vector2.new(screen.X, screen.Y) - crosshairPosition()
		else
			local localDirection = Camera.CFrame:VectorToObjectSpace(desiredDirection)
			local yaw = math.atan2(localDirection.X, -localDirection.Z)
			local pitch = math.atan2(localDirection.Y,
				math.sqrt(localDirection.X * localDirection.X + localDirection.Z * localDirection.Z))
			local viewport = Camera.ViewportSize
			local focalLength = viewport.Y / (2 * math.tan(math.rad(Camera.FieldOfView) / 2))
			error = Vector2.new(yaw * focalLength, -pitch * focalLength)
		end
	end

	-- Zero smoothing: apply the full mouse correction and point the camera
	-- directly along the same desired direction while preserving its position.
	state.ragebot._mouseResidual = Vector2.zero
	local stepX, stepY = truncate(error.X), truncate(error.Y)
	if stepX ~= 0 or stepY ~= 0 then
		moveMouseRelative(stepX, stepY)
	end
	if desiredDirection and desiredDirection.Magnitude > 1e-6 then
		pcall(function()
			local cameraPosition = Camera.CFrame.Position
			Camera.CFrame = CFrame.lookAt(cameraPosition, cameraPosition + desiredDirection)
		end)
	end
end

state.ragebot.teleportAboveEnemy = function(root, targetRoot)
	if not targetRoot or not targetRoot.Parent then return false end
	local verticalOffset = math.clamp(tonumber(state.ragebot.distanceFromPlayer) or 3, -10, 30)
	local destination = targetRoot.Position + Vector3.new(0, verticalOffset, 0)
	local ok = pcall(function()
		local attackRotation = state.ragebot._ragebotAttackRotation or root.CFrame.Rotation
		local targetCFrame = CFrame.new(destination) * attackRotation
		state.ragebot.pivotTo(root, targetCFrame)
		root.AssemblyLinearVelocity = Vector3.zero
	end)
	if ok then state.ragebot.aimAt(targetRoot) end
	return ok
end

state.ragebot.isWithinAttackPosition = function(root, targetRoot, now)
	if not root or not root.Parent or not targetRoot or not targetRoot.Parent then return false end
	if state.ragebot.knifeBackstab then
		-- Keep the existing melee reach check; ranged attacks fire as soon as
		-- the attack phase begins, without a ping-marker position gate.
		return (targetRoot.Position - root.Position).Magnitude <= 7.5
	end
	return true
end


state.ragebot.teleportBehindEnemy = function(root, targetRoot)
	if not targetRoot or not targetRoot.Parent then return false end
	-- The enemy's LookVector points forward, so its negative is directly behind.
	-- Offset by both root-part half-depths so the local root sits just behind,
	-- rather than inside the target's root part.
	local behindDistance = (targetRoot.Size.Z + root.Size.Z) * 0.5 + 0.15
	local destination = targetRoot.Position - targetRoot.CFrame.LookVector * behindDistance
	local attackRotation = state.ragebot._ragebotAttackRotation or root.CFrame.Rotation
	local targetTransform = CFrame.new(destination) * attackRotation
	local ok = pcall(function()
		-- Pivot the full character model to the backstab transform.
		local character = root:FindFirstAncestorOfClass("Model")
		if character then
			state.ragebot.pivotTo(root, targetTransform)
		else
			error("Character model is unavailable")
		end
		root.AssemblyLinearVelocity = Vector3.zero
	end)
	-- Match Knife mode's camera-facing behavior: copy the target's forward
	-- direction, without aiming at its position or selecting a body part.
	if ok then state.ragebot.aimAt(targetRoot, true) end
	return ok
end

state.ragebot.readAmmo = function()
	local character = LocalPlayer.Character
	local fighter = nil
	local fighterController = nil
	local playerScripts = LocalPlayer:FindFirstChild("PlayerScripts")
	local controllers = playerScripts and playerScripts:FindFirstChild("Controllers")
	local controllerModule = controllers and controllers:FindFirstChild("FighterController")

	-- Follow the game's own equipped-item model before looking for a Tool.
	pcall(function()
		if type(getgenv) == "function" then
			local globalController = rawget(getgenv(), "FighterController")
			if globalController and globalController.GetFighter then
				fighterController = globalController
			end
		end
	end)
	if not fighterController and controllerModule then
		pcall(function()
			if controllerModule:IsA("ModuleScript") then
				fighterController = require(controllerModule)
			else
				fighterController = controllerModule
			end
		end)
	end
	pcall(function()
		if fighterController and fighterController.GetFighter then
			fighter = fighterController:GetFighter(LocalPlayer)
		end
	end)

	local equippedItem = fighter and fighter.EquippedItem or nil
	local equippedName = equippedItem and tostring(equippedItem.Name or "") or ""
	local equippedTool = nil

	-- Prefer the Tool whose name matches FighterController.EquippedItem.
	-- FindFirstChildOfClass("Tool") alone can return a stale/other Tool when
	-- more than one Tool is parented to the character.
	if character then
		if equippedName ~= "" then
			local candidate = character:FindFirstChild(equippedName)
			if candidate and candidate:IsA("Tool") then
				equippedTool = candidate
			end
		end
		if not equippedTool then
			for _, child in ipairs(character:GetChildren()) do
				if child:IsA("Tool") and child:GetAttribute("Equipped") == true then
					equippedTool = child
					break
				end
			end
		end
		if not equippedTool and equippedName == "" then
			equippedTool = character:FindFirstChildOfClass("Tool")
		end
	end

	local currentItem = equippedItem or equippedTool
	state.ragebot._equippedTool = currentItem
	state.ragebot._equippedWeapon = equippedName ~= "" and equippedName or (equippedTool and equippedTool.Name or "None")

	local count = nil
	local ammoText = ""
	local ammoSource = "Tool.Ammo"

	-- The reference hub's magazine source is the direct Ammo child of the
	-- currently held character Tool, not a recursive search through reserves.
	local ammoValue = equippedTool and equippedTool:FindFirstChild("Ammo")
	if ammoValue then
		pcall(function()
			count = tonumber(ammoValue.Value)
		end)
	end

	-- Some game builds expose the active item's ammo through its item object.
	if count == nil and equippedItem then
		pcall(function()
			local itemAmmo = equippedItem.Ammo
			if typeof(itemAmmo) == "Instance" then
				count = tonumber(itemAmmo.Value)
			elseif itemAmmo ~= nil then
				count = tonumber(itemAmmo)
			end
		end)
		if count == nil then
			pcall(function()
				if type(equippedItem.Get) == "function" then
					local itemAmmo = equippedItem:Get("Ammo")
					if typeof(itemAmmo) == "Instance" then
						count = tonumber(itemAmmo.Value)
					elseif itemAmmo ~= nil then
						count = tonumber(itemAmmo)
					end
				end
			end)
		end
	end

	if count == nil then
		-- Only use the equipped-display counter when it can be associated with
		-- the current fighter item; otherwise a stale primary counter is unsafe.
		local playerGui = LocalPlayer:FindFirstChildOfClass("PlayerGui")
		local mainGui = playerGui and playerGui:FindFirstChild("MainGui")
		local mainFrame = mainGui and mainGui:FindFirstChild("MainFrame")
		local fighterInterfaces = mainFrame and mainFrame:FindFirstChild("FighterInterfaces")
		local fighterInterface = fighterInterfaces and fighterInterfaces:FindFirstChild(LocalPlayer.Name)
		local bottomRight = fighterInterface and fighterInterface:FindFirstChild("BottomRight")
		local bottomContainer = bottomRight and bottomRight:FindFirstChild("Container")
		local hotbar = bottomContainer and bottomContainer:FindFirstChild("Hotbar")
		local hotbarContainer = hotbar and hotbar:FindFirstChild("Container")
		local equippedDisplay = hotbarContainer and hotbarContainer:FindFirstChild("EquippedDisplay")
		local display = equippedDisplay and equippedDisplay:FindFirstChild("EquippedDisplay")
		local displayContainer = display and display:FindFirstChild("Container")
		local details = displayContainer and displayContainer:FindFirstChild("Details")
		local ammoContainer = details and details:FindFirstChild("AmmoContainer")
		local ammo = ammoContainer and ammoContainer:FindFirstChild("Ammo")
		local title = ammo and ammo:FindFirstChild("Title")
		local displayName = ""
		pcall(function()
			local nameLabel = details and (details:FindFirstChild("ItemName") or details:FindFirstChild("Name") or details:FindFirstChild("Title"))
			if nameLabel and nameLabel:IsA("TextLabel") then displayName = tostring(nameLabel.Text or "") end
		end)
		local displayMatches = equippedName == "" or displayName == equippedName
		if title and displayMatches then
			ammoText = tostring(title.Text or "")
			local plainAmmo = ammoText:gsub("<[^>]->", ""):gsub("^%s+", "")
			count = tonumber(plainAmmo:match("^(%d+)"))
			ammoSource = "EquippedDisplay UI"
		else
			ammoSource = "No matching equipped ammo counter"
		end
	end

	-- No ammo-bearing Tool/counter means a melee or utility item: treat it as 20.
	if count == nil then
		count = 20
		if ammoText == "" then ammoText = "20 (fallback)" end
	end
	state.ragebot._ammoRaw = ammoText ~= "" and ammoText or tostring(count)
	state.ragebot._ammoDisplay = tostring(count)
	state.ragebot._ammoSource = ammoSource
	state.ragebot._ammoCount = count
	return count
end

-- Attack/hide-scoped network ownership position guard.
-- Simulation radius is refreshed once per second while the cycle is active.
;(function()
	local env = (getgenv and getgenv()) or _G
	local ownership = env.__SuitePositionGuard
	if type(ownership) ~= "table" then
		ownership = {}
		env.__SuitePositionGuard = ownership
	end
	ownership.active = false
	ownership.ownsRoot = false
	ownership.character = LocalPlayer.Character
	ownership.nextClaim = 0
	ownership.lastOwned = nil
	ownership.canSetHidden = typeof(sethiddenproperty) == "function"
	ownership.canCheckOwner = typeof(isnetworkowner) == "function"
	if not ownership.canSetHidden then
		warn("[NETOWN] sethiddenproperty missing; cannot raise simulation radius.")
	end
	if not ownership.canCheckOwner then
		warn("[NETOWN] isnetworkowner missing; ownership status will not be reported.")
	end
	local function claimRadius()
		if not ownership.canSetHidden then return end
		pcall(sethiddenproperty, LocalPlayer, "SimulationRadius", math.huge)
		pcall(sethiddenproperty, LocalPlayer, "MaximumSimulationRadius", math.huge)
	end
	state.ragebot.positionGuardStep = function()
		local rage = state.ragebot
		local character = LocalPlayer.Character
		local humanoid = character and character:FindFirstChildOfClass("Humanoid")
		local root = character and character:FindFirstChild("HumanoidRootPart")
		local active = rage.enabled == true and rage._statusActive == true
			and rage._ragebotWasActive == true
			and (rage._ragebotPhase == "attack" or rage._ragebotPhase == "hide")
			and rage._ragebotRoundActive == true and rage._roundGate == true
			and state.windowFocused == true and humanoid ~= nil
			and humanoid.Health > 0 and root ~= nil
		if active ~= ownership.active then
			ownership.nextClaim = 0
			ownership.lastOwned = nil
		end
		ownership.active = active
		ownership.character = character
	end
	state.ragebot.positionGuardStop = function()
		ownership.active = false
		ownership.ownsRoot = false
		ownership.character = LocalPlayer.Character
		ownership.lastOwned = nil
		ownership.nextClaim = 0
	end
	ownership.connection = RunService.Heartbeat:Connect(function()
		if not ownership.active then
			ownership.lastOwned = nil
			ownership.ownsRoot = false
			return
		end
		local now = os.clock()
		if now >= ownership.nextClaim then
			ownership.nextClaim = now + 1
			claimRadius()
		end
		if not ownership.canCheckOwner then return end
		local character = LocalPlayer.Character
		local root = character and character:FindFirstChild("HumanoidRootPart")
		if not root then
			ownership.lastOwned = nil
			ownership.ownsRoot = false
			return
		end
		local ok, owned = pcall(isnetworkowner, root)
		if ok then
			ownership.ownsRoot = owned == true
			if owned ~= ownership.lastOwned then
				ownership.lastOwned = owned
				warn("[NETOWN] Client owns HumanoidRootPart: " .. tostring(owned))
			end
		end
	end)
	warn("[NETOWN] Position guard ready; it runs only during Ragebot attack/hide.")
end)()

state.ragebot.resetCycle = function()
	if state.ragebot.positionGuardStop then state.ragebot.positionGuardStop() end
	state.ragebot.clearServerCFrame()
	-- Clear the Ragebot override so normal Silent Aim can resume cleanly.
	silentHookState.ragebotTarget = nil
	-- Ragebot does not own camera state; reset only its accumulated mouse fraction.
	state.ragebot._mouseResidual = Vector2.zero
	state.ragebot._cameraOverrideActive = false
	state.ragebot._statusActive = false
	state.ragebot._attackTargetRoot = nil
	state.ragebot._statusTarget = nil
	state.ragebot._katanaDeflectPaused = false
	state.ragebot._katanaDeflectResumePhase = nil
	state.ragebot._katanaDeflectResumeRemaining = nil
	state.ragebot._ammoWasEmpty = false
	state.ragebot._ammoReloadWaiting = false
	state.ragebot._ammoLastObserved = nil
	state.ragebot._ammoLastIncreaseAt = nil
	state.ragebot._lastAmmoTool = nil
	state.ragebot.ragebotSetClickSpam(false)
	state.ragebot.ragebotSetMouseHeld(false)
	state.ragebot.ragebotSetNoclip(false)
	state.ragebot._ragebotWasActive = false
	state.ragebot._ragebotEngaged = false
	state.ragebot._ragebotPhase = "hide"
	state.ragebot._ragebotAttackIntroPending = false
	state.ragebot._ragebotAttackIntroUntil = 0
	state.ragebot._ragebotAttackFireAfter = 0
	state.ragebot._ragebotNextNativeAttackAt = 0
	state.ragebot._ragebotAttackPart = nil
	state.ragebot._ragebotPhaseEndsAt = 0
	state.ragebot._ragebotOriginalCFrame = nil
	state.ragebot._ragebotVoidHidePosition = nil
	state.ragebot._ragebotHidePart = nil
	state.ragebot._ragebotLastHealth = nil
	state.ragebot._ragebotReturnedToOriginal = false
end
ragebotCleanup = state.ragebot.resetCycle

do
-- Round-state tracker is stored on Ragebot so the outer chunk allocates
-- no helper locals; each callback compiles in its own function register frame.
state.ragebot._roundTracker = state.ragebot._roundTracker or {}
state.ragebot._roundTracker.duelState = state.ragebot._roundTracker.duelState
state.ragebot._roundTracker.scanAt = state.ragebot._roundTracker.scanAt or 0
state.ragebot._roundTracker.connection = state.ragebot._roundTracker.connection
state.ragebot._roundTracker.lastScanResult = state.ragebot._roundTracker.lastScanResult or "not scanned"
state.ragebot._roundTracker.lastReadResult = state.ragebot._roundTracker.lastReadResult or "not read"

-- Resolve methods through normal indexing as well as raw metatable lookup.
-- Some game builds use a function-valued __index, which the old table-only
-- lookup could never see even though object.GetRoundStatus was callable.
local function roundTrackerMethod(object, methodName)
	local ok, method = pcall(function() return object[methodName] end)
	if ok and type(method) == "function" then return method end
	local mt
	pcall(function() mt = getmetatable(object) end)
	local index = type(mt) == "table" and rawget(mt, "__index") or nil
	if type(index) == "table" then
		method = rawget(index, methodName)
		if type(method) == "function" then return method end
	end
	return nil
end

state.ragebot._roundTracker.bindStatusSignal = function(duelState)
	if state.ragebot._roundTracker.connection then
		pcall(function() state.ragebot._roundTracker.connection:Disconnect() end)
		state.ragebot._roundTracker.connection = nil
	end
	local signalGetter = roundTrackerMethod(duelState, "RoundStatusChangedSignal")
	if type(signalGetter) ~= "function" then return end
	local signalOk, signal = pcall(signalGetter, duelState)
	if signalOk and signal then
		pcall(function()
			state.ragebot._roundTracker.connection = connect(signal, function()
				state.ragebot._roundStatusSignalChangedAt = os.clock()
			end)
		end)
	end
end

state.ragebot._roundTracker.find = function()
	-- Deliberately avoid getgc scans here: executor-wide heap enumeration can
	-- stall or crash the client during/after the intro on large game builds.
	state.ragebot._roundTracker.lastScanResult = "heap scan disabled to prevent client freeze"
	return nil
end
state.ragebot._roundTracker.read = function()
	-- Keep Ragebot safely idle until a non-blocking round-state source exists.
	state.ragebot._roundTracker.lastReadResult = "safe mode: heap discovery disabled"
	return nil
end
end
local function ragebotIdleReset()
	-- Before a round starts, leave the feature completely idle. Only perform
	-- cleanup once when transitioning out of an active cycle; do not repeatedly
	-- send mouse-up events, rewrite noclip state, or touch the hook every frame.
	local needsReset = state.ragebot._ragebotWasActive
		or state.ragebot._ragebotEngaged
		or state.ragebot._ragebotClickSpamActive
		or state.ragebot._ragebotMouseHeld
		or silentHookState.ragebotTarget ~= nil
		or next(state.ragebot._ragebotNoclipOriginal or {}) ~= nil
	if needsReset then
		-- Return from Voidhide/attack positioning before resetCycle discards the
		-- anchor. This also covers bind-off and target-loss transitions.
		local character = LocalPlayer.Character
		local humanoid = character and character:FindFirstChildOfClass("Humanoid")
		local root = character and character:FindFirstChild("HumanoidRootPart")
		local returnCFrame = state.ragebot._ragebotOriginalCFrame or state.ragebot._roundStartCFrame
		if state.ragebot._ragebotEngaged and not state.ragebot._ragebotReturnedToOriginal
			and returnCFrame and humanoid and humanoid.Health > 0 and root then
			pcall(function()
				state.ragebot.pivotTo(root, returnCFrame)
				root.AssemblyLinearVelocity = Vector3.zero
			end)
			state.ragebot._ragebotReturnedToOriginal = true
		end
		state.ragebot.resetCycle()
	end
	state.ragebot._statusActive = false
	state.ragebot._statusTarget = nil
	state.ragebot._attackTargetRoot = nil
	if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
end

state.ragebot._deathOverride = function()
	-- Death is an unconditional hard stop, independent of the round timer,
	-- result UI, enabled toggle, or current keybind state. Make the cleanup
	-- idempotent so a dead character does not trigger it again every frame.
	local needsReset = not state.ragebot._ragebotDeathLatched
		or state.ragebot._ragebotRoundActive
		or state.ragebot._roundGate
		or state.ragebot._ragebotWasActive
		or state.ragebot._ragebotClickSpamActive
		or state.ragebot._ragebotMouseHeld
		or next(state.ragebot._ragebotNoclipOriginal or {}) ~= nil
	state.ragebot._ragebotDeathLatched = true
	state.ragebot._ragebotDeathCharacter = LocalPlayer.Character
	state.ragebot._ragebotRoundActive = false
	state.ragebot._roundGate = false
	state.ragebot._skipServerCFrameRestore = true
	if needsReset then state.ragebot.resetCycle() end
	state.ragebot._statusActive = false
	state.ragebot._statusTarget = nil
	state.ragebot._attackTargetRoot = nil
	if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
end

local function bindRagebotDeath(character)
	if not character then return end
	local humanoid = character:FindFirstChildOfClass("Humanoid")
	if not humanoid then
		local ok, found = pcall(function() return character:WaitForChild("Humanoid", 5) end)
		if ok then humanoid = found end
	end
	if humanoid then connect(humanoid.Died, state.ragebot._deathOverride) end
end
bindRagebotDeath(LocalPlayer.Character)
connect(LocalPlayer.CharacterAdded, function(character)
	task.defer(function()
		bindRagebotDeath(character)
	end)
end)

state.ragebot._applyConfig = function(data)
	if type(data) ~= "table" then return false end
	local setters = state.ragebot._configSetters
	if type(setters) == "table" then
		-- Apply in the same order as the visible Ragebot controls, preserving
		-- their validation and cross-setting side effects.
		for _, key in ipairs({ "hideDuringAttack", "knifeBackstab", "enabled", "statusEnabled", "adapt", "hideIntervalMs", "attackIntervalMs", "shootAutomatically", "voidhide", "distanceFromPlayer", "maxDistanceEnabled", "maxDistance" }) do
			if data[key] ~= nil and type(setters[key]) == "function" then
				local ok, err = pcall(setters[key], restoreValue(state.ragebot[key], data[key]))
				if not ok and type(warn) == "function" then warn("[SUITE] Ragebot setting apply failed (" .. key .. "): " .. tostring(err)) end
			end
		end
	end
	if type(data.bind) == "table" then
		mergeSection(state.ragebot.bind, { key = data.bind.key, mode = data.bind.mode })
		state.ragebot.bind.toggled = false
		state.ragebot.bind.holding = false
	end
	state.ragebot.hideIntervalMs = math.clamp(tonumber(state.ragebot.hideIntervalMs) or 0, 0, 5000)
	state.ragebot.attackIntervalMs = math.clamp(tonumber(state.ragebot.attackIntervalMs) or 80, 0, 5000)
	state.ragebot.distanceFromPlayer = math.clamp(tonumber(state.ragebot.distanceFromPlayer) or 0, -10, 30)
	state.ragebot.maxDistance = math.clamp(tonumber(state.ragebot.maxDistance) or 1000, 0, 10000)
	return true
end

state.ragebot.step = function()
	-- Silent Aim redirection is active only during the Ragebot attack interval.
	silentHookState.ragebotTarget = nil
	local playerGui = LocalPlayer:FindFirstChildOfClass("PlayerGui")
	local mainGui = playerGui and playerGui:FindFirstChild("MainGui")
	local mainFrame = mainGui and mainGui:FindFirstChild("MainFrame")
	local duelInterfaces = mainFrame and mainFrame:FindFirstChild("DuelInterfaces")
	local duelInterface = duelInterfaces and duelInterfaces:FindFirstChild("DuelInterface")
	local duelTop = duelInterface and duelInterface:FindFirstChild("Top")
	local timer = duelTop and duelTop:FindFirstChild("Timer")
	local timerNumbers = timer and timer:FindFirstChild("Numbers")
	local timerFull = timerNumbers and timerNumbers:FindFirstChild("Full")
	local timerValue = timerFull and timerFull:FindFirstChild("Value")
	local timerText = timerValue and tostring(timerValue.Text or "") or ""
	local timerMinutes, timerSecondsPart = timerText:match("^(%d+):(%d%d)$")
	local timerTotalSeconds = timerMinutes and (tonumber(timerMinutes) * 60 + tonumber(timerSecondsPart)) or nil
	state.ragebot._roundStatusKnown = timerText ~= ""
	-- Arm Ragebot when the round timer is anywhere from 1:30 down through 0:20.
	local timerInStartWindow = timerTotalSeconds ~= nil and timerTotalSeconds <= 90 and timerTotalSeconds >= 20
	local roundResult = duelTop and duelTop:FindFirstChild("RoundResult")
	local resultStatus = roundResult and roundResult:FindFirstChild("Container")
	resultStatus = resultStatus and resultStatus:FindFirstChild("Background")
	resultStatus = resultStatus and resultStatus:FindFirstChild("Status")
	local resultText = resultStatus and string.upper(tostring(resultStatus.Text or "")) or ""
	local resultShown = roundResult ~= nil and roundResult.Visible
		and (resultText == "WON" or resultText == "LOST")

	local character = LocalPlayer.Character
	local humanoid = character and character:FindFirstChildOfClass("Humanoid")
	local root = character and character:FindFirstChild("HumanoidRootPart")

	-- Death ends the current Ragebot round just like WON/LOST. Keep the death
	-- latch through respawn so Ragebot cannot restart during the same round;
	-- clear it only after the timer leaves the active round-start window.
	local playerDead = humanoid == nil or humanoid.Health <= 0 or root == nil
	if playerDead then
		-- Death always overrides the timer, even if Ragebot had not armed yet.
		state.ragebot._ragebotDeathLatched = true
		state.ragebot._ragebotRoundActive = false
		state.ragebot._roundGate = false
		-- Do not let resetCycle restore a staged pre-death CFrame onto the
		-- dead character. Death must stop movement, not trigger a final move.
		state.ragebot._skipServerCFrameRestore = true
		state.ragebot.resetCycle()
		state.ragebot._statusActive = false
		state.ragebot._statusTarget = nil
		state.ragebot._attackTargetRoot = nil
		if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
		return
	end
	if state.ragebot._ragebotDeathLatched then
		state.ragebot.resetCycle()
		state.ragebot._statusActive = false
		state.ragebot._statusTarget = nil
		state.ragebot._attackTargetRoot = nil
		if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
		if timerInStartWindow then return end
		state.ragebot._ragebotDeathLatched = false
	end

	-- The live Top.RoundResult status is the authoritative per-round outcome.
	-- Only a visible WON/LOST result ends the armed round; hidden stale text is ignored.
	if state.ragebot._ragebotRoundActive and resultShown then
		-- Return to the position captured at the 1:30 start, before clearing cycle state.
		if state.ragebot.enabled == true and bindActive(state.ragebot.bind)
			and root and state.ragebot._roundStartCFrame then
			pcall(function()
				state.ragebot.pivotTo(root, state.ragebot._roundStartCFrame)
				root.AssemblyLinearVelocity = Vector3.zero
					end)
		end
		state.ragebot._ragebotResultLatched = true
		state.ragebot._ragebotRoundActive = false
		state.ragebot._roundGate = false
		state.ragebot._resultTimerMovedOffStart = false
		state.ragebot.resetCycle()
		state.ragebot._statusActive = false
		state.ragebot._statusTarget = nil
		if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
		return
	end

	-- After a result, ignore timer values until the timer has moved away from
	-- 1:30. A later value in the 1:30-to-0:20 window starts the next round.
	if state.ragebot._ragebotResultLatched then
		if timerText ~= "" and timerText ~= "1:30" then
			state.ragebot._resultTimerMovedOffStart = true
		end
		if state.ragebot._resultTimerMovedOffStart
			and timerInStartWindow and not resultShown then
			state.ragebot._ragebotResultLatched = false
			state.ragebot._roundStartCFrame = root and root.CFrame or nil
			state.ragebot._ragebotRoundActive = true
			state.ragebot._resultTimerMovedOffStart = false
			-- Config values are already applied immediately when the config is loaded.
		else
			state.ragebot.resetCycle()
			state.ragebot._statusActive = false
			state.ragebot._statusTarget = nil
			if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
			return
		end
	elseif not state.ragebot._ragebotRoundActive then
		-- The timer never carries a stale value between rounds in this game:
		-- arm immediately when the live timer reads 1:30.
		if timerInStartWindow and not resultShown then
			state.ragebot._roundStartCFrame = root and root.CFrame or nil
			state.ragebot._ragebotRoundActive = true
			-- Config values are already applied immediately when the config is loaded.
		else
			state.ragebot.resetCycle()
			state.ragebot._statusActive = false
			state.ragebot._statusTarget = nil
			if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
			return
		end
	end

	-- The gate stays closed until both the 1:30 round start and an enemy
	-- are detected. The live RoundResult WON/LOST status closes it immediately.

	if resultShown and state.ragebot._ragebotRoundActive then
		-- Win/Lose text can be detected before the results frame becomes visible.
		if state.ragebot.enabled == true and bindActive(state.ragebot.bind)
			and root and state.ragebot._roundStartCFrame then
			pcall(function()
				state.ragebot.pivotTo(root, state.ragebot._roundStartCFrame)
				root.AssemblyLinearVelocity = Vector3.zero
					end)
		end
		state.ragebot._ragebotResultLatched = true
		state.ragebot._ragebotRoundActive = false
		state.ragebot._resultTimerMovedOffStart = false
	end

	local targetRoot = root and state.ragebot.findNearestEnemy(root) or nil
	state.ragebot._roundGate = state.ragebot._ragebotRoundActive == true
		and targetRoot ~= nil
	if not state.ragebot._roundGate then
		ragebotIdleReset()
		return
	end

	-- From this point onward the round has started, the result is not final,
	-- and the local character is alive. Ragebot may now inspect targets or act.
	silentHookState.ragebotTarget = nil

	local active = state.ragebot._roundGate and state.ragebot.enabled and state.windowFocused
		and bindActive(state.ragebot.bind)
	active = active and humanoid ~= nil and humanoid.Health > 0 and root ~= nil
	state.ragebot._statusActive = active

	if not active then
		ragebotIdleReset()
		return
	end

	state.ragebot._statusTarget = targetRoot and Players:GetPlayerFromCharacter(targetRoot.Parent) or nil
	state.ragebot._attackTargetRoot = targetRoot
	if not targetRoot then
		state.ragebot._attackTargetRoot = nil
		state.ragebot.ragebotSetMouseHeld(false)
		state.ragebot.ragebotSetNoclip(false)
		if state.ragebot._ragebotEngaged and state.ragebot._ragebotOriginalCFrame and not state.ragebot._ragebotReturnedToOriginal then
			pcall(function()
				state.ragebot.pivotTo(root, state.ragebot._ragebotOriginalCFrame)
				root.AssemblyLinearVelocity = Vector3.zero
					end)
			state.ragebot._ragebotReturnedToOriginal = true
		end
		state.ragebot._ragebotWasActive = false
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotPhaseEndsAt = 0
		return
	end

	local now = os.clock()
	local menuIsOpen = window and window.Visible == true
	local currentPingSeconds = 0
	pcall(function()
		currentPingSeconds = math.max(0, tonumber(LocalPlayer:GetNetworkPing()) or 0)
	end)
	state.ragebot._currentPingSeconds = currentPingSeconds
	if menuIsOpen then
		-- Keep Ragebot's hide behavior running while the menu is open, but
		-- freeze the attack cycle until the menu closes.
		state.ragebot._menuHidePaused = true
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotPhaseEndsAt = math.huge
		state.ragebot._ragebotAttackIntroPending = false
		state.ragebot._ragebotAttackPart = nil
		state.ragebot.ragebotSetClickSpam(false)
	elseif state.ragebot._menuHidePaused then
		state.ragebot._menuHidePaused = false
		state.ragebot._ragebotPhase = "attack"
		state.ragebot._ragebotAttackStartedAt = now
		state.ragebot._ragebotAttackIntroPending = state.ragebot.hideDuringAttack
		state.ragebot._ragebotAttackIntroUntil = now + 0.001
		state.ragebot._ragebotAttackFireAfter = now + currentPingSeconds
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = now + (state.ragebot.adapt == true and math.clamp((currentPingSeconds * 1000 + 20 < 150) and math.random(150, 162) or (currentPingSeconds * 1000 + 20), 80, 5000) or math.clamp(tonumber(state.ragebot.attackIntervalMs) or 0, 0, 5000)) / 1000
	end
	if not state.ragebot._ragebotWasActive then
		if not state.ragebot._ragebotOriginalCFrame then
			state.ragebot._ragebotOriginalCFrame = state.ragebot._roundStartCFrame or root.CFrame
		end
		state.ragebot._ragebotReturnedToOriginal = false
		state.ragebot._ragebotLastHealth = humanoid.Health
		state.ragebot._ragebotEngaged = true
		state.ragebot._ragebotWasActive = true
		state.ragebot._ragebotPhase = "attack"
		state.ragebot._ragebotAttackStartedAt = now
		state.ragebot._ragebotAttackIntroPending = state.ragebot.hideDuringAttack
		state.ragebot._ragebotAttackIntroUntil = now + 0.001
		state.ragebot._ragebotAttackFireAfter = now + currentPingSeconds
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = now + (state.ragebot.adapt == true and math.clamp((currentPingSeconds * 1000 + 20 < 150) and math.random(150, 162) or (currentPingSeconds * 1000 + 20), 80, 5000) or math.clamp(tonumber(state.ragebot.attackIntervalMs) or 0, 0, 5000)) / 1000
	end

	local adaptMode = state.ragebot.adapt == true
	local pingBasedAttackInterval = currentPingSeconds * 1000 + 20
	if adaptMode and pingBasedAttackInterval < 150 then
		pingBasedAttackInterval = math.random(150, 162)
	end
	local adaptiveAttackInterval = adaptMode
		and math.clamp(pingBasedAttackInterval, 80, 5000)
		or math.clamp(tonumber(state.ragebot.attackIntervalMs) or 80, 0, 5000)
	local adaptiveHideInterval = adaptMode
		and math.random(493, 2101)
		or math.clamp(tonumber(state.ragebot.hideIntervalMs) or 0, 0, 5000)

	state.ragebot._ammoCount = state.ragebot.readAmmo()
	local currentAmmoTool = state.ragebot._equippedTool
	local ammoWeaponChanged = currentAmmoTool ~= state.ragebot._lastAmmoTool
	if ammoWeaponChanged then
		state.ragebot._lastAmmoTool = currentAmmoTool
	end

	-- Empty ammo holds Ragebot hidden. After the final ammo increase, require
	-- a full 1.5 seconds with no further increase, then begin a fresh hide interval.
	if state.ragebot._ammoCount < 1 then
		state.ragebot._ammoWasEmpty = true
		state.ragebot._ammoReloadWaiting = true
		state.ragebot._ammoLastObserved = state.ragebot._ammoCount
		state.ragebot._ammoLastIncreaseAt = nil
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotAttackIntroPending = false
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = math.huge
		state.ragebot.ragebotSetClickSpam(false)
	elseif state.ragebot._ammoReloadWaiting then
		local previousAmmo = tonumber(state.ragebot._ammoLastObserved)
		if previousAmmo == nil or state.ragebot._ammoCount > previousAmmo then
			state.ragebot._ammoLastIncreaseAt = now
		end
		state.ragebot._ammoLastObserved = state.ragebot._ammoCount
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotAttackIntroPending = false
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = math.huge
		state.ragebot.ragebotSetClickSpam(false)
		if state.ragebot._ammoLastIncreaseAt and now - state.ragebot._ammoLastIncreaseAt >= 1.5 then
			state.ragebot._ammoReloadWaiting = false
			state.ragebot._ammoWasEmpty = false
			state.ragebot._ragebotPhase = "hide"
			state.ragebot._ragebotPhaseEndsAt = now + adaptiveHideInterval / 1000
		end
	end

	-- Pause the normal attack cycle while the current enemy is deflecting.
	-- Keep the avatar in the existing hide phase and resume only after the
	-- game's own melee IsDeflecting() state becomes false.
	local targetDeflecting = not state.ragebot.knifeBackstab
		and state.ragebot.isEnemyKatanaDeflecting(targetRoot)
	if targetDeflecting then
		-- Save the exact phase and remaining time once, then freeze the cycle
		-- while the target's katana is actively deflecting.
		if not state.ragebot._katanaDeflectPaused then
			state.ragebot._katanaDeflectResumePhase = state.ragebot._ragebotPhase
			state.ragebot._katanaDeflectResumeRemaining = math.max(0, state.ragebot._ragebotPhaseEndsAt - now)
		end
		state.ragebot._katanaDeflectPaused = true
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotAttackIntroPending = false
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = math.huge
		state.ragebot.ragebotSetClickSpam(false)
	elseif state.ragebot._katanaDeflectPaused then
		-- Resume the interrupted phase rather than forcing a fresh attack phase.
		state.ragebot._katanaDeflectPaused = false
		state.ragebot._ragebotPhase = state.ragebot._katanaDeflectResumePhase or "attack"
		state.ragebot._ragebotAttackIntroPending = state.ragebot._ragebotPhase == "attack" and state.ragebot.hideDuringAttack
		state.ragebot._ragebotAttackIntroUntil = now + 0.001
		state.ragebot._ragebotAttackFireAfter = now + currentPingSeconds
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = now + (tonumber(state.ragebot._katanaDeflectResumeRemaining) or 0)
		state.ragebot._katanaDeflectResumePhase = nil
		state.ragebot._katanaDeflectResumeRemaining = nil
		state.ragebot.ragebotSetClickSpam(false)
	end

	-- A target ForceField takes priority over the timed cycle: remain hidden
	-- for as long as it exists, then begin an attack interval immediately.
	local targetCharacter = targetRoot and targetRoot.Parent
	local targetForceField = targetCharacter and targetCharacter:FindFirstChildWhichIsA("ForceField", true)
	if targetForceField then
		state.ragebot._forceFieldPaused = true
		state.ragebot._ragebotPhase = "hide"
		state.ragebot._ragebotPhaseEndsAt = math.huge
		state.ragebot._ragebotAttackIntroPending = false
		state.ragebot._ragebotAttackPart = nil
		state.ragebot.ragebotSetClickSpam(false)
	elseif state.ragebot._forceFieldPaused and not targetDeflecting then
		state.ragebot._forceFieldPaused = false
		state.ragebot._ragebotPhase = "attack"
		state.ragebot._ragebotAttackStartedAt = now
		state.ragebot._ragebotAttackIntroPending = state.ragebot.hideDuringAttack
		state.ragebot._ragebotAttackIntroUntil = now + 0.001
		state.ragebot._ragebotAttackFireAfter = now + currentPingSeconds
		state.ragebot._ragebotAttackPart = nil
		state.ragebot._ragebotPhaseEndsAt = now + adaptiveAttackInterval / 1000
	end
	-- Without a ForceField, use an attack-first cycle followed by the hide interval.
	if not targetForceField and not state.ragebot._forceFieldPaused
		and state.ragebot._ammoCount >= 1 and now >= state.ragebot._ragebotPhaseEndsAt then
		if state.ragebot._ragebotPhase == "hide" then
			state.ragebot._ragebotPhase = "attack"
			state.ragebot._ragebotAttackStartedAt = now
			state.ragebot._ragebotAttackIntroPending = state.ragebot.hideDuringAttack
			state.ragebot._ragebotAttackIntroUntil = now + 0.001
			state.ragebot._ragebotAttackFireAfter = now + currentPingSeconds
			state.ragebot._ragebotAttackPart = nil
			state.ragebot._ragebotPhaseEndsAt = now + adaptiveAttackInterval / 1000
		else
			state.ragebot._ragebotPhase = "hide"
			state.ragebot._ragebotAttackIntroPending = false
			state.ragebot._ragebotAttackPart = nil
			state.ragebot.ragebotSetClickSpam(false)
			-- Pick a fresh randomized hide duration at every attack-to-hide transition.
			adaptiveHideInterval = adaptMode and math.random(493, 2101) or adaptiveHideInterval
			state.ragebot._ragebotPhaseEndsAt = now + adaptiveHideInterval / 1000
		end
	end

	-- Capture one avatar orientation per attack interval. Repeated attack positioning
	-- may change position, but must not keep replacing the player's facing direction.
	if state.ragebot._ragebotPhase == "attack"
		and state.ragebot._ragebotAttackRotationStartedAt ~= state.ragebot._ragebotAttackStartedAt then
		-- Keep the avatar upright: preserve only its horizontal facing direction,
		-- discarding any pitch or roll inherited from the previous phase.
		local look = root.CFrame.LookVector
		local flatLook = Vector3.new(look.X, 0, look.Z)
		if flatLook.Magnitude < 1e-6 then flatLook = Vector3.new(0, 0, -1) end
		state.ragebot._ragebotAttackRotation = CFrame.lookAt(Vector3.zero, flatLook.Unit).Rotation
		state.ragebot._ragebotAttackRotationStartedAt = state.ragebot._ragebotAttackStartedAt
	end

	if state.ragebot._ragebotPhase == "hide" then
		state.ragebot.ragebotSetClickSpam(false)
		if state.ragebot.voidhide then
			-- Keep a randomized anchor in the void. If a valid enemy approaches
			-- the current 15-stud movement area, choose a fresh anchor in the
			-- existing 10,000-stud horizontal radius.
			local origin = state.ragebot._ragebotOriginalCFrame
			if origin then
				local anchor = state.ragebot._ragebotVoidHidePosition
				local enemyNearby = false
				-- Knife + Voidhide uses a much wider target-presence radius.
				local voidHideTargetRange = (state.ragebot.knifeBackstab or state.ragebot._ammoReloadWaiting) and 50000000000000 or 5000
				if anchor then
					for _, player in ipairs(Players:GetPlayers()) do
						if player ~= LocalPlayer and isValidTarget(player, state.combat.teamCheck) then
							local enemyRoot = player.Character and player.Character:FindFirstChild("HumanoidRootPart")
							if enemyRoot and enemyRoot:IsA("BasePart")
								and (enemyRoot.Position - root.Position).Magnitude <= voidHideTargetRange then
								enemyNearby = true
								break
							end
						end
					end
				end
				if not anchor or enemyNearby then
					local angle = math.random() * math.pi * 2
					local radius = math.sqrt(math.random()) * 10000
					local verticalOffset = (math.random() * 2 - 1) * 10000
					anchor = origin.Position + Vector3.new(
						math.cos(angle) * radius,
						5000000 + verticalOffset,
						math.sin(angle) * radius
					)
					state.ragebot._ragebotVoidHidePosition = anchor
				end
				if anchor then
					local angle = math.random() * math.pi * 2
					local radius = math.sqrt(math.random()) * 15
					local verticalOffset = (math.random() * 2 - 1) * 15
					local offsetPosition = anchor + Vector3.new(
						math.cos(angle) * radius,
						verticalOffset,
						math.sin(angle) * radius
					)
					state.ragebot.ragebotSetNoclip(false, character)
					pcall(function()
						local clientVoidCFrame = CFrame.lookAt(offsetPosition, offsetPosition + root.CFrame.LookVector)
						local serverVoidCFrame = clientVoidCFrame
						if targetRoot and targetRoot.Parent then
							local serverVoidPosition = targetRoot.Position + Vector3.new(0, 5000000, 0)
							serverVoidCFrame = CFrame.new(serverVoidPosition) * clientVoidCFrame.Rotation
						end
						-- Keep the local model at its existing Voidhide anchor;
						-- only the server-CFrame channel tracks 5,000,000 studs
						-- directly above the currently targeted enemy.
						state.ragebot.pivotTo(root, clientVoidCFrame, serverVoidCFrame)
						root.AssemblyLinearVelocity = Vector3.zero
					end)
				end
			end
			-- Preserve the attack phase's target acquisition and aim path while
			-- hiding, including Silent Aim's Ragebot target override.
			ensureSilentHooks()
			silentHookState.ragebotTarget = getAimPart(
				targetRoot.Parent,
				state.silent.targetPartIndex,
				crosshairPosition()
			) or targetRoot
			state.ragebot.aimAt(targetRoot)
		else
		if state.ragebot._ragebotLastHealth and humanoid.Health < state.ragebot._ragebotLastHealth then
			-- Damage means this hiding spot was compromised; choose a different valid part.
			local nextPart = state.ragebot.ragebotFindHidePart(root, character, root.Position, state.ragebot._ragebotHidePart, nil)
			if nextPart then state.ragebot._ragebotHidePart = nextPart end
		end
		state.ragebot._ragebotLastHealth = humanoid.Health
			state.ragebot.ragebotSetNoclip(true, character)
			state.ragebot.ragebotTeleportToHidePart(root, character)
			state.ragebot.zeroVelocity(root)
		end
	else
		-- First 5 ms: local pivot returns to the logged round-start transform;
		-- the independent server-CFrame channel remains above the current target.
		local attackElapsed = now - (tonumber(state.ragebot._ragebotAttackStartedAt) or now)
		local roundStartCFrame = state.ragebot._roundStartCFrame
		if attackElapsed >= 0 and attackElapsed < 0.005 and roundStartCFrame then
			local serverRoundStartCFrame = roundStartCFrame
			pcall(function()
				state.ragebot.pivotTo(root, roundStartCFrame, serverRoundStartCFrame)
				root.AssemblyLinearVelocity = Vector3.zero
			end)
		else
		-- Reuse the existing ViewportSize-based Silent Aim redirection while
		-- Ragebot is in its attack phase, using Silent Aim's configured target part.
		ensureSilentHooks()
		silentHookState.ragebotTarget = getAimPart(
			targetRoot.Parent,
			state.silent.targetPartIndex,
			crosshairPosition()
		) or targetRoot
		if state.ragebot.knifeBackstab then
			state.ragebot._ragebotAttackIntroPending = false
			state.ragebot.teleportBehindEnemy(root, targetRoot)
			state.ragebot.ragebotSetNoclip(false, character)
		elseif state.ragebot.hideDuringAttack then
			state.ragebot._ragebotAttackIntroPending = false
			local movedToPart = state.ragebot.teleportToNearestEnemyPart(root, character, targetRoot)
			if not movedToPart then
				state.ragebot.ragebotSetNoclip(false, character)
			end
		else
			-- Leave the hide part before restoring collisions for the attack phase.
			state.ragebot.teleportAboveEnemy(root, targetRoot)
			state.ragebot.ragebotSetNoclip(false)
		end
		-- Keep the camera tracking the target in both attack positioning modes.
		state.ragebot.aimAt(targetRoot)
		if state.ragebot.shootAutomatically and now >= (tonumber(state.ragebot._ragebotAttackFireAfter) or 0)
			and state.ragebot.isWithinAttackPosition(root, targetRoot, now) then
			state.ragebot.ragebotSetClickSpam(true)
		else
			state.ragebot.ragebotSetClickSpam(false)
		end
		-- Match the target's current velocity during attack modes, except
		-- Hide During Attack, whose positioning intentionally keeps velocity zero.
		if not state.ragebot.hideDuringAttack then
			pcall(function()
				local targetVelocity = targetRoot.AssemblyLinearVelocity
				if targetVelocity.X == targetVelocity.X and targetVelocity.Y == targetVelocity.Y and targetVelocity.Z == targetVelocity.Z
					and math.abs(targetVelocity.X) < 100000 and math.abs(targetVelocity.Y) < 100000 and math.abs(targetVelocity.Z) < 100000 then
					local pingSeconds = 0
					pcall(function()
						pingSeconds = math.max(0, tonumber(LocalPlayer:GetNetworkPing()) or 0)
					end)
					local pingMs = pingSeconds * 1000
					local pingScale = math.clamp(pingMs / 800, 0.25, 2.5)
					root.AssemblyLinearVelocity = targetVelocity * pingScale
				else
					root.AssemblyLinearVelocity = Vector3.zero
				end
				-- Copy the target's angular velocity directly during the attack.
				-- This is intentionally skipped with the entire block for Hide During Attack.
				local targetAngularVelocity = targetRoot.AssemblyAngularVelocity
				if targetAngularVelocity.X == targetAngularVelocity.X
					and targetAngularVelocity.Y == targetAngularVelocity.Y
					and targetAngularVelocity.Z == targetAngularVelocity.Z
					and math.abs(targetAngularVelocity.X) < 100000
					and math.abs(targetAngularVelocity.Y) < 100000
					and math.abs(targetAngularVelocity.Z) < 100000 then
					root.AssemblyAngularVelocity = targetAngularVelocity
			else
					root.AssemblyAngularVelocity = Vector3.zero
				end
			end)
		end
		end
	end

	-- Randomize the full avatar orientation on every render frame while
	-- voidhiding or during the attack phase.
	if (state.ragebot._ragebotPhase == "hide" and state.ragebot.voidhide)
		or (state.ragebot._ragebotPhase == "attack"
			and now - (tonumber(state.ragebot._ragebotAttackStartedAt) or now) >= 0.005
			and not state.ragebot.knifeBackstab and not state.ragebot.hideDuringAttack) then
		pcall(function()
			local randomizedCFrame = CFrame.new(root.Position) * CFrame.Angles(
				math.random() * math.pi * 2,
				math.random() * math.pi * 2,
				math.random() * math.pi * 2
			)
			state.ragebot.pivotTo(root, randomizedCFrame)
		end)
	end
end



connect(UserInputService.InputBegan, function(input)
	if input.UserInputType == Enum.UserInputType.MouseButton1 then
		rapidFireHeld = true
	end
	if state.extendMeleeRange.enabled
		and (input.UserInputType == Enum.UserInputType.MouseButton2
			or (input.UserInputType == Enum.UserInputType.Keyboard and input.KeyCode == Enum.KeyCode.F)) then
		local blocked = (window and window.Visible) or UserInputService:GetFocusedTextBox() ~= nil
		if not blocked then
			local blink = env.__SuiteMeleeBackstabBlink
			if type(blink) == "function" then task.spawn(blink) end
		end
	end

	if capturingMenuKey then
		if input.KeyCode == Enum.KeyCode.Escape then
			capturingMenuKey = false
		elseif input.UserInputType == Enum.UserInputType.Keyboard and input.KeyCode ~= Enum.KeyCode.Unknown then
			MENU_KEY = input.KeyCode
			capturingMenuKey = false
		elseif input.UserInputType == Enum.UserInputType.MouseButton1
			or input.UserInputType == Enum.UserInputType.MouseButton2
			or input.UserInputType == Enum.UserInputType.MouseButton3
			then
			MENU_KEY = input.UserInputType
			capturingMenuKey = false
		end
		if not capturingMenuKey then
			menuKeyButton.Text = MENU_KEY.Name
		else
			menuKeyButton.Text = "press a key..."
		end
		return
	end

	if capturingBind then
		local bind = capturingBind
		if input.KeyCode == Enum.KeyCode.Escape then
			capturingBind = nil
		elseif input.UserInputType == Enum.UserInputType.Keyboard and input.KeyCode ~= Enum.KeyCode.Unknown then
			bind.key = input.KeyCode
			capturingBind = nil
		elseif input.UserInputType == Enum.UserInputType.MouseButton1
			or input.UserInputType == Enum.UserInputType.MouseButton2
			or input.UserInputType == Enum.UserInputType.MouseButton3
			then
			bind.key = input.UserInputType
			capturingBind = nil
		end
		if not capturingBind then
			resetBind(bind)
			refreshAll()
		end
		return
	end

	local menuKeyPressed = MENU_KEY.EnumType == Enum.KeyCode and input.KeyCode == MENU_KEY or MENU_KEY.EnumType == Enum.UserInputType and input.UserInputType == MENU_KEY
	if menuKeyPressed then
		setMenuVisible(not window.Visible)
		return
	end

	-- While the suite is open, never pass gameplay keys into suite features.
	if window and window.Visible then
		return
	end

	if UserInputService:GetFocusedTextBox() then
		return
	end

	for _, bind in ipairs(allBinds) do
		if bindMatches(bind, input) then
			if bind.mode == "Hold" then
				bind.holding = true
			elseif bind.mode == "Toggle" then
				bind.toggled = not bind.toggled
			end
		end
	end
end)

connect(UserInputService.InputEnded, function(input)
	if input.UserInputType == Enum.UserInputType.MouseButton1 then
		rapidFireHeld = false
	end

	for _, bind in ipairs(allBinds) do
		if bindMatches(bind, input) then
			bind.holding = false
		end
	end
end)

connect(UserInputService.WindowFocused, function()
	state.windowFocused = true
end)
connect(UserInputService.WindowFocusReleased, function()
	state.windowFocused = false
	for _, bind in ipairs(allBinds) do
		bind.holding = false
	end
end)

---------------------------------------------------------------------------
-- World effects
---------------------------------------------------------------------------

state.world.step = function()
	local lighting = game:GetService("Lighting")
	local runtime = env.__SuiteWorldRuntime
	if type(runtime) ~= "table" then runtime = {}; env.__SuiteWorldRuntime = runtime end
	if runtime.originalExposure == nil then runtime.originalExposure = lighting.ExposureCompensation end
	if runtime.originalFogStart == nil then runtime.originalFogStart = lighting.FogStart end
	if runtime.originalFogEnd == nil then runtime.originalFogEnd = lighting.FogEnd end
	if runtime.originalFogColor == nil then runtime.originalFogColor = lighting.FogColor end
	if state.world.ambienceEnabled then
		if not runtime.ambienceEffect or not runtime.ambienceEffect.Parent then
			runtime.ambienceEffect = Instance.new("ColorCorrectionEffect")
			runtime.ambienceEffect.Name = "SuiteAmbienceOverride"
			runtime.ambienceEffect.Parent = lighting
		end
		local strength = math.clamp(tonumber(state.world.ambienceStrength) or 50, 0, 100) / 100
		runtime.ambienceEffect.TintColor = Color3.new(1, 1, 1):Lerp(visualColor("worldAmbience"), strength)
		runtime.ambienceEffect.Enabled = true
	elseif runtime.ambienceEffect then runtime.ambienceEffect:Destroy(); runtime.ambienceEffect = nil end
	if state.world.exposureEnabled then
		local multiplier = math.clamp(tonumber(state.world.exposure) or 1, 0.5, 2)
		lighting.ExposureCompensation = math.log(multiplier) / math.log(2)
		runtime.exposureApplied = true
	elseif runtime.exposureApplied then
		lighting.ExposureCompensation = runtime.originalExposure
		runtime.exposureApplied = false
	end
	if state.world.fogEnabled then
		local intensity = math.clamp(tonumber(state.world.fogIntensity) or 50, 0, 100) / 100
		lighting.FogStart = 0
		lighting.FogEnd = math.max(30, 1800 - (intensity ^ 2) * 1770)
		lighting.FogColor = lighting.Ambient:Lerp(Color3.fromRGB(155, 170, 190), 0.35)
		if not runtime.fogAtmosphere or not runtime.fogAtmosphere.Parent then
			runtime.fogAtmosphere = Instance.new("Atmosphere")
			runtime.fogAtmosphere.Name = "SuiteFogAtmosphere"
			runtime.fogAtmosphere.Parent = lighting
		end
		-- Lighting fog does not haze the skybox; Atmosphere adds distance haze to the sky as well.
		runtime.fogAtmosphere.Density = intensity ^ 2
		runtime.fogAtmosphere.Haze = (intensity ^ 2) * 10
		runtime.fogAtmosphere.Glare = (intensity ^ 2) * 0.5
		runtime.fogAtmosphere.Color = Color3.fromRGB(190, 200, 215)
		runtime.fogAtmosphere.Decay = Color3.fromRGB(105, 120, 145)
		runtime.fogApplied = true
	elseif runtime.fogApplied then
		lighting.FogStart = runtime.originalFogStart
		lighting.FogEnd = runtime.originalFogEnd
		lighting.FogColor = runtime.originalFogColor
		if runtime.fogAtmosphere then runtime.fogAtmosphere:Destroy(); runtime.fogAtmosphere = nil end
		runtime.fogApplied = false
	end
	-- Kicia-style weather volume: a dedicated invisible Workspace part follows
	-- the camera. Parenting emitters to a real BasePart avoids relying on a
	-- character Attachment's particle-volume behavior and keeps weather visible
	-- when the character/root part is replaced or moved independently.
	if not runtime.weatherPart or not runtime.weatherPart.Parent then
		if runtime.weatherAttachment then pcall(function() runtime.weatherAttachment:Destroy() end); runtime.weatherAttachment = nil end
		runtime.weatherPart = Instance.new("Part")
		runtime.weatherPart.Name = "SuiteWeatherEmitter"
		runtime.weatherPart.Anchored = true
		runtime.weatherPart.CanCollide = false
		runtime.weatherPart.CanQuery = false
		runtime.weatherPart.CanTouch = false
		runtime.weatherPart.CastShadow = false
		runtime.weatherPart.Transparency = 1
		runtime.weatherPart.Size = Vector3.new(500, 1, 500)
		runtime.weatherPart.Parent = workspace

		local function makeWeatherEmitter(name, texture, lifetime, speed, sizeStart, sizeEnd, transparency, orientation)
			local emitter = Instance.new("ParticleEmitter")
			emitter.Name = name
			emitter.Shape = Enum.ParticleEmitterShape.Box
			emitter.EmissionDirection = Enum.NormalId.Bottom
			emitter.Enabled = true
			emitter.Texture = texture
			emitter.Lifetime = NumberRange.new(lifetime[1], lifetime[2])
			emitter.Speed = NumberRange.new(speed[1], speed[2])
			emitter.Size = NumberSequence.new(sizeStart, sizeEnd)
			emitter.Transparency = NumberSequence.new(transparency)
			emitter.LightInfluence = 0
			emitter.Rotation = NumberRange.new(0, 360)
			emitter.RotSpeed = NumberRange.new(-40, 40)
			if orientation then emitter.Orientation = orientation end
			emitter.Parent = runtime.weatherPart
			return emitter
		end

		-- Two independent snow layers match Kicia's soft-flake + sparkle setup.
		runtime.snowEmitter = makeWeatherEmitter(
			"SuiteSnowFlakes", "rbxasset://textures/particles/smoke_main.dds",
			{6, 9}, {6, 10}, 0.35, 0.25, 0.15
		)
		runtime.snowSparkleEmitter = makeWeatherEmitter(
			"SuiteSnowSparkles", "rbxasset://textures/particles/sparkles_main.dds",
			{6, 9}, {5, 8}, 0.2, 0.15, 0.35
		)
		runtime.rainEmitter = makeWeatherEmitter(
			"SuiteRain", "rbxasset://textures/particles/smoke_main.dds",
			{1.2, 1.8}, {70, 90}, 0.12, 0.1, 0.35,
			Enum.ParticleOrientation.VelocityParallel
		)
	end

	-- Keep the volume centered on the actual rendered camera every frame.
	local currentCamera = workspace.CurrentCamera
	if currentCamera then
		runtime.weatherPart.Position = currentCamera.CFrame.Position + Vector3.new(0, 50, 0)
	end

	local snowAmount = math.clamp(tonumber(state.world.snowAmount) or 50, 0, 100) / 100
	-- Exponential intensity curve: 0% stays zero, while 100% reaches 10x
	-- the original full-slider particle rate.
	local snowIntensity = snowAmount * (10 ^ snowAmount)
	local snowEnabled = state.world.snowEnabled and snowAmount > 0
	if runtime.snowEmitter then
		runtime.snowEmitter.Enabled = snowEnabled
		runtime.snowEmitter.Rate = snowEnabled and 220 * snowIntensity or 0
	end
	if runtime.snowSparkleEmitter then
		runtime.snowSparkleEmitter.Enabled = snowEnabled
		runtime.snowSparkleEmitter.Rate = snowEnabled and 60 * snowIntensity or 0
	end

	local rainAmount = math.clamp(tonumber(state.world.rainAmount) or 50, 0, 100) / 100
	local rainIntensity = rainAmount * (10 ^ rainAmount)
	local rainEnabled = state.world.rainEnabled and rainAmount > 0
	if runtime.rainEmitter then
		runtime.rainEmitter.Enabled = rainEnabled
		runtime.rainEmitter.Rate = rainEnabled and 600 * rainIntensity or 0
	end
end

state.world.cleanup = function()
	local runtime = env.__SuiteWorldRuntime
	if type(runtime) ~= "table" then return end
	local lighting = game:GetService("Lighting")
	if runtime.exposureApplied and runtime.originalExposure ~= nil then lighting.ExposureCompensation = runtime.originalExposure end
	if runtime.fogApplied then
		if runtime.originalFogStart ~= nil then lighting.FogStart = runtime.originalFogStart end
		if runtime.originalFogEnd ~= nil then lighting.FogEnd = runtime.originalFogEnd end
		if runtime.originalFogColor ~= nil then lighting.FogColor = runtime.originalFogColor end
	end
	if runtime.ambienceEffect then pcall(function() runtime.ambienceEffect:Destroy() end) end
	if runtime.fogAtmosphere then pcall(function() runtime.fogAtmosphere:Destroy() end) end
	if runtime.weatherAttachment then pcall(function() runtime.weatherAttachment:Destroy() end) end
	if runtime.weatherPart then pcall(function() runtime.weatherPart:Destroy() end) end
	env.__SuiteWorldRuntime = nil
end

---------------------------------------------------------------------------
-- Frame loop
---------------------------------------------------------------------------

-- Drawing objects use the lowest overlay layer supported by the executor. The
-- ScreenGui is placed at a high DisplayOrder so the menu remains above visuals.
fovCircleAim = newDrawing("Circle", { Thickness = 1, Color = visualColor("fovAim"), Filled = false, NumSides = 64, ZIndex = 0, Visible = false })
fovCircleSilent = newDrawing("Circle", { Thickness = 1, Color = visualColor("fovSilent"), Filled = false, NumSides = 64, ZIndex = 0, Visible = false })

RunService:BindToRenderStep("SuiteMouseUnlock", Enum.RenderPriority.Last.Value, enforceMenuUnlock)

RunService:BindToRenderStep("SuiteRenderStep", Enum.RenderPriority.Camera.Value + 1, function(dt)
	Camera = workspace.CurrentCamera
	if not Camera then
		return
	end

	-- Keep every gameplay feature and overlay inert until both autosaves have
	-- finished their first-open load attempt.
	if not state.autoloadReady then
		for _, set in pairs(perPlayerDrawings) do
			hideSet(set)
		end
		if fovCircleAim then fovCircleAim.Visible = false end
		if fovCircleSilent then fovCircleSilent.Visible = false end
		if state.ragebot._statusLabel then state.ragebot._statusLabel.Visible = false end
		for character, highlight in pairs(chamsHighlights) do
			if highlight and highlight.Parent then highlight.Enabled = false end
		end
		return
	end

	-- Apply the latest queued config only after the living character is ready
	-- AND Ragebot has cleared its death latch. This lets the existing death path
	-- finish releasing input, noclip and camera steering before config merging.
	if state._pendingConfigName then
		local pendingCharacter = LocalPlayer.Character
		local pendingHumanoid = pendingCharacter and pendingCharacter:FindFirstChildOfClass("Humanoid")
		local pendingRoot = pendingCharacter and pendingCharacter:FindFirstChild("HumanoidRootPart")
		-- Do not wait on CameraSubject: RIVALS may still be completing its own
		-- camera transition after Ragebot's cleanup has finished.
		if pendingHumanoid and pendingHumanoid.Health > 0 and pendingRoot
			and state.ragebot._cameraOverrideActive ~= true
			and os.clock() - (state._pendingConfigLastAttempt or 0) >= 1 then
			local pendingName = state._pendingConfigName
			state._pendingConfigLastAttempt = os.clock()
			local loaded, loadMessage = loadConfig(pendingName)
			if not loaded then
				-- loadConfig clears its pending marker before reading. Restore it
				-- after a transient read/apply failure so the respawn queue retries.
				state._pendingConfigName = pendingName
				
			else
				state._pendingConfigLastAttempt = nil
			end
		end
	end

	aimStep(dt)
	silentStep(dt)
	visualsStep()
	flightStep(dt)
	state.ragebot.step()
	if state.ragebot.positionGuardStep then state.ragebot.positionGuardStep() end
	state.world.step()
	if state.ragebot._statusLabel then
		-- Keep diagnostics visible whenever Status is enabled, including while
		-- Ragebot is blocked before its active cycle (round, target, bind, focus).
		local showHiding = state.ragebot.statusEnabled == true
			and state.ragebot.enabled
			and state.ragebot._ragebotWasActive
			and state.ragebot._ragebotPhase == "hide"
		local showAttacking = state.ragebot.statusEnabled == true
			and state.ragebot.enabled
			and state.ragebot._ragebotWasActive
			and state.ragebot._ragebotPhase == "attack"
			and state.ragebot._statusTarget ~= nil
		state.ragebot._statusLabel.Visible = showHiding or showAttacking
		if showHiding then
			state.ragebot._statusLabel.Text = state.ragebot._ammoReloadWaiting
				and "Ragebot hiding (reloading)" or "Ragebot hiding"
		elseif showAttacking then
			state.ragebot._statusLabel.Text = "Ragebot attacking " .. tostring(state.ragebot._statusTarget.DisplayName or state.ragebot._statusTarget.Name)
		end
	end
	noclipStep()
	walkSpeedStep(dt)
	slideMultiplierStep(dt)

	local menuIsOpen = window and window.Visible
	local center = crosshairPosition()
	if fovCircleAim then
		fovCircleAim.Visible = not menuIsOpen and state.combat.enabled and state.combat.fovEnabled
		fovCircleAim.Radius = state.combat.fovRadius
		fovCircleAim.Color = visualColor("fovAim")
		fovCircleAim.Position = center
	end
	if fovCircleSilent then
		fovCircleSilent.Visible = not menuIsOpen and state.silent.enabled and state.silent.fovEnabled
		fovCircleSilent.Radius = state.silent.fovRadius
		fovCircleSilent.Color = visualColor("fovSilent")
		fovCircleSilent.Position = center
	end
end)

-- Finish UI startup defensively. Keep startup temporaries out of the main
-- chunk's local-register table; this file is close to Luau's 200-local limit.
;(function()
	local uiStartupOk, uiStartupError = pcall(function()
		showTab("Combat")
		applyTheme()
		if gui then gui.Enabled = true end
		if window then setMenuVisible(false) end
		if state.showIntroSplash then
			task.spawn(state.showIntroSplash)
		end
		-- Normal config autoload is started by the intro completion callback,
		-- so saved settings apply immediately after the splash disappears.
	end)
	if uiStartupOk then
		
	else
		
		pcall(function()
			if gui then gui.Enabled = true end
			if window then setMenuVisible(false) end
		end)
	end
end)()

-- Register the next teleport's startup immediately. Waiting for OnTeleport.Started
-- can be too late for executors that snapshot their teleport queue before the event.
;(function()
	local teleportSetupOk, teleportSetupError = pcall(function()
		local teleportEnv = (getgenv and getgenv()) or _G
		local queueFunction =
			(typeof(queue_on_teleport) == "function" and queue_on_teleport)
			or (typeof(queueonteleport) == "function" and queueonteleport)
			or (typeof(queue_on_tp) == "function" and queue_on_tp)
			or (typeof(queueontp) == "function" and queueontp)
			or (teleportEnv and typeof(teleportEnv.queue_on_teleport) == "function" and teleportEnv.queue_on_teleport)
			or (teleportEnv and typeof(teleportEnv.queueonteleport) == "function" and teleportEnv.queueonteleport)
			or (teleportEnv and typeof(teleportEnv.queue_on_tp) == "function" and teleportEnv.queue_on_tp)
			or (teleportEnv and typeof(teleportEnv.queueontp) == "function" and teleportEnv.queueontp)
			or (typeof(syn) == "table" and typeof(syn.queue_on_teleport) == "function" and syn.queue_on_teleport)

		if not queueFunction then
			
			return
		end

		-- Always register the queue payload from this freshly executed file.
		-- A previous session may have left an older payload registered; returning
		-- early here would preserve that stale code across every later teleport.

		local sessionToken = env.__SuiteTeleportSessionToken
		if not sessionToken or unloadStarted then return end
		local queuedCode = [=[
local teleportEnv = (getgenv and getgenv()) or _G
if not teleportEnv
	or teleportEnv.__SuiteTeleportCancelledToken == "]=] .. sessionToken .. [=["
	or (teleportEnv.__SuiteTeleportSessionToken ~= nil and teleportEnv.__SuiteTeleportSessionToken ~= "]=] .. sessionToken .. [=[") then
	return
end
]=] .. [=[local deadline = os.clock() + 90
local Players = game:GetService("Players")
local HttpService = game:GetService("HttpService")
local player
local character
local humanoid
local root

repeat
	player = Players.LocalPlayer
	character = player and player.Character
	humanoid = character and character:FindFirstChildOfClass("Humanoid")
	root = character and character:FindFirstChild("HumanoidRootPart")
	if game:IsLoaded() and player and character and humanoid and root then
		break
	end
	task.wait(0.2)
until os.clock() >= deadline

if not (game:IsLoaded() and player and character and humanoid and root) then
	
	return
end

-- Allow RIVALS to finish initializing the destination match before rebuilding the UI.
task.wait(4)

-- Fetch the newest master file after every teleport. Try three genuinely
-- different HTTP transports in order, stopping as soon as one returns valid code:
-- executor request(), Roblox game:HttpGet(), then HttpService:GetAsync().
local source
local lastDownloadError
local requestFunction =
	(typeof(request) == "function" and request)
	or (typeof(http_request) == "function" and http_request)
	or (typeof(syn) == "table" and typeof(syn.request) == "function" and syn.request)

local function validSuiteSource(body)
	return type(body) == "string"
		and #body > 10000
		and not body:match("^%s*[<]")
		and body:find("local SUITE_SOURCE = [====[", 1, true) ~= nil
		and body:find("-- SUITE launcher with teleport persistence.", 1, true) ~= nil
end

local function decodeBase64(data)
	local alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
	local clean = tostring(data or ""):gsub("[^" .. alphabet .. "=]", "")
	local output = {}
	local buffer, bits = 0, 0
	for i = 1, #clean do
		local char = clean:sub(i, i)
		if char == "=" then break end
		local value = alphabet:find(char, 1, true)
		if value then
			buffer = buffer * 64 + value - 1
			bits = bits + 6
			if bits >= 8 then
				bits = bits - 8
				output[#output + 1] = string.char(math.floor(buffer / (2 ^ bits)) % 256)
				buffer = buffer % (2 ^ bits)
			end
		end
	end
	return table.concat(output)
end

local function cacheBust()
	return tostring(DateTime.now().UnixTimestampMillis) .. "-" .. tostring(math.random(100000, 999999))
end

for attempt = 1, 3 do
	local nonce = cacheBust()

	-- Method 1: executor HTTP request against GitHub's Contents API.
	if not source and requestFunction then
		local url = "https://api.github.com/repos/ContagiousRat/fortnitefortniteOBSCYRA-OBSCYRA/contents/SUITE.lua?ref=master&nocache=" .. nonce
		local ok, response = pcall(requestFunction, {
			Url = url,
			Method = "GET",
			Headers = {
				["Accept"] = "application/vnd.github+json",
				["Cache-Control"] = "no-cache, no-store, max-age=0",
				["Pragma"] = "no-cache",
			},
		})
		if ok and type(response) == "table" then
			local status = tonumber(response.StatusCode or response.Status)
			local body = response.Body or response.body
			if (not status or (status >= 200 and status < 300)) and type(body) == "string" then
				local jsonOk, payload = pcall(function() return HttpService:JSONDecode(body) end)
				if jsonOk and type(payload) == "table" and type(payload.content) == "string" then
					local decoded = decodeBase64(payload.content)
					if validSuiteSource(decoded) then source = decoded end
				end
			else
				lastDownloadError = "request() HTTP " .. tostring(status or "unknown")
			end
		else
			lastDownloadError = tostring(response)
		end
	end

	-- Method 2: Roblox's native HttpGet against the raw master file.
	if not source then
		local url = "https://raw.githubusercontent.com/ContagiousRat/fortnitefortniteOBSCYRA-OBSCYRA/master/SUITE.lua?nocache=" .. nonce
		local ok, body = pcall(function() return game:HttpGet(url, true) end)
		if ok and validSuiteSource(body) then
			source = body
		else
			lastDownloadError = ok and "HttpGet returned invalid source" or tostring(body)
		end
	end

	-- Method 3: HttpService:GetAsync against jsDelivr's GitHub mirror.
	if not source then
		local url = "https://cdn.jsdelivr.net/gh/ContagiousRat/fortnitefortniteOBSCYRA-OBSCYRA@master/SUITE.lua?nocache=" .. nonce
		local ok, body = pcall(function() return HttpService:GetAsync(url, true) end)
		if ok and validSuiteSource(body) then
			source = body
		else
			lastDownloadError = ok and "GetAsync returned invalid source" or tostring(body)
		end
	end

	if source then break end
	if attempt < 3 then task.wait(attempt) end
end

if not source then
	
	return
end

-- Unload may have happened while the queued payload was waiting/downloading.
if not teleportEnv
	or teleportEnv.__SuiteTeleportCancelledToken == "]=] .. sessionToken .. [=["
	or (teleportEnv.__SuiteTeleportSessionToken ~= nil and teleportEnv.__SuiteTeleportSessionToken ~= "]=] .. sessionToken .. [=[") then return end

local compiler = loadstring or load
if type(compiler) ~= "function" then
	
	return
end

local compiled, compileError = compiler(source)
if type(compiled) ~= "function" then
	
	return
end

local runOk, runError = pcall(compiled)
if not runOk then
	
end
]=]

		if unloadStarted or env.__SuiteTeleportSessionToken ~= sessionToken then return end
		local queueOk, queueError = pcall(queueFunction, queuedCode)
		if not queueOk then
			
			return
		end

		teleportEnv.__SuiteTeleportQueueRegistered = true
		connect(LocalPlayer.OnTeleport, function(teleportState)
			if teleportState == Enum.TeleportState.Failed then
				teleportEnv.__SuiteTeleportQueueRegistered = nil
				
			end
		end)
		
	end)

	if not teleportSetupOk then
		
	end
end)()
]====]


local run = loadstring or load
if type(run) ~= "function" then
    
    return
end

local compiled, compileError = run(SUITE_SOURCE)
if not compiled then
    suiteLog("EMBEDDED COMPILE ERROR: " .. tostring(compileError))
    local errorText = tostring(compileError)
    local errorLine = tonumber(errorText:match(":(%d+):"))
    if errorLine then
        local currentLine = 0
        for sourceLine in (SUITE_SOURCE .. "\n"):gmatch("(.-)\n") do
            currentLine = currentLine + 1
            if currentLine >= errorLine - 2 and currentLine <= errorLine + 2 then
                
            end
        end
    end
    
    return
end
suiteLog("Embedded suite compiled; executing")
local ran, runError = pcall(compiled)
if not ran then suiteLog("SUITE RUNTIME ERROR: " .. tostring(runError)) else suiteLog("Suite startup returned successfully") end
