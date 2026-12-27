-- Run a line of Lua: "lua 2^10".
--
-- "lua 2^10" shows what Lua makes of it while it is typed. Enter runs it with all that extensions can do, such as
-- glint.notify("hello"), and shows what comes out.

local bit = require("bit")

-- What is typed runs with every letter, so nothing here can do harm.
local harmless = { math = math, string = string, table = table, bit = bit, pairs = pairs, ipairs = ipairs, select = select,
    tostring = tostring, tonumber = tonumber, type = type, unpack = unpack, next = next }

local function shown(value, depth)
    if type(value) == "string" then return depth == 0 and value or ("%q"):format(value) end
    if type(value) ~= "table" then return tostring(value) end
    if depth == 4 then return "{ … }" end
    local parts, indent = {}, ("    "):rep(depth + 1)
    for key, each in pairs(value) do
        if #parts == 200 then
            parts[#parts + 1] = indent .. "…"
            break
        end
        local name = type(key) == "number" and "" or tostring(key) .. " = "
        parts[#parts + 1] = indent .. name .. shown(each, depth + 1)
    end
    if #parts == 0 then return "{}" end
    return "{\n" .. table.concat(parts, ",\n") .. "\n" .. ("    "):rep(depth) .. "}"
end

local function run(code, environment)
    local call, problem = loadstring("return " .. code, "=lua")
    if not call then call, problem = loadstring(code, "=lua") end
    if not call then return false, problem end
    setfenv(call, environment)
    local results = { pcall(call) }
    if not results[1] then return false, tostring(results[2]) end
    local parts = {}
    for i = 2, #results do parts[#parts + 1] = shown(results[i], 0) end
    return true, table.concat(parts, "\n")
end

local function all(code)
    local done, good, text = false, nil, nil
    return function()
        -- The page asks again with every letter typed on it.
        if not done then
            done = true
            local printed = {}
            local environment = setmetatable({ print = function(...)
                local parts = {}
                for i = 1, select("#", ...) do parts[i] = shown((select(i, ...)), 0) end
                printed[#printed + 1] = table.concat(parts, "\t")
            end }, { __index = _G })
            good, text = run(code, environment)
            printed[#printed + 1] = text ~= "" and text or nil
            text = #printed > 0 and table.concat(printed, "\n") or "Done"
        end
        return { { title = text:match("^[^\r\n]*"), subtitle = good and code or "Error", preview = { text = text, code = true },
            symbol = good and "checkmark" or "exclamationmark.triangle", actionTitle = "Copy",
            action = function() glint.copy(text) end } }
    end
end

glint.command("lua", { title = "Lua", subtitle = "Runs a line of it", symbol = "curlybraces", words = "script eval" },
    function(query)
        if query == "" then return end
        local good, text = run(query, setmetatable({}, { __index = harmless }))
        local row = { title = good and text ~= "" and text:match("^[^\r\n]*") or query, symbol = "curlybraces",
            subtitle = good and "Enter runs it with everything extensions can do" or "Enter runs it",
            actionTitle = "Run", page = all(query) }
        if good and text ~= "" then
            row.actions = { { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                action = function() glint.copy(text) end } }
            if text:find("\n") then row.preview = { text = text, code = true } end
        end
        return { row }
    end)
