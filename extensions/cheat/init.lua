-- Show how a command line program is used, from [tldr-pages](https://github.com/tldr-pages/tldr).
--
-- "cheat tar" shows how a command line program is used, from tldr-pages on GitHub. Asked when typing pauses.

local base = "https://raw.githubusercontent.com/tldr-pages/tldr/main/pages/"

glint.command("cheat", { title = "Cheat Sheet", subtitle = "How a command is used", symbol = "book",
    words = "tldr man help command example" }, function(query)
    local name = query:lower():gsub("^%s+", ""):gsub("%s+$", ""):gsub("%s+", "-")
    if name == "" then return { { title = "Type the name of a command", symbol = "book" } } end
    glint.wait(0.3)
    local page, problem, address
    for _, place in ipairs { "windows/", "common/", "linux/" } do
        local answer
        address = place .. name:gsub("[^%w%-_%.%+]", "") .. ".md"
        answer, problem = glint.fetch(base .. address)
        if answer and answer.ok then page = answer.body break end
        if not answer then break end
    end
    if not page then return { { title = problem or "There is no page for it", subtitle = name, symbol = "book" } } end

    local rows, about, description = {}, nil, {}
    for line in page:gmatch("[^\r\n]+") do
        local command = line:match("^`(.*)`$")
        if line:match("^> ") and not line:match("^> More information") then
            description[#description + 1] = line:sub(3)
        elseif line:match("^%- ") then
            about = line:sub(3):gsub(":$", "")
        elseif command then
            -- "{{[-x|--long]}}" offers two ways to write the same.
            command = command:gsub("{{%[([^|{}]*)|[^{}]*%]}}", "%1"):gsub("{{(.-)}}", "%1")
            rows[#rows + 1] = { title = command, subtitle = about, symbol = "terminal", actions = {
                { title = "Copy", symbol = "doc.on.doc", action = function() glint.copy(command) end },
                { title = "Paste", symbol = "doc.on.clipboard", shortcut = "ctrl+enter",
                    action = function() glint.paste(command) end },
                { title = "Run", symbol = "play", query = "> " .. command },
            } }
        end
    end
    table.insert(rows, 1, { title = name, subtitle = table.concat(description, " "), symbol = "book",
        actionTitle = "Open the Page", action = function() glint.open("https://github.com/tldr-pages/tldr/blob/main/pages/" .. address) end })
    return rows
end)
