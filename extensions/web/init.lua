-- Search the web: "g words", "wiki words", "yt words".
--
-- "g words" searches Google, "wiki", "gh", "yt" and others their places. For anything else a search is offered last.
-- Options: engines = { { keyword = "x", title = "Name", address = "https://.../?q=%s" } }

local engines = {
    { keyword = "g", title = "Google", address = "https://www.google.com/search?q=%s" },
    { keyword = "ddg", title = "DuckDuckGo", address = "https://duckduckgo.com/?q=%s" },
    { keyword = "wiki", title = "Wikipedia", address = "https://en.wikipedia.org/w/index.php?search=%s" },
    { keyword = "gh", title = "GitHub", address = "https://github.com/search?q=%s" },
    { keyword = "yt", title = "YouTube", address = "https://www.youtube.com/results?search_query=%s" },
    { keyword = "sc", title = "SoundCloud", address = "https://soundcloud.com/search?q=%s" },
    { keyword = "maps", title = "Google Maps", address = "https://www.google.com/maps/search/%s" },
    { keyword = "img", title = "Google Images", address = "https://www.google.com/search?udm=2&q=%s" },
    { keyword = "steamdb", title = "SteamDB", address = "https://steamdb.info/search/?a=all&q=%s" },
    { keyword = "cpp", title = "cppreference", address = "https://duckduckgo.com/?q=site%3Acppreference.com+%s" },
}
for _, engine in ipairs(glint.options.engines or {}) do engines[#engines + 1] = engine end

local choices = {}
for i, engine in ipairs(engines) do choices[i] = { engine.keyword, engine.title } end
local fallback = glint.option("fallback", { title = "For anything else", choices = choices, default = "g" })

local function encode(text)
    return (text:gsub("[^%w%-._~]", function(c) return ("%%%02X"):format(c:byte()) end))
end

-- As the owner has it now; nil when no key does it any more.
local function keyOf(title)
    for _, key in ipairs(glint.keys()) do
        if key.title == title then return (key.shortcut:gsub("%f[%w]%l", string.upper)) end
    end
end

local function rowFor(engine, words)
    return {
        title = words == "" and "Search " .. engine.title or words,
        subtitle = words == "" and "Type what to look for" or "Search " .. engine.title,
        symbol = "magnifyingglass",
        actionTitle = "Search",
        action = words ~= "" and function()
            glint.open((engine.address:gsub("%%s", function() return encode(words) end)))
        end or nil,
    }
end

for _, engine in ipairs(engines) do
    glint.command(engine.keyword, { title = "Search " .. engine.title, symbol = "globe" }, function(words)
        local rows = { rowFor(engine, words) }
        if words == "" or engine.keyword == "steamdb" then return rows end
        -- What others go on with, as in the browser.
        glint.show(rows)
        glint.wait(0.12)
        local answer = glint.fetch("https://suggestqueries.google.com/complete/search?client=firefox" ..
            (engine.keyword == "yt" and "&ds=yt" or "") .. "&q=" .. encode(words))
        local list = answer and answer.ok and glint.decode(answer.body)
        for _, other in ipairs(list and list[2] or {}) do
            if other ~= words then rows[#rows + 1] = rowFor(engine, other) end
        end
        return rows
    end)
end

glint.query(function(query)
    if query:match("^%a[%w-]*%.%a%a+$") or query:match("^%a[%w.-]+%.%a%a+/%S*$") or query:match("^https?://%S+$") then
        local address = query:match("^https?://") and query or "https://" .. query
        return { { title = query, subtitle = "Open the address", symbol = "globe",
            action = function() glint.open(address) end } }
    end
    if #query < 3 or query:match("^%a:[\\/]") or query:match("^[>#%d(~]") then return end
    for _, engine in ipairs(engines) do
        if engine.keyword == fallback then
            local row = rowFor(engine, query)
            row.accessory = keyOf("Search the Web")
            return { row }
        end
    end
end)

-- Ctrl+G searches for what is typed, whatever it is; with nothing typed, for the text selected in the window before.
glint.item { title = "Search the Web", subtitle = "For what is typed, or else the selected text", symbol = "magnifyingglass", words = "google selected text",
    key = "ctrl+g", action = function(typed)
        local words = typed or glint.selectedText()
        if not words then return end
        for _, engine in ipairs(engines) do
            if engine.keyword == fallback then return rowFor(engine, words).action() end
        end
    end }
