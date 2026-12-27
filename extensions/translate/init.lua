-- Translate with Google: "tr dutch good morning". What you type is sent to Google.
--
-- "tr dutch good morning" translates through Google's web service; "tr good morning" into the first language of the
-- settings. What is typed is sent there when typing pauses.

local codes = { english = "en", dutch = "nl", german = "de", french = "fr", spanish = "es", portuguese = "pt", italian = "it",
    russian = "ru", polish = "pl", japanese = "ja", chinese = "zh-CN", korean = "ko", arabic = "ar", turkish = "tr", swedish = "sv",
    danish = "da", norwegian = "no", finnish = "fi", greek = "el", ukrainian = "uk", czech = "cs", hungarian = "hu", romanian = "ro",
    hindi = "hi", latin = "la", hebrew = "iw", thai = "th", vietnamese = "vi", indonesian = "id" }
local names = {}
for name, code in pairs(codes) do names[code] = name:gsub("^%l", string.upper) end
local to = glint.option("to", { title = "Languages", about = "The first one is the usual one", default = { "en", "nl", "de", "fr", "es" } })

glint.command("tr", { title = "Translate", subtitle = "Through Google", symbol = "character.bubble", words = "language dutch german" },
    function(query)
        local first, rest = query:match("^(%S+)%s+(.+)$")
        local wanted = first and (codes[first:lower()] or (names[first:lower()] and first:lower()))
        local text = wanted and rest or query
        if text == "" then return { { title = "Type a text", subtitle = "tr german good morning", symbol = "character.bubble" } } end
        glint.wait(0.4)
        local rows = {}
        for _, code in ipairs(wanted and { wanted } or to) do
            local answer = glint.fetch("https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&dt=t&tl=" .. code .. "&q="
                .. text:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end))
            local found = answer and answer.ok and glint.decode(answer.body)
            local parts = {}
            for _, part in ipairs(found and found[1] or {}) do parts[#parts + 1] = part[1] end
            local result = table.concat(parts)
            if result ~= "" and result:lower() ~= text:lower() then
                rows[#rows + 1] = { title = result, subtitle = (names[code] or code) .. " from " .. (names[found[3]] or tostring(found[3])),
                    symbol = "character.bubble", preview = #result > 60 and result or nil, actions = {
                        { title = "Copy", symbol = "doc.on.doc", action = function() glint.copy(result) end },
                        { title = "Paste", symbol = "doc.on.clipboard", shortcut = "ctrl+enter", action = function() glint.paste(result) end },
                    } }
                glint.show(rows)
            end
        end
        if #rows == 0 then return { { title = "No translation", symbol = "character.bubble" } } end
        return rows
    end)
