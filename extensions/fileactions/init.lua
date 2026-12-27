-- What can be done with any file, on the right arrow: rename, copy, zip, hash, recycle and more.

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
            if not launcher.move(path, folder .. "\\" .. new) then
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
