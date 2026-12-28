-- Search English words and what they mean.
--
-- "define run" lists the word, words that begin so or have it inside, and words spelled nearly so. Nothing goes over the web.
--
-- The files beside this one are made by tools/define/make.py from Open English WordNet and Google Books, which says how
-- they are built. Their licenses are in LICENSE.txt. They are read with the first letter and forgotten when the panel closes.

local ffi = require("ffi")
local bit = require("bit")
local band, bor, bxor, bnot, lshift, rshift, tobit = bit.band, bit.bor, bit.bxor, bit.bnot, bit.lshift, bit.rshift, bit.tobit

local most = 150 -- rows
local tags = { n = "n", v = "v", a = "adj", r = "adv", p = "pron", d = "det", e = "prep", c = "conj", i = "int" }
local names = { n = "noun", v = "verb", a = "adjective", r = "adverb", p = "pronoun", d = "determiner", e = "preposition",
    c = "conjunction", i = "interjection" }

local list -- what is in the files, while the panel is open

-- Where each line begins, and one place more for the end.
local function linesOf(text)
    local bytes, count = ffi.cast("const uint8_t*", text), 0
    for i = 0, #text - 1 do
        if bytes[i] == 10 then count = count + 1 end
    end
    local starts, line = ffi.new("int32_t[?]", count + 2), 1
    starts[1] = 0
    for i = 0, #text - 1 do
        if bytes[i] == 10 then
            line = line + 1
            starts[line] = i + 1
        end
    end
    return { text = text, starts = starts, count = count }
end

local function lineOf(lines, i) return lines.text:sub(lines.starts[i] + 1, lines.starts[i + 1] - 1) end

-- The line with this place in it.
local function lineAt(lines, place)
    local low, high = 1, lines.count
    while low < high do
        local middle = math.floor((low + high + 1) / 2)
        if lines.starts[middle] < place then low = middle else high = middle - 1 end
    end
    return low
end

-- Which letters a text has, as bits.
local function lettersOf(bytes, from, to)
    local mask = 0
    for i = from, to - 1 do mask = bor(mask, lshift(1, band(bytes[i], 31))) end
    return mask
end

local function read()
    local new = {}
    for _, name in ipairs({ "words", "senses", "meanings", "forms" }) do
        new[name] = linesOf(assert(glint.readFile(glint.folder .. "/" .. name .. ".txt")))
    end
    for _, name in ipairs({ "words", "forms" }) do
        local lines = new[name]
        lines.bytes = ffi.cast("const uint8_t*", lines.text)
        lines.letters, lines.ends = ffi.new("uint32_t[?]", lines.count + 1), ffi.new("int32_t[?]", lines.count + 1)
        for i = 1, lines.count do
            local from, to = lines.starts[i], lines.starts[i + 1] - 1
            local stop = from
            while stop < to and lines.bytes[stop] ~= 9 do stop = stop + 1 end
            lines.ends[i], lines.letters[i] = stop, lettersOf(lines.bytes, from, stop)
        end
    end
    new.places = ffi.new("int32_t[?]", math.max(new.words.count, new.forms.count) + 1)
    -- Typing on can end this in the middle, so it counts only once it is whole.
    list = new
end

glint.on("close", function()
    if not list then return end
    list = nil
    collectgarbage()
    collectgarbage()
end)

local plain = { ["à"] = "a", ["á"] = "a", ["â"] = "a", ["ä"] = "a", ["ç"] = "c", ["è"] = "e", ["é"] = "e", ["ê"] = "e", ["ë"] = "e",
    ["í"] = "i", ["î"] = "i", ["ï"] = "i", ["ñ"] = "n", ["ó"] = "o", ["ô"] = "o", ["ö"] = "o", ["ú"] = "u", ["û"] = "u", ["ü"] = "u",
    ["’"] = "'" }

local function folded(text)
    return (text:lower():gsub("[\194-\244][\128-\191]+", plain):gsub("%s+", " "):gsub("^ ", ""):gsub(" $", ""))
end

