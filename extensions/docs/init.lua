-- Search programming documentation from [DevDocs](https://devdocs.io): "doc cpp vector". Add one with "doc +python".
--
-- "doc vector at" searches documentation from devdocs.io, with the page beside it. "doc cpp vector" looks in one only.
-- "doc +python" adds one, "doc -python" takes it away. The list of names is kept here; pages are read when they are shown.

local sets = glint.option("sets", { title = "Documentation", about = "Names as devdocs.io has them", default = { "cpp", "c", "lua~5.1", "javascript" } })
local kept -- { sets = {...}, names = { [set] = { { name, path }, ... } } }
local pages = {}
local month = 30 * 24 * 3600

local entities = { lt = "<", gt = ">", amp = "&", quot = '"', nbsp = " ", copy = "©", ndash = "–", mdash = "—", hellip = "…" }
local function plain(html)
    html = html:gsub('<div class="_attribution">.*', "")
    html = html:gsub("<(/?)(%w+)[^>]*>", function(close, tag)
        if tag == "td" or tag == "th" then return close == "/" and "  " or "" end
        if tag == "li" and close == "" then return "\n- " end
        if tag:find("^h%d$") then return close == "" and "\n\n## " or "\n" end
        return (tag == "p" or tag == "pre" or tag == "tr" or tag == "br" or tag == "div" or tag == "dt" or tag == "dd") and "\n" or ""
    end)
    html = html:gsub("&(#?)(%w+);", function(number, name)
        if number == "" then return entities[name] end
        local code = name:match("^x(%x+)$") and tonumber(name:sub(2), 16) or tonumber(name)
        return code and code < 128 and string.char(code) or ""
    end)
    return (html:gsub("[ \t]+\n", "\n"):gsub("\n[ \t]+\n", "\n\n"):gsub("\n\n\n+", "\n\n"):gsub("^%s+", ""))
end

local function data()
    if not kept then
        kept = glint.load() or { sets = sets, names = {} }
        for _, set in ipairs(sets) do
            local known = false
            for _, other in ipairs(kept.sets) do known = known or other == set end
            if not known and not (kept.removed or {})[set] then table.insert(kept.sets, set) end
        end
    end
    return kept
end

-- The names of a set, from devdocs.io when there are none or old ones. nil and why when it does not work.
local function names(set)
    local known = data().names[set]
    if known and os.time() - known.time < month then return known.entries end
    local answer, problem = glint.fetch("https://documents.devdocs.io/" .. set .. "/index.json")
    local index = answer and answer.ok and glint.decode(answer.body)
    if not index then return known and known.entries, problem or "There is no \"" .. set .. "\" on devdocs.io" end
    local entries = {}
    for i, entry in ipairs(index.entries) do entries[i] = { entry.name, entry.path } end
    data().names[set] = { time = os.time(), entries = entries }
    glint.save(kept)
    return entries
end

local function change(set, add)
    local all = data()
    all.removed = all.removed or {}
    for i = #all.sets, 1, -1 do if all.sets[i] == set then table.remove(all.sets, i) end end
    all.removed[set] = not add or nil
    if add then table.insert(all.sets, set) else all.names[set] = nil end
    glint.save(all)
end

local function page(set, path)
    local file = path:match("^[^#]*")
    local key = set .. "/" .. file
    if pages[key] == nil then
        local answer = glint.fetch("https://documents.devdocs.io/" .. key .. ".html")
        pages[key] = answer and answer.ok and plain(answer.body) or false
    end
    return pages[key] or nil
end

local function manage(query)
    local sign, set = query:match("^([+-])%s*(%S*)")
    if set == "" then
        local rows = {}
        for _, each in ipairs(data().sets) do rows[#rows + 1] = { title = each, symbol = "book", query = "doc " .. each .. " " } end
        return rows
    end
    return { { title = (sign == "+" and "Add " or "Remove ") .. set, subtitle = "As devdocs.io writes it in its addresses: cpp, python~3.13, rust",
        symbol = sign == "+" and "plus" or "minus", keepOpen = true, action = function()
            if sign == "+" then
                local found, problem = names(set)
                if not found then return glint.notify("Nothing was added", problem) end
            end
            change(set, sign == "+")
            glint.openWith("doc ")
        end } }
end

glint.command("doc", { title = "Documentation", subtitle = "C++, Lua, JavaScript and more, from devdocs.io", symbol = "book",
    words = "docs cppreference mdn manual" }, function(query)
    if query:find("^[+-]") then
        return manage(query)
    end
    local searched, rest = data().sets, query
    local first, after = query:match("^(%S+)%s+(.*)$")
    for _, set in ipairs(data().sets) do
        if first == set or first == set:match("^[^~]+") then searched, rest = { set }, after break end
    end
    if rest == "" then
        local rows = {}
        for _, set in ipairs(searched) do rows[#rows + 1] = { title = set, symbol = "book", query = "doc " .. set .. " " } end
        rows[#rows + 1] = { title = "Add Another", subtitle = "doc +name", symbol = "plus", query = "doc +" }
        return rows
    end
    local words = {}
    for word in rest:lower():gmatch("%S+") do words[#words + 1] = word end
    local found, problems = {}, {}
    for _, set in ipairs(searched) do
        local entries, problem = names(set)
        if not entries then problems[#problems + 1] = { title = set, subtitle = problem, symbol = "exclamationmark.triangle" } end
        for _, entry in ipairs(entries or {}) do
            local name = entry[1]:lower()
            local all = true
            for _, word in ipairs(words) do
                if not name:find(word, 1, true) then all = false break end
            end
            if all then
                -- The last part of "std::vector::at" counts most; short names come first.
                local last = name:gsub("%s*%b()", ""):match("([%w_~]+)[^%w_]*$") or name
                local score = #name
                if last == words[#words] then score = score - 100 elseif last:sub(1, #words[#words]) == words[#words] then score = score - 50 end
                if name:sub(1, #words[1]) == words[1] or name:sub(1, 5 + #words[1]) == "std::" .. words[1] then score = score - 30 end
                found[#found + 1] = { score = score, set = set, name = entry[1], path = entry[2] }
            end
        end
    end
    table.sort(found, function(a, b) return a.score == b.score and a.name < b.name or a.score < b.score end)
    local rows = {}
    for i = 1, math.min(#found, 30) do
        local each = found[i]
        local address = "https://devdocs.io/" .. each.set .. "/" .. each.path
        rows[i] = { title = each.name, subtitle = each.set, symbol = "book",
            preview = { text = pages[each.set .. "/" .. each.path:match("^[^#]*")] or "…" }, actions = {
                { title = "Open in Browser", symbol = "globe", action = function() glint.open(address) end },
                { title = "Copy Name", symbol = "doc.on.doc", action = function() glint.copy(each.name) end },
                { title = "Copy Address", symbol = "doc.on.doc", shortcut = "ctrl+shift+c", action = function() glint.copy(address) end },
            } }
    end
    for _, problem in ipairs(problems) do rows[#rows + 1] = problem end
    if #rows == 0 then return { { title = "Nothing was found", symbol = "book" } } end
    glint.show(rows)
    glint.wait(0.25)
    -- The first ones, when typing pauses.
    for i = 1, math.min(#found, 8) do
        rows[i].preview = { text = page(found[i].set, found[i].path) or "The page could not be read." }
        glint.show(rows)
    end
    return rows
end)
