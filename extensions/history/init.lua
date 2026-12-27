-- Search the history of Brave, Chrome, Edge and Vivaldi.
--
-- "h words" searches the history of Brave, Chrome, Edge and Vivaldi, by title and address. It stays on this PC.

local browsers = {
    Brave = "BraveSoftware/Brave-Browser", Chrome = "Google/Chrome", Edge = "Microsoft/Edge", Vivaldi = "Vivaldi",
}
local base = os.getenv("LOCALAPPDATA"):gsub("\\", "/")

local function files()
    local found = {}
    for browser, place in pairs(browsers) do
        for _, profile in ipairs(glint.list(base .. "/" .. place .. "/User Data") or {}) do
            if profile.folder and (profile.name == "Default" or profile.name:match("^Profile %d+$")) then
                found[#found + 1] = { browser = browser, path = profile.path:gsub("\\", "/") .. "/History" }
            end
        end
    end
    return found
end

local function age(time)
    local seconds = os.time() - time
    if seconds < 3600 then return math.max(0, math.floor(seconds / 60)) .. " min" end
    if seconds < 86400 then return math.floor(seconds / 3600) .. " h" end
    return math.floor(seconds / 86400) .. " d"
end

glint.command("h", { title = "Browser History", subtitle = "Pages seen before", symbol = "clock",
    words = "visited pages brave chrome edge" }, function(query)
    local conditions, texts = {}, {}
    for word in query:gmatch("%S+") do
        texts[#texts + 1] = "%" .. word:gsub("[%%_\\]", "\\%0") .. "%"
        conditions[#conditions + 1] = ("(title LIKE ?%d ESCAPE '\\' OR url LIKE ?%d ESCAPE '\\')"):format(#texts, #texts)
    end
    local where = #conditions > 0 and " AND " .. table.concat(conditions, " AND ") or ""
    local rows, seen = {}, {}
    for _, file in ipairs(files()) do
        for _, page in ipairs(glint.database(file.path, "SELECT url, title, last_visit_time / 1000000 - 11644473600 AS time "
            .. "FROM urls WHERE hidden = 0" .. where .. " ORDER BY last_visit_time DESC LIMIT 60", texts) or {}) do
            local title = page.title ~= "" and page.title or page.url
            -- Often the same page with another end of the address.
            if not seen[title] then
                seen[title] = true
                rows[#rows + 1] = { title = title, subtitle = page.url, symbol = "globe", time = page.time,
                    accessory = age(page.time), actions = {
                        { title = "Open", symbol = "globe", action = function() glint.open(page.url) end },
                        { title = "Copy Address", symbol = "link", shortcut = "ctrl+shift+c",
                            action = function() glint.copy(page.url) end },
                    } }
            end
        end
    end
    table.sort(rows, function(a, b) return a.time > b.time end)
    if #rows == 0 then rows[1] = { title = "Nothing found", subtitle = query, symbol = "globe" } end
    return rows
end)
