-- Show your screenshots as tiles.
--
-- "shots" shows your screenshots and pictures as tiles, the latest first. Enter copies one, and Ctrl+Enter or a
-- click with Ctrl opens it. Folders in the folders count too, those named by
-- month or day ("2026-12") only as far back as needed.

local pictures = glint.userFolder("pictures")
local folders = glint.option("folders", { title = "Folders",
    default = { pictures .. "\\Screenshots", pictures .. "\\Captures", pictures } })
local most = 80
local endings = { png = true, jpg = true, jpeg = true, webp = true, gif = true, bmp = true }

glint.command("shots", { title = "Screenshots", subtitle = "And other pictures, the latest first", symbol = "photo",
    words = "pictures images gallery captures" }, function(query)
    local found, seen = {}, {}
    -- Gives the folders in it.
    local function look(folder)
        local below = {}
        if seen[folder:lower()] then return below end
        seen[folder:lower()] = true
        for _, file in ipairs(glint.list(folder) or {}) do
            if file.folder then below[#below + 1] = file
            elseif endings[(file.name:match("%.(%w+)$") or ""):lower()] and file.name:lower():find(query:lower(), 1, true) then
                found[#found + 1] = file
            end
        end
        return below
    end
    for _, folder in ipairs(folders) do
        local dated = {}
        for _, below in ipairs(look((folder:gsub("/", "\\")))) do
            if below.name:match("^%d%d%d%d%-%d%d") then dated[#dated + 1] = below else look(below.path) end
        end
        table.sort(dated, function(a, b) return a.name > b.name end)
        local before = #found
        for _, month in ipairs(dated) do
            if #found - before >= most then break end
            look(month.path)
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    local rows = { columns = 4 }
    for i = 1, math.min(#found, most) do
        local path = found[i].path
        rows[i] = { title = found[i].name, file = path, icon = path, symbol = "photo", actions = {
            { title = "Copy", symbol = "doc.on.doc", action = function()
                -- As a picture an animation would stand still.
                if path:lower():match("%.gif$") or not glint.copyPicture(path) then glint.copyFiles { path } end
            end },
            { title = "Open", symbol = "arrow.up.forward.app", shortcut = "ctrl+enter", action = function() glint.open(path) end },
            { title = "Copy File", symbol = "doc", action = function() glint.copyFiles { path } end },
        } }
    end
    if #rows == 0 then return { { title = "No pictures", symbol = "photo" } } end
    return rows
end)
