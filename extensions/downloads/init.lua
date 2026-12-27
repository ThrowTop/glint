-- Find your latest downloads.
--
-- "d" shows what was downloaded last, "d name" finds it by name. "Open Latest Download" opens the newest at once.

local place = glint.option("folder", { title = "Folder", kind = "folder", default = glint.userFolder("downloads") })
-- Browsers write into these until they are done.
local unfinished = { crdownload = true, part = true, partial = true, tmp = true, download = true }

local function latest(query)
    local found = {}
    for _, file in ipairs(glint.list(place) or {}) do
        local ending = file.name:match("%.(%w+)$")
        if file.name:lower() ~= "desktop.ini" and not (ending and unfinished[ending:lower()]) and file.name:lower():find(query, 1, true) then
            found[#found + 1] = file
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    return found
end

local function age(time)
    local seconds = os.time() - time
    if seconds < 60 then return "now" end
    if seconds < 3600 then return math.floor(seconds / 60) .. " min" end
    if seconds < 86400 then return math.floor(seconds / 3600) .. " h" end
    if seconds < 86400 * 14 then return math.floor(seconds / 86400) .. " d" end
    return os.date("%d %b %Y", time)
end

local function size(bytes)
    for _, unit in ipairs { "B", "KB", "MB", "GB" } do
        if bytes < 1000 or unit == "GB" then return ((unit == "B" or bytes >= 100) and "%.0f %s" or "%.1f %s"):format(bytes, unit) end
        bytes = bytes / 1024
    end
end

glint.command("d", { title = "Downloads", subtitle = "The latest first", symbol = "arrow.down.circle", words = "browser files" },
    function(query)
        local rows = {}
        for i, file in ipairs(latest(query:lower())) do
            if i > 60 then break end
            rows[i] = { title = file.name, subtitle = file.folder and "Folder" or size(file.size), file = file.path, accessory = age(file.time) }
        end
        if #rows == 0 then rows[1] = { title = "Nothing there", subtitle = place, symbol = "arrow.down.circle" } end
        return rows
    end)

glint.item { title = "Open Latest Download", symbol = "arrow.down.circle", subtitle = "Downloads", words = "newest last file",
    action = function()
        local file = latest("")[1]
        if file then glint.open(file.path) else glint.notify("Nothing was downloaded", place) end
    end }
glint.item { title = "Act on Latest Download", symbol = "arrow.down.circle", subtitle = "Everything that can be done with it",
    words = "newest last file actions", action = function()
        local file = latest("")[1]
        if file then glint.showActions { file.path } else glint.notify("Nothing was downloaded", place) end
    end }
