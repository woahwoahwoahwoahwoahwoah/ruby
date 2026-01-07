-- execution timing in the roblox dev console making sure it got executed and the script checking everything got loaded
repeat
    wait(0.2)
until game:IsLoaded() and game:GetService("Players").LocalPlayer.Character
local executiontime = tick()
local scriptversion = "1.0.0"
local Players = game:GetService("Players")
local LocalPlayer = game.Players.LocalPlayer
local Workspace = game:GetService("Workspace")
local UserInputService = game:GetService("UserInputService")
local ReplicatedStorage = game:GetService("ReplicatedStorage")
local PhysicsService = game:GetService("PhysicsService")
print("Ruby v"..scriptversion" loaded in "..tick() - executiontime.." seconds.")
