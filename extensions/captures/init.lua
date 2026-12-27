-- "shots" shows your screenshots and pictures as tiles, the latest first.
-- Settings: folders = { "D:/Captures" }

local pictures = launcher.userFolder("pictures")
local folders = launcher.settings.folders or { pictures .. "\\Screenshots", pictures .. "\\Captures", pictures }
local endings = { png = true, jpg = true, jpeg = true, webp = true, gif = true, bmp = true }

launcher.command("shots", { title = "Screenshots", subtitle = "And other pictures, the latest first", symbol = "photo",
    words = "pictures images gallery captures" }, function(query)
    local found = {}
    for _, folder in ipairs(folders) do
        for _, file in ipairs(launcher.list(folder) or {}) do
            if not file.folder and endings[(file.name:match("%.(%w+)$") or ""):lower()]
                and file.name:lower():find(query:lower(), 1, true) then
                found[#found + 1] = file
            end
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    local rows = { columns = 4 }
    for i = 1, math.min(#found, 80) do
        local path = found[i].path
        rows[i] = { title = found[i].name, file = path, icon = path, symbol = "photo", actions = {
            { title = "Open", symbol = "arrow.up.forward.app", action = function() launcher.open(path) end },
            { title = "Copy File", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = function() launcher.copyFiles { path } end },
        } }
    end
    if #rows == 0 then return { { title = "No pictures", symbol = "photo" } } end
    return rows
end)
