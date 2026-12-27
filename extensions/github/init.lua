-- "repo name" lists your repositories on GitHub, through GitHub's own program (gh). Read once a day.
-- Settings: folder = "C:/custom/code", where to clone to

local kept = launcher.load() or {}

local function read()
    local result, problem = launcher.execute { program = "gh", arguments = { "repo", "list", "--limit", "300", "--json",
        "nameWithOwner,description,url,isPrivate,pushedAt" } }
    if not result or result.code ~= 0 then return result and result.errors or problem end
    kept = { time = os.time(), repositories = launcher.decode(result.output) or {} }
    table.sort(kept.repositories, function(a, b) return (a.pushedAt or "") > (b.pushedAt or "") end)
    launcher.save(kept)
end

local function clone(one)
    return function()
        local folder = launcher.settings.folder or launcher.userFolder("home") .. "\\source\\repos"
        local target = folder .. "\\" .. one.nameWithOwner:match("[^/]+$")
        launcher.activity { title = one.nameWithOwner, text = "Cloning" }
        local result, problem = launcher.execute { program = "gh", arguments = { "repo", "clone", one.nameWithOwner, target } }
        if result and result.code == 0 then
            launcher.activity { text = "Cloned", file = target }
        else
            launcher.activity { text = result and result.errors or problem, failed = true }
        end
    end
end

launcher.command("repo", { title = "GitHub Repositories", subtitle = "Your own", symbol = "cube", words = "gh git" },
    function(query)
        local problem
        if not kept.time or os.time() - kept.time > 86400 then problem = read() end
        local rows = {}
        for _, one in ipairs(kept.repositories or {}) do
            if (one.nameWithOwner .. " " .. (one.description or "")):lower():find(query:lower(), 1, true) then
                local function page(title, symbol, path, shortcut)
                    return { title = title, symbol = symbol, shortcut = shortcut,
                        action = function() launcher.open(one.url .. path) end }
                end
                rows[#rows + 1] = { title = one.nameWithOwner, subtitle = one.description ~= "" and one.description or nil,
                    symbol = one.isPrivate and "lock" or "cube", accessory = (one.pushedAt or ""):sub(1, 10), actions = {
                        page("Open", "globe", ""),
                        page("Issues", "exclamationmark.triangle", "/issues", "ctrl+i"),
                        page("Pull Requests", "arrow.left.arrow.right", "/pulls", "ctrl+r"),
                        page("Actions", "play", "/actions"),
                        { title = "Clone", symbol = "square.and.arrow.down", action = clone(one) },
                        { title = "Copy Address", symbol = "link", shortcut = "ctrl+shift+c",
                            action = function() launcher.copy(one.url) end },
                    } }
            end
        end
        if #rows == 0 then
            rows[1] = { title = problem and "GitHub cannot be read" or "Nothing found", subtitle = problem,
                symbol = "exclamationmark.triangle" }
        end
        return rows
    end)
