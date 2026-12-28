-- Run scripts of your projects: "run glint test". From npm, just, make, cargo and dev.ps1.
--
-- "run" lists what the projects can run: scripts of package.json, recipes of a justfile, targets of a Makefile, cargo and dev.ps1.
-- "run launcher test" narrows it down. Enter runs it in a terminal that stays open.

local folders = glint.option("folders", { title = "Folders", default = { "C:/custom/code" } })

local function tasksOf(project)
    local tasks = {}
    local function add(name, command, about) tasks[#tasks + 1] = { name = name, command = command, about = about } end
    local package = glint.readFile(project .. "\\package.json")
    package = package and glint.decode(package)
    if type(package) == "table" and type(package.scripts) == "table" then
        local tool = glint.info(project .. "\\bun.lock") and "bun" or glint.info(project .. "\\pnpm-lock.yaml") and "pnpm" or "npm"
        for name, does in pairs(package.scripts) do add(name, tool .. " run " .. name, tostring(does)) end
    end
    local just = glint.readFile(project .. "\\justfile")
    for name in ("\n" .. (just or "")):gmatch("\n([%w_-]+)[^\n:=]*:[^=]") do add(name, "just " .. name, "justfile") end
    local make = glint.readFile(project .. "\\Makefile")
    for name in ("\n" .. (make or "")):gmatch("\n([%w_-]+)%s*:[^=]") do add(name, "make " .. name, "Makefile") end
    if glint.info(project .. "\\Cargo.toml") then
        for _, name in ipairs { "build", "run", "test" } do add(name, "cargo " .. name, "Cargo.toml") end
    end
    local dev = glint.readFile(project .. "\\dev.ps1")
    local set = dev and dev:match("ValidateSet%(([^)]*)%)")
    for name in (set or ""):gmatch("'([^']+)'") do add(name, "./dev.ps1 " .. name, "dev.ps1") end
    return tasks
end

glint.command("run", { title = "Run a Script", subtitle = "Scripts of the projects", symbol = "play", words = "npm just make cargo script build" },
    function(query)
        local missing = glint.missing("pwsh", "PowerShell 7", "Microsoft.PowerShell")
        if missing then return missing end
        local words = {}
        for word in query:lower():gmatch("%S+") do words[#words + 1] = word end
        local projects = {}
        for _, folder in ipairs(folders) do
            for _, entry in ipairs(glint.list(folder) or {}) do
                if entry.folder then projects[#projects + 1] = entry end
            end
        end
        table.sort(projects, function(a, b) return a.time > b.time end)
        local rows = {}
        for _, project in ipairs(projects) do
            local path = project.path:gsub("/", "\\")
            for _, task in ipairs(tasksOf(path)) do
                local all, text = true, (project.name .. " " .. task.name):lower()
                for _, word in ipairs(words) do all = all and text:find(word, 1, true) ~= nil end
                if all then
                    rows[#rows + 1] = { title = project.name .. "  " .. task.name, subtitle = task.command .. "   " .. task.about, symbol = "play", actionTitle = "Run",
                        action = function() glint.run("wt", { "-d", path, "pwsh", "-NoExit", "-Command", task.command }) end, actions = {
                            { title = "Run in the Background", symbol = "timer", shortcut = "ctrl+enter", action = function()
                                glint.activity { title = project.name .. " " .. task.name, text = "Running" }
                                local last = ""
                                local result, problem = glint.execute { program = "pwsh", folder = path, arguments = { "-NoProfile", "-Command", task.command .. "; exit $LASTEXITCODE" },
                                    line = function(line)
                                        if line:find("%S") then last = line glint.activity { text = line } end
                                    end }
                                local good = result and result.code == 0
                                -- What it said last, for the opened pill.
                                local lines = {}
                                for line in (result and result.output .. "\n" .. result.errors or ""):gmatch("[^\r\n]+") do
                                    if line:find("%S") then lines[#lines + 1] = line:gsub("\t", "  ") end
                                end
                                glint.activity { text = good and "Done: " .. last or problem or last, failed = not good,
                                    details = table.concat(lines, "\n", math.max(1, #lines - 7)) }
                                glint.notify(project.name .. " " .. task.name, good and "Done" or "Failed")
                            end },
                            { title = "Copy Command", symbol = "doc.on.doc", action = function() glint.copy(task.command) end },
                        } }
                    if #rows == 100 then return rows end
                end
            end
        end
        if #rows == 0 then rows[1] = { title = "Nothing to run", symbol = "play" } end
        return rows
    end)
