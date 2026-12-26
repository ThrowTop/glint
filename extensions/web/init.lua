-- "g words" searches Google, "wiki", "gh", "yt" and others their places. For anything else a search is offered last.
-- Settings: engines = { { keyword = "x", title = "Name", address = "https://.../?q=%s" } }, fallback = "g"

local engines = {
    { keyword = "g", title = "Google", address = "https://www.google.com/search?q=%s" },
    { keyword = "ddg", title = "DuckDuckGo", address = "https://duckduckgo.com/?q=%s" },
    { keyword = "wiki", title = "Wikipedia", address = "https://en.wikipedia.org/w/index.php?search=%s" },
    { keyword = "gh", title = "GitHub", address = "https://github.com/search?q=%s" },
    { keyword = "yt", title = "YouTube", address = "https://www.youtube.com/results?search_query=%s" },
    { keyword = "sc", title = "SoundCloud", address = "https://soundcloud.com/search?q=%s" },
    { keyword = "maps", title = "Google Maps", address = "https://www.google.com/maps/search/%s" },
    { keyword = "tr", title = "Google Translate", address = "https://translate.google.com/?sl=auto&tl=en&text=%s" },
    { keyword = "img", title = "Google Images", address = "https://www.google.com/search?udm=2&q=%s" },
    { keyword = "steamdb", title = "SteamDB", address = "https://steamdb.info/search/?a=all&q=%s" },
    { keyword = "npm", title = "npm", address = "https://www.npmjs.com/search?q=%s" },
    { keyword = "cpp", title = "cppreference", address = "https://duckduckgo.com/?q=site%3Acppreference.com+%s" },
}
for _, engine in ipairs(launcher.settings.engines or {}) do engines[#engines + 1] = engine end

local function encode(text)
    return (text:gsub("[^%w%-._~]", function(c) return ("%%%02X"):format(c:byte()) end))
end

local function rowFor(engine, words)
    return {
        title = words == "" and "Search " .. engine.title or words,
        subtitle = words == "" and "Type what to look for" or "Search " .. engine.title,
        symbol = "magnifyingglass",
        actionTitle = "Search",
        action = words ~= "" and function()
            launcher.open((engine.address:gsub("%%s", function() return encode(words) end)))
        end or nil,
    }
end

for _, engine in ipairs(engines) do
    launcher.command(engine.keyword, { title = "Search " .. engine.title, symbol = "globe" }, function(words)
        local rows = { rowFor(engine, words) }
        if words == "" or engine.keyword == "steamdb" then return rows end
        -- What others go on with, as in the browser.
        launcher.show(rows)
        launcher.wait(0.12)
        local answer = launcher.fetch("https://suggestqueries.google.com/complete/search?client=firefox" ..
            (engine.keyword == "yt" and "&ds=yt" or "") .. "&q=" .. encode(words))
        local list = answer and answer.ok and launcher.decode(answer.body)
        for _, other in ipairs(list and list[2] or {}) do
            if other ~= words then rows[#rows + 1] = rowFor(engine, other) end
        end
        return rows
    end)
end

launcher.query(function(query)
    if query:match("^%a[%w-]*%.%a%a+$") or query:match("^%a[%w.-]+%.%a%a+/%S*$") or query:match("^https?://%S+$") then
        local address = query:match("^https?://") and query or "https://" .. query
        return { { title = query, subtitle = "Open the address", symbol = "globe",
            action = function() launcher.open(address) end } }
    end
    if #query < 3 or query:match("^%a:[\\/]") or query:match("^[>#%d(~]") then return end
    for _, engine in ipairs(engines) do
        if engine.keyword == (launcher.settings.fallback or "g") then return { rowFor(engine, query) } end
    end
end)
