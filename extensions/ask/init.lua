-- Ask Claude a question. Uses the [claude](https://github.com/anthropics/claude-code) program.
--
-- "ask question" asks Claude through its own program (claude). Nothing is sent before Enter, and it counts toward your use.

local model = glint.option("model", { title = "Model", choices = { { "haiku", "Haiku" }, { "sonnet", "Sonnet" }, { "opus", "Opus" } }, default = "haiku" })

local function answer(question)
    local text
    -- The page asks again with every letter typed on it, which only filters.
    return function(query)
        if not text then
            glint.show { { title = "Thinking", subtitle = question, symbol = "wand.and.stars" } }
            local result, problem = glint.execute { program = "claude", folder = os.getenv("TEMP"), arguments = { "-p",
                "--model", model, "--tools", "", "--append-system-prompt",
                "Answer in plain text without Markdown, as short as the question allows." }, input = question }
            text = result and (result.output ~= "" and result.output or result.errors) or problem or ""
        end
        local rows = {}
        for line in text:gmatch("[^\r\n]+") do
            if line:match("%S") and line:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = line, symbol = "text.quote", preview = text, actions = {
                    { title = "Copy Line", symbol = "doc.on.doc", action = function() glint.copy(line) end },
                    { title = "Copy All", symbol = "doc.on.clipboard", shortcut = "ctrl+shift+c",
                        action = function() glint.copy(text) end },
                } }
            end
        end
        return rows
    end
end

glint.command("ask", { title = "Ask Claude", subtitle = "A short question", symbol = "wand.and.stars", words = "ai" },
    function(query)
        if query == "" then return end
        return { { title = query, subtitle = "Ask Claude", symbol = "wand.and.stars", actionTitle = "Ask",
            page = answer(query) } }
    end)
