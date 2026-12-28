-- Search your GitHub repositories. Uses [gh](https://cli.github.com).
--
-- "repo name" lists your repositories on GitHub, through GitHub's own program (gh). Read once a day.

local kept = glint.load() or {}

local function read()
    local result, problem = glint.execute { program = "gh", arguments = { "repo", "list", "--limit", "300", "--json",
        "nameWithOwner,description,url,isPrivate,pushedAt" } }
    if result and result.code == 4 then return nil, true end -- not signed in
    if not result or result.code ~= 0 then return result and result.errors or problem end
    kept = { time = os.time(), repositories = glint.decode(result.output) or {} }
    table.sort(kept.repositories, function(a, b) return (a.pushedAt or "") > (b.pushedAt or "") end)
    glint.save(kept)
end

local into = glint.option("folder", { title = "Clone into", kind = "folder", default = glint.userFolder("home") .. "\\source\\repos" })

local function clone(one)
    return function()
        local target = into .. "\\" .. one.nameWithOwner:match("[^/]+$")
        glint.activity { title = one.nameWithOwner, text = "Cloning" }
        local result, problem = glint.execute { program = "gh", arguments = { "repo", "clone", one.nameWithOwner, target } }
        if result and result.code == 0 then
            glint.activity { text = "Cloned", file = target }
        else
            glint.activity { text = result and result.errors or problem, failed = true }
        end
    end
end

glint.command("repo", { title = "GitHub Repositories", subtitle = "Your own", symbol = "cube", words = "gh git" },
    function(query)
        local missing = glint.missing("gh", "GitHub CLI", "GitHub.cli")
        if missing then return missing end
        local problem, unknown
        if not kept.time or os.time() - kept.time > 86400 then problem, unknown = read() end
        if unknown then
            return { { title = "Sign In to GitHub", subtitle = "Once, in a terminal", symbol = "person", actionTitle = "Sign In",
                action = function() glint.run("cmd", { "/k", "gh", "auth", "login" }) end } }
        end
        local rows = {}
        for _, one in ipairs(kept.repositories or {}) do
            if (one.nameWithOwner .. " " .. (one.description or "")):lower():find(query:lower(), 1, true) then
                local function page(title, symbol, path, shortcut)
                    return { title = title, symbol = symbol, shortcut = shortcut,
                        action = function() glint.open(one.url .. path) end }
                end
                rows[#rows + 1] = { title = one.nameWithOwner, subtitle = one.description ~= "" and one.description or nil,
                    symbol = one.isPrivate and "lock" or "cube", accessory = (one.pushedAt or ""):sub(1, 10), actions = {
                        page("Open", "globe", ""),
                        page("Issues", "exclamationmark.triangle", "/issues", "ctrl+i"),
                        page("Pull Requests", "arrow.left.arrow.right", "/pulls", "ctrl+r"),
                        page("Actions", "play", "/actions"),
                        { title = "Clone", symbol = "square.and.arrow.down", action = clone(one) },
                        { title = "Copy Address", symbol = "link", shortcut = "ctrl+shift+c",
                            action = function() glint.copy(one.url) end },
                    } }
            end
        end
        if #rows == 0 then
            rows[1] = { title = problem and "GitHub cannot be read" or "Nothing found", subtitle = problem,
                symbol = "exclamationmark.triangle" }
        end
        return rows
    end)
