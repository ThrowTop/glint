-- Write down notes and things to do, and tick them off. Kept in Documents\notes.md.
--
-- "n text" writes a line down and "n" lists all; "todo text" writes something to do and "todo" lists only those. Kept in notes.md in
-- Documents, one line each: "- text", "- [ ] to do", "- [x] done", as other programs for Markdown know it.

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

local function add(line)
    return function()
        local lines = read()
        lines[#lines + 1] = line
        write(lines)
    end
end

-- Puts another line in its place, or none. It can have moved since it was shown.
local function change(line, to)
    return function()
        local lines = read()
        for i = #lines, 1, -1 do
            if lines[i] == line then
                if to then lines[i] = to else table.remove(lines, i) end
                break
            end
        end
        write(lines)
    end
end

-- The latest first, but what is done last. `tasks`: only what is to do.
local function rowsOf(query, tasks)
    local rows, done = {}, {}
    local lines = read()
    for i = #lines, 1, -1 do
        local line = lines[i]
        local mark, rest = line:match("^%- %[([ xX])%] ?(.*)$")
        local text = rest or line:gsub("^%- ", "")
        if text ~= "" and (mark or not tasks) and text:lower():find(query:lower(), 1, true) then
            local ticked = mark and mark ~= " "
            local copy = { title = "Copy", symbol = "doc.on.doc", action = function() glint.copy(text) end }
            local tick = { title = ticked and "Not Done Yet" or mark and "Done" or "Make It a To-Do", symbol = "checkmark", keepOpen = true,
                action = change(line, (ticked or not mark) and "- [ ] " .. text or "- [x] " .. text) }
            local into = ticked and done or rows
            into[#into + 1] = { title = text, symbol = ticked and "checkmark.circle" or mark and "stop.circle" or "note.text", actions = {
                mark and tick or copy, mark and copy or tick,
                { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true, action = change(line) },
                { title = "Open the File", symbol = "doc.text", shortcut = "ctrl+o", action = function() glint.open(file) end },
            } }
        end
    end
    for _, row in ipairs(done) do rows[#rows + 1] = row end
    return rows
end

glint.command("n", { title = "Notes", subtitle = "n and what to remember", symbol = "note.text", words = "write" }, function(query)
    local rows = rowsOf(query)
    if query ~= "" then
        table.insert(rows, 1, { title = query, subtitle = "Write it down", symbol = "square.and.pencil", actions = {
            { title = "Write", symbol = "square.and.pencil", action = add("- " .. query) },
            { title = "Write as a To-Do", symbol = "stop.circle", shortcut = "ctrl+enter", action = add("- [ ] " .. query) },
        } })
    end
    if #rows == 0 then rows[1] = { title = "Nothing is written down", subtitle = "n and what to remember", symbol = "note.text" } end
    return rows
end)

glint.command("todo", { title = "To Do", subtitle = "Write down and tick off", symbol = "list.bullet", words = "tasks list reminders" }, function(query)
    local rows = rowsOf(query, true)
    if query ~= "" then
        table.insert(rows, 1, { title = "Add \"" .. query .. "\"", symbol = "plus", actionTitle = "Add", action = add("- [ ] " .. query) })
    end
    if #rows == 0 then rows[1] = { title = "Nothing to do", subtitle = "todo milk", symbol = "checkmark" } end
    return rows
end)

if glint.option("home", { title = "To-dos on the empty panel", default = false }) then
    glint.home(function()
        local left = {}
        for _, row in ipairs(rowsOf("", true)) do
            if row.symbol == "stop.circle" and #left < 4 then left[#left + 1] = row end
        end
        return left
    end)
end
