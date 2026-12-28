-- Show which repositories have changes, and commit them. Uses git.
--
-- "git" shows the repositories in your project folders: what is changed, and what is not pushed or pulled.

local folders = glint.option("folders", { title = "Folders", default = { "C:/custom/code" } })

local function git(folder, ...)
    local result = glint.execute { program = "git", folder = folder, arguments = { ... } }
    return result and result.code == 0 and result.output or nil
end

local function act(title, folder, ...)
    local arguments = { ... }
    return function()
        glint.activity { title = title .. " " .. folder:match("[^\\/]+$") }
        local result, problem = glint.execute { program = "git", folder = folder, arguments = arguments }
        local good = result and result.code == 0
        local said = result and (result.output .. "\n" .. result.errors):match("([^\r\n]+)%s*$")
        glint.activity { text = said or problem or "Done", details = result and (result.output .. result.errors) or nil, failed = not good }
    end
end

local function commits(folder)
    return function(query)
        local rows = {}
        for hash, by, age, title in (git(folder, "log", "-60", "--format=%h\t%an\t%ar\t%s") or ""):gmatch("([^\t\r\n]+)\t([^\t]*)\t([^\t]*)\t([^\r\n]*)") do
            if title:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = title, subtitle = by, accessory = age, symbol = "number", actions = {
                    { title = "Changes", symbol = "text.quote", page = function()
                        return { { title = title, subtitle = hash, symbol = "number",
                            preview = { text = (git(folder, "show", "--stat", "-p", hash) or ""):sub(1, 20000), code = true },
                            action = function() glint.copy(hash) end, actionTitle = "Copy Hash" } }
                    end },
                    { title = "Copy Hash", symbol = "doc.on.doc", shortcut = "ctrl+shift+c", action = function() glint.copy(hash) end },
                } }
            end
        end
        return rows
    end
end

-- Everything that is changed becomes one commit; the preview shows what that is.
local function commit(folder)
    return function(query)
        local changes = git(folder, "status", "--short") or ""
        if changes == "" then return { { title = "Nothing is changed", symbol = "checkmark" } } end
        return { { title = query ~= "" and "Commit: " .. query or "Type what was done", subtitle = "All changes; nothing is pushed", symbol = "checkmark.circle",
            preview = { text = changes, code = true }, actionTitle = "Commit", action = query ~= "" and function()
                glint.activity { title = "Commit " .. folder:match("[^\\/]+$") }
                local result = glint.execute { program = "git", folder = folder, arguments = { "add", "-A" } }
                if result and result.code == 0 then
                    result = glint.execute { program = "git", folder = folder, arguments = { "commit", "-m", query } }
                end
                local good = result and result.code == 0
                glint.activity { text = good and query or result and (result.errors .. result.output):match("[^\r\n]+") or "git did not start", failed = not good }
            end or nil } }
    end
end

glint.command("git", { title = "Repositories", subtitle = "What is changed and not pushed", symbol = "folder",
    words = "status projects commit push" }, function(query)
    local missing = glint.missing("git", "Git", "Git.Git")
    if missing then return missing end
    local found = {}
    for _, folder in ipairs(folders) do
        for _, each in ipairs(glint.list(folder) or {}) do
            if each.folder and each.name:lower():find(query:lower(), 1, true) and glint.info(each.path .. "/.git") then
                each.path = each.path:gsub("/", "\\")
                found[#found + 1] = each
            end
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    local rows = {}
    for i, each in ipairs(found) do
        rows[i] = { title = each.name, subtitle = "…", file = each.path, symbol = "folder", actions = {
            { title = "Commits", symbol = "list.bullet", page = commits(each.path) },
            { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right", shortcut = "ctrl+enter",
                action = function() glint.edit(each.path) end },
            { title = "Commit All", symbol = "checkmark.circle", page = commit(each.path) },
            { title = "Pull", symbol = "arrow.down.circle", action = act("Pull", each.path, "pull", "--ff-only") },
            { title = "Push", symbol = "square.and.arrow.up", action = act("Push", each.path, "push") },
            { title = "Fetch", symbol = "arrow.clockwise", action = act("Fetch", each.path, "fetch", "--all") },
        } }
    end
    glint.show(rows)
    for i, each in ipairs(found) do
        local status = git(each.path, "status", "--porcelain=v2", "--branch")
        if status then
            local branch = status:match("# branch.head ([^\r\n]+)") or "?"
            local ahead, behind = status:match("# branch.ab %+(%d+) %-(%d+)")
            local changed = 0
            for _ in ("\n" .. status):gmatch("\n[12u?] ") do changed = changed + 1 end
            local parts = { branch }
            if changed > 0 then parts[#parts + 1] = changed .. " changed" end
            if ahead and ahead ~= "0" then parts[#parts + 1] = ahead .. " to push" end
            if behind and behind ~= "0" then parts[#parts + 1] = behind .. " to pull" end
            if not ahead then parts[#parts + 1] = "no remote" end
            rows[i].subtitle = table.concat(parts, " · ")
            rows[i].accessory = (changed > 0 or (ahead and ahead ~= "0")) and "●" or nil
            if changed > 0 then rows[i].preview = { text = git(each.path, "status", "--short") or "", code = true } end
        end
        if i % 4 == 0 then glint.show(rows) end
    end
    return rows
end)
