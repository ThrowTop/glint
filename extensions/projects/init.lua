-- Your projects: open one, see what is changed, run its scripts, search its text. Uses git.
--
-- "p" lists the projects and "git" those that are repositories; both say what is changed, and what is not pushed or pulled. Enter
-- opens a project in the editor, and in "git" its commits on the website. "run" and "grep" are in files of their own.

local folders = require("folders")
require("run")
require("grep")

-- Only looks, so it takes no lock that would be in the way of another git, or stay when this one is ended.
local function git(folder, ...)
    local result = glint.execute { program = "git", folder = folder, arguments = { "--no-optional-locks", ... } }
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

-- Where it is on the web: "https://github.com/owner/name", and the site's name. Nothing when it is nowhere.
local function website(folder)
    local first, origin, remote
    for line in (glint.readFile(folder .. "\\.git\\config") or ""):gmatch("[^\r\n]+") do
        remote = line:match('^%s*%[remote "(.-)"%]') or not line:match("^%s*%[") and remote or nil
        local url = remote and line:match("^%s*url%s*=%s*(.-)%s*$")
        if url then
            first = first or url
            if remote == "origin" then origin = origin or url end
        end
    end
    local url = origin or first
    if not url then return end
    -- https://host/path, ssh://git@host:22/path or git@host:path
    local host, path = url:match("^%a+://([^/]+)/(.+)$")
    if not host then host, path = url:match("^([%w@._-]+):([^\\].*)$") end
    host = host and host:gsub("^.*@", ""):gsub(":%d+$", "")
    -- A folder on this PC, or a name from the settings of ssh.
    if not host or not host:find(".", 1, true) then return end
    local names = { ["github.com"] = "GitHub", ["gitlab.com"] = "GitLab", ["bitbucket.org"] = "Bitbucket", ["codeberg.org"] = "Codeberg" }
    return "https://" .. host .. "/" .. path:gsub("/+$", ""):gsub("%.git$", ""), names[host] or host
end

-- The commits of the branch it has there, or of the usual one while it is not pushed.
local function commits(folder, site)
    return function()
        local branch = (git(folder, "rev-parse", "--abbrev-ref", "@{upstream}") or ""):match("^[^/]+/([^\r\n]+)")
        local place = site:find("gitlab", 1, true) and "/-/commits" or "/commits"
        if branch and (site:find("bitbucket", 1, true) or site:find("codeberg", 1, true)) then place = place .. "/branch" end
        branch = branch and "/" .. branch:gsub("[^%w/._~-]", function(c) return ("%%%02X"):format(c:byte()) end) or ""
        glint.open(site .. place .. branch)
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

-- Those with this in their name, the latest first.
local function projects(query, repositories)
    local found = {}
    for _, folder in ipairs(folders) do
        for _, each in ipairs(glint.list(folder) or {}) do
            if each.folder and each.name:sub(1, 1) ~= "." and each.name:lower():find(query:lower(), 1, true) then
                each.path = each.path:gsub("/", "\\")
                each.repository = glint.info(each.path .. "\\.git") ~= nil
                if each.repository or not repositories then found[#found + 1] = each end
            end
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    return found
end

local function rowOf(each, commitsFirst)
    local path = each.path
    local actions = {
        { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right", shortcut = commitsFirst and "ctrl+enter" or nil,
            action = function() glint.edit(path) end },
        { title = "Open Folder", symbol = "folder", action = function() glint.open(path) end },
        { title = "Open Terminal", symbol = "terminal", shortcut = not commitsFirst and "ctrl+enter" or nil,
            action = function() glint.run("wt", { "-d", (path:gsub(";", "\\;")) }) end },
    }
    if each.repository then
        local site, name = website(path)
        if site then
            table.insert(actions, commitsFirst and 1 or 2, { title = "Commits on " .. name, symbol = "list.bullet", action = commits(path, site) })
            table.insert(actions, 3, { title = "Open on " .. name, symbol = "globe", shortcut = "ctrl+shift+enter",
                action = function() glint.open(site) end })
        end
        for _, action in ipairs {
            { title = "Commit All", symbol = "checkmark.circle", page = commit(path) },
            { title = "Pull", symbol = "arrow.down.circle", action = act("Pull", path, "pull", "--ff-only") },
            { title = "Push", symbol = "square.and.arrow.up", action = act("Push", path, "push") },
            { title = "Fetch", symbol = "arrow.clockwise", action = act("Fetch", path, "fetch", "--all") },
        } do actions[#actions + 1] = action end
    end
    actions[#actions + 1] = { title = "Run a Script", symbol = "play", query = "run " .. each.name .. " " }
    return { title = each.name, subtitle = each.repository and "…" or path, file = path, symbol = "folder", actions = actions }
end

-- What git says of it, in its row.
local function tell(row, path)
    local status = git(path, "status", "--porcelain=v2", "--branch")
    if not status then row.subtitle = path return end
    local branch = status:match("# branch.head ([^\r\n]+)") or "?"
    local ahead, behind = status:match("# branch.ab %+(%d+) %-(%d+)")
    local changed = 0
    for _ in ("\n" .. status):gmatch("\n[12u?] ") do changed = changed + 1 end
    local parts = { branch }
    if changed > 0 then parts[#parts + 1] = changed .. " changed" end
    if ahead and ahead ~= "0" then parts[#parts + 1] = ahead .. " to push" end
    if behind and behind ~= "0" then parts[#parts + 1] = behind .. " to pull" end
    if not ahead then parts[#parts + 1] = "no remote" end
    row.subtitle = table.concat(parts, " · ")
    row.accessory = (changed > 0 or (ahead and ahead ~= "0")) and "●" or nil
    if changed > 0 then row.preview = { text = git(path, "status", "--short") or "", code = true } end
end

local function list(query, repositories)
    local found = projects(query, repositories)
    local rows = {}
    for i = 1, math.min(#found, 100) do rows[i] = rowOf(found[i], repositories) end
    if #rows == 0 then return { { title = repositories and "No such repository" or "No such project", symbol = "folder" } } end
    glint.show(rows)
    for i, row in ipairs(rows) do
        if found[i].repository then tell(row, found[i].path) end
        if i % 4 == 0 then glint.show(rows) end
    end
    return rows
end

glint.command("p", { title = "Projects", subtitle = "Open one, and see what is changed", symbol = "hammer", words = "code repo" },
    function(query) return list(query, false) end)

glint.command("git", { title = "Repositories", subtitle = "What is changed and not pushed", symbol = "folder", words = "status commit push" },
    function(query)
        local missing = glint.missing("git", "Git", "Git.Git")
        return missing or list(query, true)
    end)
