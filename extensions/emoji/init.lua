-- Find and paste emoji: "e smile".
--
-- "e smile" finds emoji. Enter pastes one, Shift+Enter too and stays open for the next; those used most lately come first.
--
-- emoji.txt is made from Unicode's emoji-test.txt and the English annotations of CLDR (Unicode License v3).

local all, allFor
local used = glint.load() or {}

local function firstCharacter(text)
    local a, b, c, d = text:byte(1, 4)
    if a >= 0xF0 then return (a - 0xF0) * 0x40000 + (b - 0x80) * 0x1000 + (c - 0x80) * 0x40 + d - 0x80 end
    if a >= 0xE0 then return (a - 0xE0) * 0x1000 + (b - 0x80) * 0x40 + c - 0x80 end
    if a >= 0xC0 then return (a - 0xC0) * 0x40 + b - 0x80 end
    return a
end

local function read()
    -- The list can be newer than the fonts; what they lack would only be a box.
    local font, ranges = glint.settings.emojiFont, glint.emojiCharacters()
    local function known(emoji)
        if #ranges == 0 then return true end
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
    all, allFor = list, font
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
    if not all or allFor ~= glint.settings.emojiFont then read() end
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
            { title = "Paste", symbol = "doc.on.clipboard", again = true, action = use(one.emoji, glint.paste) },
            { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = use(one.emoji, glint.copy) },
        } }
    end
    return rows
end)
