-- execution timing in the roblox dev console making sure it got executed and the script checking everything got loaded
repeat
    wait(0.2)
until game:IsLoaded() and game:GetService("Players").LocalPlayer.Character
local executiontime = tick()
local scriptversion = "1.0.0"
print("Ruby v"..scriptversion" loaded in "..tick() - executiontime.." seconds.")
