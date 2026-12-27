-- "play" shows the installed Steam games with their covers, the last played first; "play words" also finds games in the
-- store (store.steampowered.com, asked when typing pauses).

local names = {}

local function field(content, name) return content:match('"' .. name .. '"%s+"([^"]*)"') end

local function steamFolder()
    local result = launcher.execute { program = "reg", arguments = { "query", "HKCU\\Software\\Valve\\Steam", "/v", "SteamPath" } }
    local path = result and result.output:match("REG_SZ%s+([^\r\n]+)")
    return path and path:gsub("/", "\\"):gsub("%s+$", "")
end

-- The wide picture of a game, somewhere below its folder in Steam's own cache.
local function cover(steam, id)
    local folder = steam .. "\\appcache\\librarycache\\" .. id
    local found
    local function look(in_)
        for _, file in ipairs(launcher.list(in_) or {}) do
            if file.folder then look(file.path)
            elseif file.name == "library_header.jpg" or file.name == "header.jpg" then found = file.path
            elseif file.name:match("^library_capsule") or file.name:match("^library_600x900") then found = found or file.path end
        end
    end
    look(folder)
    return found
end

local steam

local function installed()
    steam = steam or steamFolder()
    if not steam then return {} end
    local games = {}
    local libraries = launcher.readFile(steam .. "\\steamapps\\libraryfolders.vdf") or ""
    for path in libraries:gmatch('"path"%s+"([^"]*)"') do
        local folder = path:gsub("\\\\", "\\") .. "\\steamapps"
        for _, file in ipairs(launcher.list(folder) or {}) do
            local content = file.name:match("^appmanifest_%d+%.acf$") and launcher.readFile(file.path)
            local id = content and field(content, "appid")
            -- Not the libraries that games share.
            if id and id ~= "228980" then
                games[#games + 1] = { id = id, name = field(content, "name") or id,
                    played = tonumber(field(content, "LastPlayed")) or 0, size = tonumber(field(content, "SizeOnDisk")) or 0,
                    folder = folder .. "\\common\\" .. (field(content, "installdir") or "") }
            end
        end
    end
    table.sort(games, function(a, b) return a.played > b.played end)
    return games
end

local function rowOf(game)
    local function open(address) return function() launcher.open(address) end end
    return { title = game.name, icon = game.picture, symbol = "gamecontroller", actions = {
        { title = "Play", symbol = "play", action = open("steam://rungameid/" .. game.id) },
        { title = "Show in Steam", symbol = "macwindow", action = open("steam://nav/games/details/" .. game.id) },
        { title = "Store Page", symbol = "globe", shortcut = "ctrl+o", action = open("https://store.steampowered.com/app/" .. game.id) },
        { title = "Game's Folder", symbol = "folder", action = open(game.folder) },
        { title = "Uninstall", symbol = "trash", action = open("steam://uninstall/" .. game.id) },
    } }
end

launcher.command("play", { title = "Games", subtitle = "On Steam, with their covers", symbol = "gamecontroller",
    words = "steam games store" }, function(query)
    local rows = { columns = 4 }
    for _, game in ipairs(installed()) do
        if game.name:lower():find(query:lower(), 1, true) then
            game.picture = cover(steam, game.id)
            names[game.id] = true
            rows[#rows + 1] = rowOf(game)
        end
    end
    if #query < 3 then return rows end
    launcher.show(rows)
    launcher.wait(0.35)
    local answer = launcher.fetch("https://store.steampowered.com/api/storesearch/?l=english&cc=US&term="
        .. query:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end))
    local found = answer and answer.ok and launcher.decode(answer.body)
    for _, game in ipairs(found and found.items or {}) do
        if not names[tostring(game.id)] then
            local price = game.price and ("$%.2f"):format(game.price.final / 100) or "Free"
            local page = "https://store.steampowered.com/app/" .. game.id
            rows[#rows + 1] = { title = game.name .. " · " .. price, icon = game.tiny_image, symbol = "cube", actions = {
                { title = "Show in Steam", symbol = "macwindow", action = function() launcher.open("steam://store/" .. game.id) end },
                { title = "Store Page", symbol = "globe", shortcut = "ctrl+o", action = function() launcher.open(page) end },
                { title = "Copy Address", symbol = "doc.on.doc", shortcut = "ctrl+shift+c", action = function() launcher.copy(page) end },
            } }
        end
    end
    return rows
end)