-- The first of the lines that are exactly this; the same word written in two ways is on two.
local function exactly(word, found)
    local text, from = list.words.text, 1
    if text:sub(1, #word + 1) == word .. "\n" then found(1) end
    while true do
        local at = text:find("\n" .. word .. "\n", from, true)
        if not at then return end
        found(lineAt(list.words, at + 1))
        from = at + 1
    end
end

-- The words that a regular form can come from, with the types that have such forms.
local function regular(word)
    local bases = {}
    local function add(base, types)
        if #base > 1 then bases[#bases + 1] = { base, types } end
    end
    local function ending(pattern, types)
        local stem = word:match(pattern)
        if not stem then return end
        add(stem .. "e", types)
        add(stem, types)
        if stem:match("([^aeiou])%1$") then add(stem:sub(1, -2), types) end
        if stem:match("i$") then add(stem:sub(1, -2) .. "y", types) end
    end
    if word:match("'s?$") then add(word:match("^(.-)'s?$"), "n") end
    if word:match("ies$") then add(word:sub(1, -4) .. "y", "nv") end
    if word:match("[sxzho]es$") then add(word:sub(1, -3), "nv") end
    if word:match("[^s]s$") then add(word:sub(1, -2), "nv") end
    ending("^(.+)ed$", "v")
    ending("^(.+)ing$", "v")
    ending("^(.+)er$", "a")
    ending("^(.+)est$", "a")
    return bases
end

local letterBits = ffi.new("int32_t[256]")

-- Calls found(line, far) for words spelled nearly so, the frequent ones first. `far` is twice the letters that are missing, wrong, too
-- many or swapped, and one more when only the word's beginning is so near.
local function nearly(word, lines, limit, found)
    local size = #word
    if size > 31 then return end
    local query = ffi.cast("const uint8_t*", word)
    local needed = lettersOf(query, 0, size)
    local starts, ends, letters, bytes = lines.starts, lines.ends, lines.letters, lines.bytes
    -- The beginning of a word is no hint for three or four letters.
    local least, longest = size - limit, size < 5 and size + limit or 1000
    -- Each mistake can explain one letter that the word does not have. No branches, so that LuaJIT makes one loop of it.
    local places, count, second = list.places, 0, limit == 2 and 0 or -1
    for i = 1, lines.count do
        local missing = band(needed, bnot(letters[i]))
        missing = band(missing, missing - 1)
        missing = band(missing, bor(missing - 1, second))
        local length = ends[i] - starts[i]
        places[count] = i
        count = count + 1 - rshift(bor(missing, -missing, length - least, longest - length), 31)
    end

    -- Hyyrö's bit-parallel distance, with swapped neighbours: a bit for each letter of the query.
    ffi.fill(letterBits, ffi.sizeof(letterBits))
    for i = 0, size - 1 do letterBits[query[i]] = bor(letterBits[query[i]], lshift(1, i)) end
    local given, last = {}, size - 1
    for n = 0, count - 1 do
        local i = places[n]
        local from, to = starts[i], ends[i]
        local more, less, same, before = -1, 0, 0, 0
        local whole, start = size, size
        for at = from, math.min(to, from + size + limit) - 1 do
            local here = letterBits[bytes[at]]
            local swapped = band(lshift(band(bnot(same), here), 1), before)
            same = bor(bxor(tobit(band(here, more) + more), more), here, less, swapped)
            local up, down = bor(less, bnot(bor(same, more))), band(same, more)
            whole = whole + band(rshift(up, last), 1) - band(rshift(down, last), 1)
            start = math.min(start, whole)
            up, down = bor(lshift(up, 1), 1), lshift(down, 1)
            more, less, before = bor(down, bnot(bor(same, up))), band(up, same), here
        end
        -- What was not looked at of a longer word is too much.
        local far = to - from > size + limit and 99 or whole * 2
        if size > 4 and start == 1 then far = math.min(far, 3) end
        if far <= limit * 2 then
            given[far] = (given[far] or 0) + 1
            if given[far] <= most then found(i, far) end
        end
    end
end

-- The lines of the words to show, each with the types that are meant and the form that was typed.
local function search(query)
    local words, forms = list.words, list.forms
    local found, seen, count = {}, {}, 0
    local function add(line, types, form)
        if seen[line] and not (types and seen[line] ~= true) then return end
        if types and seen[line] then
            -- "left" is of one word, but "better" is of "good" and "well", and one word can have a form for two types.
            local had = seen[line]
            for letter in types:gmatch(".") do
                if not had.types:find(letter, 1, true) then had.types = had.types .. letter end
            end
            return
        end
        local one = { line = line, types = types, form = form }
        count = count + 1
        found[count], seen[line] = one, types and one or true
    end

    local isWord = false
    exactly(query, function(line) isWord = true add(line) end)
    -- Irregular forms: the whole one first, then those that begin so ("childr").
    local irregular = false
    for _, whole in ipairs({ true, false }) do
        local from, last = 1, whole and "\t" or ""
        while #query > 2 or whole do
            local at = forms.text:find("\n" .. query .. last, from, true)
            if not at then break end
            local form, line, letter = lineOf(forms, lineAt(forms, at + 1)):match("^(.-)\t(.-)\t(.)")
            add(tonumber(line), letter, form)
            irregular = irregular or whole
            from = at + 1
        end
        if whole then
            if not irregular then
                for _, base in ipairs(regular(query)) do
                    exactly(base[1], function(line)
                        for letter in lineOf(list.senses, line):gmatch("\t(%l)") do
                            if base[2]:find(letter, 1, true) then add(line, letter, query) end
                        end
                    end)
                end
            end
            if isWord or #query < 5 then break end
        end
    end

    local function all(text, from)
        while count < most do
            local at = words.text:find(text, from, true)
            if not at then return end
            local line = lineAt(words, at + 1)
            add(line)
            from = words.starts[line + 1]
        end
    end
    -- The first line has no line end before it.
    if words.text:sub(1, #query) == query then add(1) end
    all("\n" .. query, 1)
    if #query > 1 then all(query, 1) end

    if count < most and #query > 2 then
        local close = {}
        -- What is spelled right is rather not another word.
        local limit = (#query < 5 or found[1] and (isWord or found[1].form == query)) and 1 or 2
        nearly(query, words, limit, function(line, far) close[#close + 1] = { line = line, far = far } end)
        nearly(query, forms, limit, function(i, far)
            local form, line, letter = lineOf(forms, i):match("^(.-)\t(.-)\t(.)")
            close[#close + 1] = { line = tonumber(line), far = far, types = letter, form = form }
        end)
        local first = query:byte()
        for _, one in ipairs(close) do
            -- Few mistake the first letter.
            if words.bytes[words.starts[one.line]] ~= first then one.far = one.far + 1 end
        end
        table.sort(close, function(a, b)
            if a.far ~= b.far then return a.far < b.far end
            if a.line ~= b.line then return a.line < b.line end
            return (a.types or "") < (b.types or "")
        end)
        for _, one in ipairs(close) do
            if count >= most then break end
            add(one.line, one.types, one.form)
        end
    end
    return found
end

local function written(line)
    local shown = lineOf(list.senses, line):match("^[^\t]*")
    return shown ~= "" and shown or lineOf(list.words, line)
end

-- text, the other words with this meaning, examples
local function meaningOf(number, line)
    local fields = {}
    for field in (lineOf(list.meanings, number) .. "\t"):gmatch("(.-)\t") do fields[#fields + 1] = field end
    local same = {}
    for other in (fields[2] or ""):gmatch("%d+") do
        if tonumber(other) ~= line then same[#same + 1] = written(tonumber(other)) end
    end
    return { text = fields[1], same = table.concat(same, ", "), examples = { unpack(fields, 3) } }
end

-- Nothing of what is typed leaves the PC before this is chosen.
local function onTheWeb(word)
    local address = word:gsub(" ", "_"):gsub("[^%w_.~-]", function(c) return ("%%%02X"):format(c:byte()) end)
    return function() glint.open("https://en.wiktionary.org/wiki/" .. address) end
end

-- Up to the last whole word that fits in one line of the panel.
local function short(text)
    if #text <= 95 then return text end
    return text:sub(1, 95):gsub("[%s,;]+%S*$", "") .. "…"
end

local function rowOf(line, letter, numbers, form)
    local word = written(line)
    local meanings, lines = {}, { names[letter]:gsub("^%l", string.upper) .. (form and " (" .. form .. ")" or "") }
    for number in numbers:gmatch("%d+") do meanings[#meanings + 1] = meaningOf(tonumber(number), line) end
    for i, one in ipairs(meanings) do
        lines[#lines + 1] = "\n" .. (#meanings > 1 and i .. ".  " or "") .. one.text
        for _, example in ipairs(one.examples) do lines[#lines + 1] = "“" .. example .. "”" end
        if one.same ~= "" then lines[#lines + 1] = "Also: " .. one.same end
    end
    return {
        title = word,
        subtitle = short(meanings[1].text),
        tag = tags[letter],
        accessory = form,
        preview = { text = table.concat(lines, "\n"), open = true },
        actionTitle = "Copy Meaning",
        action = function() glint.copy(meanings[1].text) end,
        actions = {
            { title = "Copy Word", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = function() glint.copy(word) end },
            { title = "Complete", symbol = "arrow.right", shortcut = "tab", query = "define " .. word },
            { title = "All Meanings", symbol = "list.bullet", page = function(query)
                local rows = {}
                for _, one in ipairs(meanings) do
                    if one.text:lower():find(query:lower(), 1, true) then
                        rows[#rows + 1] = { title = one.text, subtitle = one.examples[1] or one.same, tag = tags[letter],
                            preview = { open = true, text = one.text .. (#one.examples > 0 and "\n\n“" .. table.concat(one.examples, "”\n“") .. "”" or "")
                                .. (one.same ~= "" and "\n\nAlso: " .. one.same or "") },
                            actionTitle = "Copy", action = function() glint.copy(one.text) end }
                    end
                end
                return rows
            end },
            { title = "Look Up in Wiktionary", symbol = "globe", shortcut = "ctrl+o", action = onTheWeb(word) },
        },
    }
end

glint.command("define", { title = "Dictionary", subtitle = "Search words and what they mean", symbol = "book", words = "meaning words" },
    function(query)
        query = folded(query)
        if query == "" or query:find("[%c]") then return end
        -- With Glint's hook for the time limit LuaJIT leaves a compiled loop at each turn, which is a hundred times slower. All
        -- loops here end by themselves after some milliseconds. The next call has the hook again.
        debug.sethook()
        if not list then read() end
        local rows = {}
        for _, one in ipairs(search(query)) do
            for letter, numbers in lineOf(list.senses, one.line):gmatch("\t(%l)([%d ]+)") do
                if #rows < most and (not one.types or one.types:find(letter, 1, true)) then
                    rows[#rows + 1] = rowOf(one.line, letter, numbers, one.form)
                end
            end
        end
        if #rows == 0 then
            return { { title = "No such word", subtitle = query, symbol = "questionmark.circle", actionTitle = "Look Up in Wiktionary",
                action = onTheWeb(query) } }
        end
        return rows
    end)
