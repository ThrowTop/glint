-- Find what takes the most space: "large C:\folder".
--
-- "large C:\folder" shows what takes the most room in a folder, and goes deeper from there.

local function size(bytes)
    if bytes >= 2 ^ 30 then return ("%.1f GB"):format(bytes / 2 ^ 30) end
    if bytes >= 2 ^ 20 then return ("%.0f MB"):format(bytes / 2 ^ 20) end
    return ("%.0f KB"):format(bytes / 1024)
end

-- Counting in PowerShell takes a while for large folders, so each result is kept while the launcher runs.
local known = {}

local script = [[
[Console]::OutputEncoding=[Text.Encoding]::UTF8
$o=[IO.EnumerationOptions]::new();$o.RecurseSubdirectories=$true;$o.IgnoreInaccessible=$true;$o.AttributesToSkip='ReparsePoint'
$n=[IO.EnumerationOptions]::new();$n.IgnoreInaccessible=$true;$n.AttributesToSkip='ReparsePoint'
foreach($d in [IO.DirectoryInfo]::new($env:LAUNCHER_FOLDER).EnumerateDirectories('*',$n)){$s=0L;foreach($f in $d.EnumerateFiles('*',$o)){$s+=$f.Length};"$s`t$($d.FullName)"}
]]

local function measure(folder)
    if known[folder] then return known[folder] end
    local all = {}
    for _, file in ipairs(glint.list(folder) or {}) do
        if not file.folder then all[#all + 1] = { path = file.path, name = file.name, size = file.size } end
    end
    local result = glint.execute { program = "pwsh", arguments = { "-NoProfile", "-Command",
        "$env:LAUNCHER_FOLDER='" .. folder:gsub("'", "''") .. "';" .. script }, line = function(line)
        local bytes, path = line:match("^(%d+)\t([^\r\n]+)")
        if path then
            all[#all + 1] = { path = path, name = path:match("[^\\]+$"), size = tonumber(bytes), folder = true }
        end
    end }
    if not result then return all end
    table.sort(all, function(a, b) return a.size > b.size end)
    known[folder] = all
    return all
end

local page
function page(folder)
    return function(query)
        if not known[folder] then glint.show { { title = "Adding up", subtitle = folder, symbol = "sum" } } end
        local all = measure(folder)
        local total, rows = 0, {}
        for _, each in ipairs(all) do total = total + each.size end
        for _, each in ipairs(all) do
            if each.name:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = each.name, file = each.path, symbol = each.folder and "folder" or "doc", accessory = size(each.size),
                    progress = total > 0 and each.size / total or 0,
                    actions = { each.folder and { title = "Look Inside", symbol = "arrow.right", page = page(each.path) }
                        or { title = "Open", symbol = "arrow.up.forward.app", action = function() glint.open(each.path) end } } }
                if #rows == 100 then break end
            end
        end
        return rows
    end
end

glint.command("large", { title = "What Takes Room", subtitle = "The largest files and folders", symbol = "internaldrive",
    words = "disk usage size space" }, function(query)
    local rows = {}
    if query:match("^%a:[\\/]") and glint.info(query) then
        rows[1] = { title = query, subtitle = "What is large in it", symbol = "folder", page = page((query:gsub("/", "\\"):gsub("(.)\\$", "%1") .. (#query <= 3 and "\\" or ""))) }
    end
    for _, name in ipairs { "home", "downloads", "documents", "videos" } do
        local folder = glint.userFolder(name)
        if folder and query == "" then
            rows[#rows + 1] = { title = folder, subtitle = "What is large in it", symbol = "folder", page = page(folder) }
        end
    end
    return rows
end)

glint.fileActions(function(path, folder)
    if folder then return { { title = "What Takes Room", symbol = "internaldrive", page = page(path) } } end
end)
