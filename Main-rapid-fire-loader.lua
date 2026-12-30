-- Main.lua loader for executor environments with game:HttpGet and loadstring support.
-- Fetches all eight ordered text parts, joins them without separators, then executes the result.

local BASE_URL = "https://raw.githubusercontent.com/ContagiousRat/Obscyra-source-broken/master/"

local PARTS = {
    "Main-rapid-fire.part01.txt",
    "Main-rapid-fire.part02.txt",
    "Main-rapid-fire.part03.txt",
    "Main-rapid-fire.part04.txt",
    "Main-rapid-fire.part05.txt",
    "Main-rapid-fire.part06.txt",
    "Main-rapid-fire.part07.txt",
    "Main-rapid-fire.part08.txt",
}

local httpget = game and game.HttpGet
if type(httpget) ~= "function" then
    error("This executor does not expose game:HttpGet.")
end

if type(loadstring) ~= "function" then
    error("This executor does not support loadstring.")
end

local source_parts = {}

for index, filename in ipairs(PARTS) do
    local url = BASE_URL .. filename
    local ok, response = pcall(function()
        return game:HttpGet(url)
    end)

    if not ok or type(response) ~= "string" or #response == 0 then
        error(("Failed to download part %d (%s)."):format(index, filename))
    end

    source_parts[index] = response
end

local source = table.concat(source_parts)
local chunk, compile_error = loadstring(source, "Obscyra_Main")
if not chunk then
    error("Main.lua compilation failed: " .. tostring(compile_error))
end

return chunk()
