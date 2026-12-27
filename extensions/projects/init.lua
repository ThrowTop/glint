-- Open a project in the editor.
--
-- "p name" lists the project folders. Enter opens one in the editor.

local folders = glint.option("folders", { title = "Folders",
    default = { "C:/custom/code", os.getenv("USERPROFILE") .. "/source/repos" } })

glint.command("p", { title = "Projects", subtitle = "Open one in the editor", symbol = "hammer", words = "code repo git" },
    function(query)
        local found = {}
        for _, folder in ipairs(folders) do
            for _, entry in ipairs(glint.list(folder) or {}) do
                if entry.folder and entry.name:sub(1, 1) ~= "." and entry.name:lower():find(query:lower(), 1, true) then
                    found[#found + 1] = entry
                end
            end
        end
        table.sort(found, function(a, b) return a.time > b.time end)
        local rows = {}
        for i = 1, math.min(#found, 100) do
            local path = found[i].path:gsub("/", "\\")
            rows[i] = { title = found[i].name, subtitle = path, file = path, symbol = "folder", actions = {
                { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right",
                    action = function() glint.edit(path) end },
                { title = "Open Folder", symbol = "folder", shortcut = "ctrl+o", action = function() glint.open(path) end },
                { title = "Open Terminal", symbol = "terminal", shortcut = "ctrl+enter",
                    action = function() glint.run("wt", { "-d", (path:gsub(";", "\\;")) }) end },
                { title = "Open on GitHub", symbol = "globe", shortcut = "ctrl+g", action = function()
                    local result = glint.execute { program = "git", folder = path,
                        arguments = { "remote", "get-url", "origin" } }
                    local address = result and result.output:match("%S+")
                    if address then
                        glint.open((address:gsub("^git@([^:]+):", "https://%1/"):gsub("%.git$", "")))
                    else
                        glint.notify(found[i].name, "It has no remote")
                    end
                end },
                { title = "Copy Path", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                    action = function() glint.copy(path) end },
            } }
        end
        return rows
    end)
