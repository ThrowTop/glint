-- Write down a note, or list them. Kept in Documents\notes.md.
--
-- "n text" writes a line down; "n" lists what was written. Kept in notes.md in Documents, one line each.

local file = glint.option("file", { title = "File", kind = "file", default = glint.userFolder("documents") .. "/notes.md" })

local function read()
    local content, problem = glint.readFile(file)
    -- Writing after a failed read would lose what is there.
    if not content and problem ~= "missing" then error(file .. ": " .. problem) end
    local lines = {}
    for line in (content or ""):gmatch("([^\n]*)\n?") do lines[#lines + 1] = (line:gsub("\r$", "")) end
    while lines[#lines] == "" do lines[#lines] = nil end
    return lines
end

local function write(lines)
    local text = table.concat(lines, "\n") .. (#lines > 0 and "\n" or "")
    if not glint.writeFile(file, text) then error(file .. " cannot be written") end
end

glint.command("n", { title = "Notes", subtitle = "n and what to remember", symbol = "note.text", words = "todo write" },
    function(query)
        local rows = {}
        if query ~= "" then
            rows[1] = { title = query, subtitle = "Write it down", symbol = "square.and.pencil", actionTitle = "Write",
                action = function()
                    local lines = read()
                    lines[#lines + 1] = "- " .. query
                    write(lines)
                end }
        end
        local lines = read()
        for i = #lines, 1, -1 do
            local line = lines[i]
            local text = line:gsub("^%- ", "")
            if text ~= "" and text:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = text, symbol = "note.text", actions = {
                    { title = "Copy", symbol = "doc.on.doc", action = function() glint.copy(text) end },
                    { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true, action = function()
                        local now = read()
                        for j = #now, 1, -1 do
                            if now[j] == line then table.remove(now, j) break end
                        end
                        write(now)
                    end },
                    { title = "Open the File", symbol = "doc.text", shortcut = "ctrl+o",
                        action = function() glint.open(file) end },
                } }
            end
        end
        return rows
    end)
