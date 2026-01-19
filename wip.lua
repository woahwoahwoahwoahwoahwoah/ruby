-- [ DESIGNED BY AVOTEI & TSUI FOR VOIDED FALLS ]

getgenv().Prediction = 0.118
getgenv().FOV = 350
getgenv().ShowFOV = true
getgenv().ShowMouseLine = true
getgenv().UseClosestPart = true
getgenv().AimKey = "q"

getgenv().DontShootThesePeople = {
	"avotei";
	"shottaware";
	"midwestboyband";
}

--=============================

local SilentAim = true

local executiontime = tick()
local scriptversion = "1.0.0"

local Players = game:GetService("Players")
local LocalPlayer = Players.LocalPlayer
local Mouse = LocalPlayer:GetMouse()
local RunService = game:GetService("RunService")
local Camera = workspace.CurrentCamera
local Stats = game:GetService("Stats")

for _, v in ipairs(getconnections(game:GetService("LogService").MessageOut)) do
	v:Disable()
end

local mouseLine = Drawing.new("Line")
mouseLine.Visible = false
mouseLine.Thickness = 1.5
mouseLine.Transparency = 1
mouseLine.Color = Color3.fromRGB(255,255,255)

local FOV_CIRCLE = Drawing.new("Circle")
FOV_CIRCLE.Visible = getgenv().ShowFOV
FOV_CIRCLE.Filled = false
FOV_CIRCLE.Thickness = 1
FOV_CIRCLE.Transparency = 1
FOV_CIRCLE.Color = Color3.fromRGB(0,255,0)
FOV_CIRCLE.Radius = getgenv().FOV

task.spawn(function()
	while true do
		task.wait()
		if getgenv().ShowFOV then
			FOV_CIRCLE.Position = Vector2.new(Mouse.X, Mouse.Y + 36)
			FOV_CIRCLE.Visible = true
		else
			FOV_CIRCLE.Visible = false
		end
	end
end)


Mouse.KeyDown:Connect(function(k)
	if k:lower() == getgenv().AimKey then
		SilentAim = not SilentAim
		FOV_CIRCLE.Color = SilentAim and Color3.fromRGB(0,255,0) or Color3.fromRGB(255,0,0)
	end
end)

local function GetClosestPart(Character)
	local closestPart
	local shortest = math.huge

	for _, part in ipairs(Character:GetChildren()) do
		if part:IsA("BasePart") then
			local screenPos, onScreen = Camera:WorldToScreenPoint(part.Position)
			if onScreen then
				local dist = (Vector2.new(Mouse.X, Mouse.Y) -
					Vector2.new(screenPos.X, screenPos.Y)).Magnitude

				if dist < shortest and dist < FOV_CIRCLE.Radius then
					shortest = dist
					closestPart = part
				end
			end
		end
	end

	return closestPart
end

local function PredictCFrame(part)
	local camPos = Camera.CFrame.Position
	local distance = (camPos - part.Position).Magnitude
	local prediction = getgenv().Prediction * (1 + distance * 0.004)

	local vel = part.AssemblyLinearVelocity
	vel = Vector3.new(
		math.clamp(vel.X, -130, 130),
		math.clamp(vel.Y, -30, 30),
		math.clamp(vel.Z, -130, 130)
	)

	return part.CFrame
		+ (vel * prediction)
		+ Vector3.new(0, -0.1, 0)
end

local currentTarget
local oldIndex
oldIndex = hookmetamethod(game, "__index", function(self, Index)
	if self == Mouse and Index:lower() == "hit" and SilentAim then
		local bestDist = math.huge
		local chosenPart

		for _, plr in ipairs(Players:GetPlayers()) do
			if plr ~= LocalPlayer
			and not table.find(getgenv().DontShootThesePeople, plr.Name)
			and plr.Character
			and plr.Character:FindFirstChild("Humanoid")
			and plr.Character.Humanoid.Health > 0 then

				local part = getgenv().UseClosestPart
					and GetClosestPart(plr.Character)
					or plr.Character:FindFirstChild("HumanoidRootPart")

				if part then
					local origin = Camera.CFrame.Position
					local dir = (part.Position - origin)

					local params = RaycastParams.new()
					params.FilterDescendantsInstances = {LocalPlayer.Character}
					params.FilterType = Enum.RaycastFilterType.Blacklist

					local ray = workspace:Raycast(origin, dir, params)
					if ray and ray.Instance:IsDescendantOf(plr.Character) then
						local screenPos = Camera:WorldToScreenPoint(part.Position)
						local dist = (Vector2.new(Mouse.X, Mouse.Y) -
							Vector2.new(screenPos.X, screenPos.Y)).Magnitude

						if dist < bestDist then
							bestDist = dist
							chosenPart = part
						end
					end
				end
			end
		end

		if chosenPart then
			currentTarget = chosenPart
			return PredictCFrame(chosenPart)
		end
	end

	return oldIndex(self, Index)
end)

RunService.RenderStepped:Connect(function()
	if not SilentAim
	or not getgenv().ShowMouseLine
	or not currentTarget
	or not currentTarget.Parent then
		mouseLine.Visible = false
		return
	end

	local predictedCF = PredictCFrame(currentTarget)
	local screenPos, onScreen = Camera:WorldToViewportPoint(predictedCF.Position)
	if not onScreen then
		mouseLine.Visible = false
		return
	end

	local mousePos = Vector2.new(Mouse.X, Mouse.Y + 36)

	mouseLine.From = mousePos
	mouseLine.To = Vector2.new(screenPos.X, screenPos.Y)
	mouseLine.Visible = true
end)

print("Ruby v"..scriptversion" loaded in "..tick() - executiontime.." seconds.")

-- Farewell, Avotei & Tsui
