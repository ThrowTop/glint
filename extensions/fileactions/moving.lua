-- Moves and copies files into a folder that is chosen, and takes the last move or renaming back.

local moving = {}
local kept = launcher.load() or {}
kept.places = kept.places or {} -- the folders chosen last
kept.undo = kept.undo or {}     -- { from, to } of the last time

local function nameOf(path) return path:match("([^\\]+)\\*$") or path end
local function join(folder, name) return folder:gsub("\\+$", "") .. "\\" .. name end

function moving.remember(moves)
    if #moves == 0 then return end
    kept.undo = moves
    launcher.save(kept)
end

local function transfer(path, folder, copy)
    local to = join(folder, nameOf(path))
    if to:lower() == path:lower() or launcher.info(to) then return nil, "is there already" end
    if folder:lower():sub(1, #path + 1) == path:lower() .. "\\" or folder:lower() == path:lower() then return nil, "cannot go into itself" end
    if not copy and path:sub(1, 2):lower() == to:sub(1, 2):lower() then return launcher.move(path, to) and to, "could not be moved" end
    -- To another drive it can take long, so a program does it and the other extensions go on.
    local info = launcher.info(path)
    local arguments = info and info.folder and { path, to, "/E", copy and "/COPY:DAT" or "/MOVE" }
        or { path:match("^(.*)\\"):gsub(":$", ":\\"), folder, nameOf(path), copy and "/COPY:DAT" or "/MOV" }
    for _, more in ipairs { "/R:1", "/W:1", "/NP", "/NJH", "/NJS" } do arguments[#arguments + 1] = more end
    local result = launcher.execute { program = "robocopy", arguments = arguments }
    return result and result.code < 8 and to, "could not be " .. (copy and "copied" or "moved")
end

local function go(paths, folder, copy)
    return function()
        for i = #kept.places, 1, -1 do
            if kept.places[i]:lower() == folder:lower() then table.remove(kept.places, i) end
        end
        table.insert(kept.places, 1, folder)
        kept.places[13] = nil
        launcher.save(kept)
        launcher.activity { title = (copy and "Copy to " or "Move to ") .. nameOf(folder), text = #paths == 1 and nameOf(paths[1]) or #paths .. " files" }
        launcher.makeFolder(folder)
        local moves, problem = {}, nil
        for i, path in ipairs(paths) do
            local to, why = transfer(path, folder, copy)
            if to then moves[#moves + 1] = { path, to } else problem = nameOf(path) .. " " .. why end
            if #paths > 1 then launcher.activity { progress = i / #paths } end
        end
        if not copy then moving.remember(moves) end
        launcher.activity { text = problem or (#moves == 1 and nameOf(moves[1][2]) or #moves .. " files"), file = #moves == 1 and moves[1][2] or folder,
            failed = problem ~= nil }
    end
end

-- The page that asks for the folder: those chosen last, the usual ones and those of zoxide; or a path, or any name.
function moving.page(paths, copy)
    return function(query)
        local rows, seen = {}, {}
        local function add(folder, about)
            folder = #folder > 3 and folder:gsub("\\+$", "") or folder
            if seen[folder:lower()] or #rows >= 60 then return end
            seen[folder:lower()] = true
            rows[#rows + 1] = { title = nameOf(folder), subtitle = about or folder, symbol = "folder", actionTitle = copy and "Copy Here" or "Move Here",
                action = go(paths, folder, copy) }
        end
        local typed = query:gsub("/", "\\")
        if typed:match("^%a:\\") then
            local info = launcher.info(typed)
            local parent, start = typed:match("^(.*\\)([^\\]*)$")
            if info and info.folder then add(typed) end
            for _, each in ipairs(launcher.list(parent) or {}) do
                if each.folder and each.name:lower():sub(1, #start) == start:lower() then add((each.path:gsub("/", "\\"))) end
            end
            if not info and start ~= "" then add(typed, "A new folder in " .. parent) end
            return rows
        end
        local function matches(folder)
            for word in query:lower():gmatch("%S+") do if not folder:lower():find(word, 1, true) then return false end end
            return true
        end
        for _, folder in ipairs(kept.places) do if matches(folder) and launcher.info(folder) then add(folder) end end
        for _, name in ipairs { "desktop", "documents", "downloads", "pictures", "videos", "music" } do
            local folder = launcher.userFolder(name)
            if folder and matches(folder) then add(folder) end
        end
        launcher.show(rows)
        local arguments = { "query", "--list" }
        for word in query:gmatch("%S+") do arguments[#arguments + 1] = word end
        local often = launcher.execute { program = "zoxide", arguments = arguments }
        for folder in (often and often.code == 0 and often.output or ""):gmatch("[^\r\n]+") do
            if #rows < 25 then add(folder) end
        end
        if query ~= "" then
            launcher.show(rows)
            launcher.wait(0.15)
            for _, each in ipairs(launcher.findFiles(query, 60)) do if each.folder then add(each.path) end end
        end
        return rows
    end
end

launcher.item { title = "Undo Last Move or Rename", subtitle = "Of files, done from the launcher", symbol = "arrow.counterclockwise", words = "back files revert",
    action = function()
        local undone, failed = 0, 0
        for i = #kept.undo, 1, -1 do
            if launcher.move(kept.undo[i][2], kept.undo[i][1]) then undone = undone + 1 else failed = failed + 1 end
        end
        kept.undo = {}
        launcher.save(kept)
        launcher.notify(undone + failed == 0 and "There is nothing to take back" or undone .. (undone == 1 and " file is" or " files are") .. " back where they were",
            failed > 0 and failed .. " could not go back" or nil)
    end }

return moving
