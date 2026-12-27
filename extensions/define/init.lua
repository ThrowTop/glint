-- Look up an English word, on [dictionaryapi.dev](https://dictionaryapi.dev).
--
-- "define word" shows what an English word means, from dictionaryapi.dev.

glint.command("define", { title = "Dictionary", subtitle = "What an English word means", symbol = "book", words = "meaning" },
    function(word)
        if not word:match("^[%a' -]+$") then return end
        glint.wait(0.3)
        local answer, problem = glint.fetch("https://api.dictionaryapi.dev/api/v2/entries/en/" .. word:gsub(" ", "%%20"))
        local entries = answer and answer.ok and glint.decode(answer.body)
        if not entries then
            return { { title = problem or "No such word", subtitle = word, symbol = "questionmark.circle" } }
        end
        local rows = {}
        for _, entry in ipairs(entries) do
            for _, meaning in ipairs(entry.meanings or {}) do
                for _, one in ipairs(meaning.definitions or {}) do
                    local example = type(one.example) == "string" and one.example or ""
                    local same = table.concat(meaning.synonyms or {}, ", ")
                    rows[#rows + 1] = {
                        title = one.definition,
                        subtitle = example,
                        symbol = "book",
                        accessory = meaning.partOfSpeech,
                        preview = { text = one.definition .. (example ~= "" and "\n\n\"" .. example .. "\"" or "")
                            .. (same ~= "" and "\n\nAlso: " .. same or "") },
                        actionTitle = "Copy",
                        action = function() glint.copy(one.definition) end,
                    }
                end
            end
        end
        return rows
    end)
