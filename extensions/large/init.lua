-- Find what takes the most space: "large C:\folder".
--
-- "large C:\folder" shows what takes the most room in a folder, and goes deeper from there.

-- Counting takes a while for large folders, so each result is kept while the launcher runs.
local known = {}

local function measure(folder)
    if known[folder] then return known[folder] end
    local all, folders = {}, {}
    for _, each in ipairs(glint.list(folder) or {}) do
        all[#all + 1] = { path = each.path, name = each.name, size = each.size, folder = each.folder }
        if each.folder then folders[#folders + 1] = each.path end
    end
    local sizes = glint.folderSizes(folders)
    for _, each in ipairs(all) do
        if each.folder then each.size = sizes[each.path] end
    end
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
                rows[#rows + 1] = { title = each.name, file = each.path, symbol = each.folder and "folder" or "doc", accessory = glint.size(each.size),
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
