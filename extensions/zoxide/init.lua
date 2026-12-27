-- "z name" goes to the folders used most, as zoxide knows them from the terminal.
-- Settings: editor = "code"

local editor = launcher.settings.editor or "code"

launcher.command("z", { title = "Often Used Folders", subtitle = "From zoxide", symbol = "folder", words = "cd jump" },
    function(query)
        local arguments = { "query", "--list" }
        for word in query:gmatch("%S+") do arguments[#arguments + 1] = word end
        local result = launcher.execute { program = "zoxide", arguments = arguments }
        if not result then
            return { { title = "zoxide is not installed", symbol = "exclamationmark.triangle" } }
        end
        local rows = {}
        for path in result.output:gmatch("[^\r\n]+") do
            local function go(action)
                return function()
                    action()
                    launcher.execute { program = "zoxide", arguments = { "add", path } }
                end
            end
            rows[#rows + 1] = { title = path:match("([^\\/]+)[\\/]*$") or path, subtitle = path, iconOf = path,
                symbol = "folder", actions = {
                    { title = "Open Folder", symbol = "folder", action = go(function() launcher.open(path) end) },
                    { title = "Open Terminal", symbol = "terminal", shortcut = "ctrl+enter",
                        action = go(function() launcher.run("wt", { "-d", (path:gsub(";", "\\;")) }) end) },
                    { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right", shortcut = "ctrl+e",
                        action = go(function() launcher.run(editor, { path }, true) end) },
                    { title = "Copy Path", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                        action = function() launcher.copy(path) end },
                } }
            if #rows == 100 then break end
        end
        return rows
    end)
