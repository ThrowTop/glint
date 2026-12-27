-- What can be done with any file, on the right arrow: rename, copy, zip, hash, recycle and more. For files selected in
-- Explorer, write this in config.lua: launcher.hotkey("ctrl+alt+a", { run = "Act on Selected Files" })

local moving = require("moving")

local function parts(path)
    local folder, name = path:match("^(.*)\\([^\\]+)$")
    local stem, ending = (name or path):match("^(.+)(%.[^.]+)$")
    return folder or path, name or path, stem or name or path, ending or ""
end

-- A name in the folder that is still free.
local function free(folder, stem, ending)
    local path = folder .. "\\" .. stem .. ending
    local number = 2
    while launcher.info(path) do
        path = string.format("%s\\%s %d%s", folder, stem, number, ending)
        number = number + 1
    end
    return path
end

local function rename(path)
    local folder, name, stem, ending = parts(path)
    return function(query)
        if query == "" then
            return { { title = "Type the new name", subtitle = name, symbol = "pencil" } }
        end
        -- Without an ending it keeps its own.
        local new = query:find("%.%w+$") and query or query .. ending
        if new:find('[\\/:*?"<>|]') then
            return { { title = "A name cannot have \\ / : * ? \" < > |", symbol = "exclamationmark.triangle" } }
        end
        return { { title = "Rename to " .. new, subtitle = name, symbol = "pencil", actionTitle = "Rename", action = function()
            if launcher.move(path, folder .. "\\" .. new) then
                moving.remember { { path, folder .. "\\" .. new } }
            else
                launcher.notify("It could not be renamed", "Is there one with this name already?")
            end
        end } }
    end
end

local function hash(path)
    return function()
        local rows = {}
        for _, kind in ipairs { "SHA256", "SHA1", "MD5" } do
            local result = launcher.execute { program = "certutil", arguments = { "-hashfile", path, kind } }
            local value = result and result.output:match("\n(%x+)\r?\n")
            rows[#rows + 1] = { title = value or "It could not be read", subtitle = kind, symbol = "number",
                actionTitle = "Copy", action = value and function() launcher.copy(value) end }
            launcher.show(rows)
        end
    end
end

local archives = { [".zip"] = true, [".7z"] = true, [".rar"] = true, [".tar"] = true, [".gz"] = true, [".tgz"] = true,
    [".xz"] = true }

