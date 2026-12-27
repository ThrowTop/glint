-- Run a PowerShell command: "> command".
--
-- "> command" runs a command of PowerShell and shows what it writes. Ctrl+Enter opens a terminal with it.

local shell = glint.option("shell", { title = "Shell", choices = { { "pwsh", "PowerShell 7" }, { "powershell", "Windows PowerShell" } }, default = "pwsh" })
local folder = glint.option("folder", { title = "Folder it runs in", kind = "folder" })
local about = { title = "Run Command", subtitle = "And see here what it says", symbol = "terminal",
    words = "shell powershell terminal cmd" }

local history = glint.load() or {}

local function remember(command)
    for i, other in ipairs(history) do
        if other == command then table.remove(history, i) break end
    end
    table.insert(history, 1, command)
    history[101] = nil
    glint.save(history)
end

local function output(command)
    local result, done
    -- A page asks again with every letter typed on it, which only filters.
    return function(query)
        if not done then
            remember(command)
            glint.show { { title = command, subtitle = "Running", symbol = "terminal" } }
            local problem
            result, problem = glint.execute { program = shell, arguments = { "-NoLogo", "-NoProfile", "-Command",
                "[Console]::OutputEncoding = [Text.Encoding]::UTF8; $PSStyle.OutputRendering = 'PlainText'; " .. command },
                folder = folder }
            result = result or { code = -1, output = "", errors = problem }
            done = true
        end
        local all = result.output .. result.errors
        local rows = { {
            title = result.code == 0 and "Done" or "Ended with " .. result.code,
            subtitle = command,
            symbol = result.code == 0 and "checkmark.circle" or "exclamationmark.triangle",
            preview = { text = all, code = true },
            actionTitle = "Copy All",
            action = function() glint.copy(all) end,
        } }
        for line in all:gmatch("[^\r\n]+") do
            if #rows > 200 then break end
            if line:match("%S") and line:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = line, symbol = "chevron.right", preview = { text = all, code = true },
                    actionTitle = "Copy Line", action = function() glint.copy(line) end }
            end
        end
        return rows
    end
end

local function rowFor(command, subtitle)
    -- One for the page, so what it types there does not run it again.
    local show = output(command)
    return {
        title = command,
        subtitle = subtitle,
        symbol = "terminal",
        actions = {
            { title = "Run", symbol = "play", page = function(query)
                return show(query)
            end },
            { title = "Run in a Terminal", symbol = "macwindow", shortcut = "ctrl+enter", action = function()
                remember(command)
                local there = folder and "Set-Location -LiteralPath '" .. folder:gsub("'", "''") .. "'; " or ""
                glint.run(shell, { "-NoExit", "-Command", there .. command })
            end },
            { title = "Change", symbol = "pencil", query = "> " .. command },
        },
    }
end

glint.command(">", about, function(query)
    local rows = {}
    if query ~= "" then rows[1] = rowFor(query, "Run with " .. shell) end
    for _, command in ipairs(history) do
        if #rows < 30 and command ~= query and command:lower():find(query:lower(), 1, true) then
            rows[#rows + 1] = rowFor(command, "Used before")
        end
    end
    return rows
end)
