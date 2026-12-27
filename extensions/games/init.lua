-- Start your Steam games and search the [store](https://store.steampowered.com).
--
-- "play" shows the installed Steam games with their covers, the last played first; "play words" also finds games in the
-- store (store.steampowered.com, asked when typing pauses), and says which of them you own.

local licenses = require("licenses")

local function field(content, name) return content:match('"' .. name .. '"%s+"([^"]*)"') end

local steam = licenses.steamFolder()
local browser = glint.option("pages", { title = "Pages open in", choices = { { "browser", "Browser" }, { "steam", "Steam" } }, default = "browser" }) == "browser"

-- Both ways to look at a game, the one that is wanted first. Steam itself takes seconds.
local function pages(id, yours)
    local store = { title = "Store Page", symbol = "globe", action = function() glint.open("https://store.steampowered.com/app/" .. id) end }
    local client = { title = "Show in Steam", symbol = "macwindow",
        action = function() glint.open((yours and "steam://nav/games/details/" or "steam://store/") .. id) end }
    local first, second = browser and store or client, browser and client or store
    first.shortcut = "ctrl+o"
    return first, second
end

-- The wide picture of a game, somewhere below its folder in Steam's own cache.
local function cover(id)
    local folder = steam .. "\\appcache\\librarycache\\" .. id
    local found
    local function look(in_)
        for _, file in ipairs(glint.list(in_) or {}) do
            if file.folder then look(file.path)
            elseif file.name == "library_header.jpg" or file.name == "header.jpg" then found = file.path
            elseif file.name:match("^library_capsule") or file.name:match("^library_600x900") then found = found or file.path end
        end
    end
    look(folder)
    return found
end

-- By the bits of StateFlags.
local function state(flags)
    if bit.band(flags, 4) == 0 then return "Not finished" end
    if bit.band(flags, 64) ~= 0 then return "Running" end
    return bit.band(flags, 2) ~= 0 and "Update" or "Installed"
end

local function installed()
    if not steam then return {} end
    local games = {}
    local libraries = glint.readFile(steam .. "\\steamapps\\libraryfolders.vdf") or ""
    for path in libraries:gmatch('"path"%s+"([^"]*)"') do
        local folder = path:gsub("\\\\", "\\") .. "\\steamapps"
        for _, file in ipairs(glint.list(folder) or {}) do
            local content = file.name:match("^appmanifest_%d+%.acf$") and glint.readFile(file.path)
            local id = content and field(content, "appid")
            -- Not the libraries that games share.
            if id and id ~= "228980" then
                games[#games + 1] = { id = id, name = field(content, "name") or id,
                    played = tonumber(field(content, "LastPlayed")) or 0, size = tonumber(field(content, "SizeOnDisk")) or 0,
                    state = state(tonumber(field(content, "StateFlags")) or 4),
                    folder = folder .. "\\common\\" .. (field(content, "installdir") or "") }
            end
        end
    end
    table.sort(games, function(a, b) return a.played > b.played end)
    return games
end

local function rowOf(game)
    local function open(address) return function() glint.open(address) end end
    local first, second = pages(game.id, true)
    return { title = game.name, icon = game.picture, symbol = "gamecontroller", accessory = game.state, actions = {
        { title = "Play", symbol = "play", action = open("steam://rungameid/" .. game.id) },
        first, second,
        { title = "Game's Folder", symbol = "folder", action = open(game.folder) },
        { title = "Uninstall", symbol = "trash", action = open("steam://uninstall/" .. game.id) },
    } }
end

glint.command("play", { title = "Games", subtitle = "On Steam, with their covers", symbol = "gamecontroller",
    iconOf = steam and steam .. "\\steam.exe", words = "steam games store" }, function(query)
    local rows, there = { columns = 4 }, {}
    for _, game in ipairs(installed()) do
        there[game.id] = true
        if game.name:lower():find(query:lower(), 1, true) then
            game.picture = cover(game.id)
            rows[#rows + 1] = rowOf(game)
        end
    end
    if #query < 3 then return rows end
    glint.show(rows)
    glint.wait(0.35)
    local answer = glint.fetch("https://store.steampowered.com/api/storesearch/?l=english&cc=US&term="
        .. query:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end))
    local found = answer and answer.ok and glint.decode(answer.body)
    local owned, others = steam and licenses.owned(steam) or {}, {}
    for _, game in ipairs(found and found.items or {}) do
        if not there[tostring(game.id)] then
            local price = game.price and ("$%.2f"):format(game.price.final / 100) or "Free"
            local page = "https://store.steampowered.com/app/" .. game.id
            local yours = owned[game.id]
            local first, second = pages(game.id, yours)
            local row = { title = game.name, accessory = yours or price, icon = game.tiny_image, symbol = "cube", actions = {
                first, second,
                { title = "Copy Address", symbol = "doc.on.doc", shortcut = "ctrl+shift+c", action = function() glint.copy(page) end },
            } }
            if yours then
                table.insert(row.actions, 2, { title = "Install", symbol = "arrow.down.circle",
                    action = function() glint.open("steam://install/" .. game.id) end })
            end
            local list = yours and rows or others
            list[#list + 1] = row
        end
    end
    for _, row in ipairs(others) do rows[#rows + 1] = row end
    return rows
end)