launcher.fileActions(function(path, folder)
    local parent, name, stem, ending = parts(path)
    if folder then stem, ending = name, "" end
    local rows = {}
    local function add(title, symbol, action, more)
        local row = more or {}
        row.title, row.symbol, row.action = title, symbol, action
        rows[#rows + 1] = row
    end
    add(folder and "Copy Folder" or "Copy File", "doc.on.doc", function() launcher.copyFiles { path } end)
    add("Copy Name", "doc.on.doc", function() launcher.copy(name) end)
    if folder then
        add("Open Terminal", "terminal", function() launcher.run("wt", { "-d", path }) end)
    else
        add("Open With…", "arrow.up.forward.app",
            function() launcher.run("rundll32", "shell32.dll,OpenAs_RunDLL " .. path) end)
    end
    add("Open in Visual Studio Code", "chevron.left.forwardslash.chevron.right",
        function() launcher.run("code", { path }, true) end)
    if #path <= 3 then return rows end -- a drive
    add("Rename", "pencil", nil, { page = rename(path) })
    add("Move to…", "folder", nil, { page = moving.page({ path }) })
    add("Copy to…", "folder.badge.plus", nil, { page = moving.page({ path }, true) })
    if not folder then add("Hash", "number", nil, { page = hash(path) }) end
    if archives[ending:lower()] then
        add("Unpack", "folder.badge.plus", function()
            local to = free(parent, stem:gsub("%.tar$", ""), "")
            launcher.activity { title = "Unpack " .. name }
            launcher.makeFolder(to)
            local result = launcher.execute { program = "tar", arguments = { "-xf", path, "-C", to } }
            local good = result and result.code == 0
            launcher.activity { text = good and to or (result and result.errors or "tar did not start"), file = to, failed = not good }
        end)
    else
        add("Compress to Zip", "doc", function()
            local to = free(parent, stem, ".zip")
            launcher.activity { title = "Compress " .. name }
            local result = launcher.execute { program = "tar", arguments = { "-a", "-cf", to, "-C", parent, name } }
            local good = result and result.code == 0
            launcher.activity { text = good and to or (result and result.errors or "tar did not start"),
                file = good and to or nil, failed = not good }
        end)
    end
    add("Move to Recycle Bin", "trash", function()
        if not launcher.recycle(path) then launcher.notify("It could not be recycled", name) end
    end)
    return rows
end)

-- Several files at once. "photo {n}" numbers them; {name} is the name each has now, {date} the day it was changed.
local function renameAll(paths)
    return function(query)
        if query == "" then
            return { { title = "Type the new name", subtitle = "{n} for the number, {name} for the old name, {date} for the day it was changed",
                symbol = "pencil" } }
        end
        local rows, moves, taken, clash = {}, {}, {}, false
        if not query:find("{", 1, true) then query = query .. " {n}" end
        for number, path in ipairs(paths) do
            local folder, name, stem, ending = parts(path)
            local info = launcher.info(path)
            if info and info.folder then stem, ending = name, "" end
            local width = #tostring(#paths)
            local values = { n = string.format("%0" .. width .. "d", number), name = stem, date = info and os.date("%Y-%m-%d", info.time) or "" }
            local new = query:gsub("{(%w+)}", values):gsub('[\\/:*?"<>|]', "-") .. ending
            local to = folder .. "\\" .. new
            clash = clash or taken[to:lower()] or (to:lower() ~= path:lower() and launcher.info(to) ~= nil)
            taken[to:lower()] = true
            moves[#moves + 1] = { path, to }
            rows[#rows + 1] = { title = new, subtitle = name, symbol = "doc" }
        end
        table.insert(rows, 1, clash and { title = "Two would have the same name, or one is taken", symbol = "exclamationmark.triangle" }
            or { title = "Rename " .. #paths .. " Files", symbol = "pencil", action = function()
                local failed, done = 0, {}
                for _, move in ipairs(moves) do
                    if move[1] ~= move[2] then
                        if launcher.move(move[1], move[2]) then done[#done + 1] = move else failed = failed + 1 end
                    end
                end
                moving.remember(done)
                if failed > 0 then launcher.notify(failed .. " could not be renamed") end
            end })
        return rows
    end
end

launcher.filesActions(function(paths)
    local folder = parts(paths[1])
    local function each(action)
        return function() for _, path in ipairs(paths) do action(path) end end
    end
    local rows = {
        { title = "Copy Files", symbol = "doc.on.doc", action = function() launcher.copyFiles(paths) end },
        { title = "Copy Paths", symbol = "doc.on.doc", action = function() launcher.copy(table.concat(paths, "\r\n")) end },
        { title = "Open All", symbol = "arrow.up.forward.app", action = each(launcher.open) },
        { title = "Rename All", symbol = "pencil", page = renameAll(paths) },
        { title = "Move All to…", symbol = "folder", page = moving.page(paths) },
        { title = "Copy All to…", symbol = "folder.badge.plus", page = moving.page(paths, true) },
        { title = "Compress to One Zip", symbol = "doc", action = function()
            local _, _, name = parts(folder)
            local to = free(folder, name ~= "" and name or "Files", ".zip")
            launcher.activity { title = "Compress " .. #paths .. " files" }
            local arguments = { "-a", "-cf", to }
            for _, path in ipairs(paths) do
                local parent, own = parts(path)
                for _, argument in ipairs { "-C", parent, own } do arguments[#arguments + 1] = argument end
            end
            local result = launcher.execute { program = "tar", arguments = arguments }
            local good = result and result.code == 0
            launcher.activity { text = good and to or (result and result.errors or "tar did not start"),
                file = good and to or nil, failed = not good }
        end },
        { title = "Move All to Recycle Bin", symbol = "trash", action = function()
            local failed = 0
            for _, path in ipairs(paths) do if not launcher.recycle(path) then failed = failed + 1 end end
            if failed > 0 then launcher.notify(failed .. " could not be recycled") end
        end },
    }
    if #paths == 2 then
        table.insert(rows, 4, { title = "Compare", symbol = "arrow.left.arrow.right", action = function()
            launcher.run("code", { "--diff", paths[1], paths[2] }, true)
        end })
    end
    return rows
end)

launcher.item { title = "Act on Selected Files", subtitle = "Those selected in Explorer", symbol = "checkmark.circle", words = "convert rename zip",
    action = function()
        local files = launcher.selectedFiles()
        if #files == 0 then return launcher.notify("No files are selected") end
        launcher.showActions(files)
    end }
