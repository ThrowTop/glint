-- Send files to your other PCs, or to anyone with a link. Uses [beam](https://github.com/ThrowTop/beam).
--
-- "beam" sends files to your other PCs, or to anyone with a link: those marked here, copied, or downloaded last. It is
-- also among what can be done with any file.

local program = glint.option("program", { title = "Program", kind = "file",
    default = os.getenv("LOCALAPPDATA") .. "\\Programs\\beam\\beam.exe" })
if not glint.info(program) then return end

-- The paired PCs, asked from beam once and again each time "beam" is typed.
local peers
local function paired()
    local result = glint.execute { program = program, arguments = { "peers" } }
    peers = {}
    for name in (result and result.output or ""):gmatch("%x+  ([^\r\n]+)") do peers[#peers + 1] = name end
    return peers
end

-- beam's window shows how far it is, and tries again until the other PC is there.
local function send(name, paths)
    return function() glint.run(program, { "--send", name, unpack(paths) }) end
end
local function link(paths)
    return function() glint.run(program, { "--link", unpack(paths) }) end
end

local function targets(paths)
    local rows = {}
    for _, name in ipairs(peers or paired()) do
        rows[#rows + 1] = { title = "Beam to " .. name, symbol = "paperplane", action = send(name, paths) }
    end
    rows[#rows + 1] = { title = "Beam to Anyone, with a Link", symbol = "link", action = link(paths) }
    return rows
end

glint.fileActions(function(path) return targets { path } end)
glint.filesActions(targets)

local function named(paths)
    local name = paths[1]:match("([^\\/]+)[\\/]*$") or paths[1]
    return #paths == 1 and name or name .. " and " .. #paths - 1 .. " more"
end

local function latestDownload()
    local best
    for _, file in ipairs(glint.list(glint.userFolder("downloads")) or {}) do
        local ending = (file.name:match("%.(%w+)$") or ""):lower()
        if not file.folder and file.name:lower() ~= "desktop.ini" and ending ~= "crdownload" and ending ~= "part" and ending ~= "tmp"
            and (not best or file.time > best.time) then
            best = file
        end
    end
    return best and { best.path }
end

-- Which file goes there.
local function files(sending)
    return function(query)
        local rows = {}
        local function add(title, paths)
            if paths and #paths > 0 then
                rows[#rows + 1] = { title = title, subtitle = named(paths), iconOf = paths[1], actionTitle = "Beam", action = sending(paths) }
            end
        end
        if query == "" then
            add("Latest Download", latestDownload())
            rows[#rows + 1] = { title = "Selected in Explorer", subtitle = "Or type to find a file", symbol = "checkmark.circle",
                actionTitle = "Beam", action = function()
                    local paths = glint.selectedFiles()
                    if #paths == 0 then return glint.notify("No files are selected") end
                    sending(paths)()
                end }
            return rows
        end
        for _, file in ipairs(glint.findFiles(query, 50)) do
            rows[#rows + 1] = { title = file.path:match("([^\\/]+)$") or file.path, subtitle = file.path, iconOf = file.path,
                actionTitle = "Beam", action = sending { file.path } }
        end
        if #rows == 0 then return { { title = "No file has this name", symbol = "magnifyingglass" } } end
        return rows
    end
end

glint.command("beam", { title = "Beam", subtitle = "Send files to your other PCs", iconOf = program, symbol = "paperplane",
    words = "send share transfer files laptop" }, function(query)
    local rows = {}
    local function add(row)
        if (row.title .. " " .. (row.subtitle or "")):lower():find(query:lower(), 1, true) then rows[#rows + 1] = row end
    end
    add { title = "Open Beam", subtitle = "Its window", iconOf = program, action = function() glint.run(program) end }
    for _, name in ipairs(paired()) do
        add { title = "Send to " .. name, subtitle = "Choose a file", symbol = "display",
            page = files(function(paths) return send(name, paths) end) }
    end
    add { title = "Send to Anyone, with a Link", subtitle = "Choose a file", symbol = "link", page = files(link) }
    add { title = "Received Files", subtitle = "Open the folder", symbol = "tray", action = function()
        local result = glint.execute { program = program, arguments = { "folder" } }
        local folder = result and result.output:match("[^\r\n]+")
        if folder then glint.open(folder) end
    end }
    return rows
end)
