-- Search the text inside your projects. Uses git.
--
-- "grep words" searches the text in the files of your projects, with git, in every repository at once. Enter opens the
-- place in the editor.

local folders = glint.option("folders", { title = "Folders", default = { "C:/custom/code" } })

glint.command("grep", { title = "Search in Projects", subtitle = "The text in their files", symbol = "magnifyingglass",
    words = "find code text content" }, function(query)
    local missing = glint.missing("git", "Git", "Git.Git")
    if missing then return missing end
    if #query < 3 then return { { title = "Type three letters or more", subtitle = "\"in:name words\" looks in one project only", symbol = "magnifyingglass" } } end
    glint.wait(0.25)
    local only, words = query:match("^in:(%S+)%s+(.+)$")
    words = words or query
    local rows = {}
    for _, folder in ipairs(folders) do
        local projects = glint.list(folder) or {}
        table.sort(projects, function(a, b) return a.time > b.time end)
        for _, project in ipairs(projects) do
            if project.folder and (not only or project.name:lower():find(only:lower(), 1, true)) and glint.info(project.path .. "/.git") then
                -- As it is written, without regard to capitals unless there are some.
                local result = glint.execute { program = "git", folder = project.path, arguments = { "grep", "-n", "-I", "-F",
                    "--max-count=5", "--full-name", words:lower() == words and "-i" or "--no-color", "-e", words } }
                for file, line, text in (result and result.output or ""):gmatch("([^:\r\n]+):(%d+):([^\r\n]*)") do
                    local path = (project.path .. "/" .. file):gsub("/", "\\")
                    rows[#rows + 1] = { title = text:gsub("^%s+", ""):sub(1, 160), file = path, symbol = "doc.text",
                        subtitle = project.name .. "/" .. file .. ":" .. line, actions = {
                            { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right",
                                action = function() glint.edit(path, tonumber(line)) end },
                            { title = "Copy Line", symbol = "doc.on.doc", action = function() glint.copy(text) end },
                        } }
                    if #rows == 200 then return rows end
                end
                glint.show(rows)
            end
        end
    end
    if #rows == 0 then return { { title = "Nothing was found", symbol = "magnifyingglass" } } end
    return rows
end)
