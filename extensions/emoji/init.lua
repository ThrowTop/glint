-- Find and paste emoji: "e smile".
--
-- "e smile" finds emoji. Enter pastes one; those used most lately come first.
--
-- emoji.txt is made from Unicode's emoji-test.txt and the English annotations of CLDR (Unicode License v3).

local all
local used = glint.load() or {}

-- The ranges of characters in Windows' emoji font, from its table "cmap". Nil when it cannot be read.
local function inFont()
    local file = io.open((os.getenv("SystemRoot") or "C:\\Windows") .. "\\Fonts\\seguiemj.ttf", "rb")
    if not file then return end
    local function number(at, size)
        file:seek("set", at)
        local value = 0
        for byte in (file:read(size) or ""):gmatch(".") do value = value * 256 + byte:byte() end
        return value
    end
    local ranges
    for i = 0, number(4, 2) - 1 do
        file:seek("set", 12 + 16 * i)
        if file:read(4) == "cmap" then
            local cmap = number(12 + 16 * i + 8, 4)
            for j = 0, number(cmap + 2, 2) - 1 do
                local part = cmap + number(cmap + 4 + 8 * j + 4, 4)
                if number(part, 2) == 12 then
                    ranges = {}
                    for k = 0, number(part + 12, 4) - 1 do
                        ranges[k + 1] = { number(part + 16 + 12 * k, 4), number(part + 20 + 12 * k, 4) }
                    end
                end
            end
        end
    end
    file:close()
    return ranges
end

local function firstCharacter(text)
    local a, b, c, d = text:byte(1, 4)
    if a >= 0xF0 then return (a - 0xF0) * 0x40000 + (b - 0x80) * 0x1000 + (c - 0x80) * 0x40 + d - 0x80 end
    if a >= 0xE0 then return (a - 0xE0) * 0x1000 + (b - 0x80) * 0x40 + c - 0x80 end
    if a >= 0xC0 then return (a - 0xC0) * 0x40 + b - 0x80 end
    return a
end

local function read()
    -- The list can be newer than the font; what the font lacks would only be a box.
    local ranges = inFont()
    local function known(emoji)
        if not ranges then return true end
        local character = firstCharacter(emoji)
        for _, range in ipairs(ranges) do
            if character >= range[1] and character <= range[2] then return true end
        end
        return false
    end
    -- Typing on can end this in the middle, so the list counts only once it is whole.
    local list = {}
    for line in glint.readFile(glint.folder .. "/emoji.txt"):gmatch("[^\r\n]+") do
        local emoji, name, words = line:match("^([^\t]+)\t([^\t]*)\t(.*)$")
        if known(emoji) then list[#list + 1] = { emoji = emoji, name = name, words = words:lower() } end
    end
    all = list
end

local function use(emoji, how)
    return function()
        for i, other in ipairs(used) do
            if other == emoji then table.remove(used, i) break end
        end
        table.insert(used, 1, emoji)
        used[51] = nil
        glint.save(used)
        how(emoji)
    end
end

glint.command("e", { title = "Emoji", subtitle = "Find one and paste it", symbol = "smiley" }, function(query)
    if not all then read() end
    query = query:lower()
    local lately = {}
    for i, emoji in ipairs(used) do lately[emoji] = i end
    local found = {}
    for i, one in ipairs(all) do
        local good, score = true, 0
        for word in query:gmatch("%S+") do
            local inName = (" " .. one.name):lower():find(" " .. word, 1, true)
            if inName then score = score + 2
            elseif (" " .. one.words):find(" " .. word, 1, true) then score = score + 1
            else good = false break end
        end
        if good then
            if one.name:lower() == query then score = score + 5 end
            if lately[one.emoji] then score = score + 10 - lately[one.emoji] / 10 end
            found[#found + 1] = { one = one, score = score, place = i }
        end
    end
    table.sort(found, function(a, b)
        if a.score ~= b.score then return a.score > b.score end
        return a.place < b.place
    end)
    local rows = { columns = 9 }
    for i = 1, math.min(#found, 100) do
        local one = found[i].one
        rows[i] = { title = one.name:gsub("^%l", string.upper), symbol = one.emoji, actions = {
            { title = "Paste", symbol = "doc.on.clipboard", action = use(one.emoji, glint.paste) },
            { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = use(one.emoji, glint.copy) },
        } }
    end
    return rows
end)
