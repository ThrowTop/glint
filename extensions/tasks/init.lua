-- "run" lists what the projects can run: scripts of package.json, recipes of a justfile, targets of a Makefile, cargo and dev.ps1.
-- "run launcher test" narrows it down. Enter runs it in a terminal that stays open.
-- Settings: folders = { "C:/custom/code" }

local folders = launcher.settings.folders or { "C:/custom/code" }

local function tasksOf(project)
    local tasks = {}
    local function add(name, command, about) tasks[#tasks + 1] = { name = name, command = command, about = about } end
    local package = launcher.readFile(project .. "\\package.json")
    package = package and launcher.decode(package)
    if type(package) == "table" and type(package.scripts) == "table" then
        local tool = launcher.info(project .. "\\bun.lock") and "bun" or launcher.info(project .. "\\pnpm-lock.yaml") and "pnpm" or "npm"
        for name, does in pairs(package.scripts) do add(name, tool .. " run " .. name, tostring(does)) end
    end
    local just = launcher.readFile(project .. "\\justfile")
    for name in ("\n" .. (just or "")):gmatch("\n([%w_-]+)[^\n:=]*:[^=]") do add(name, "just " .. name, "justfile") end
    local make = launcher.readFile(project .. "\\Makefile")
    for name in ("\n" .. (make or "")):gmatch("\n([%w_-]+)%s*:[^=]") do add(name, "make " .. name, "Makefile") end
    if launcher.info(project .. "\\Cargo.toml") then
        for _, name in ipairs { "build", "run", "test" } do add(name, "cargo " .. name, "Cargo.toml") end
    end
    local dev = launcher.readFile(project .. "\\dev.ps1")
    local set = dev and dev:match("ValidateSet%(([^)]*)%)")
    for name in (set or ""):gmatch("'([^']+)'") do add(name, "./dev.ps1 " .. name, "dev.ps1") end
    return tasks
end

launcher.command("run", { title = "Run a Task", subtitle = "Scripts of the projects", symbol = "play", words = "npm just make cargo script build" },
    function(query)
        local words = {}
        for word in query:lower():gmatch("%S+") do words[#words + 1] = word end
        local projects = {}
        for _, folder in ipairs(folders) do
            for _, entry in ipairs(launcher.list(folder) or {}) do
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
                        action = function() launcher.run("wt", { "-d", path, "pwsh", "-NoExit", "-Command", task.command }) end, actions = {
                            { title = "Run in the Background", symbol = "timer", shortcut = "ctrl+enter", action = function()
                                launcher.activity { title = project.name .. " " .. task.name, text = "Running" }
                                local last = ""
                                local result, problem = launcher.execute { program = "pwsh", folder = path, arguments = { "-NoProfile", "-Command", task.command .. "; exit $LASTEXITCODE" },
                                    line = function(line)
                                        if line:find("%S") then last = line launcher.activity { text = line } end
                                    end }
                                local good = result and result.code == 0
                                launcher.activity { text = good and "Done: " .. last or problem or last, failed = not good }
                                launcher.notify(project.name .. " " .. task.name, good and "Done" or "Failed")
                            end },
                            { title = "Copy Command", symbol = "doc.on.doc", action = function() launcher.copy(task.command) end },
                        } }
                    if #rows == 100 then return rows end
                end
            end
        end
        if #rows == 0 then rows[1] = { title = "Nothing to run", symbol = "play" } end
        return rows
    end)
