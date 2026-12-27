-- Send files to your other PCs, or to anyone with a link. Uses [beam](https://github.com/ThrowTop/beam).
--
-- "beam" sends files to your other PCs, or to anyone with a link. In the settings it can also be put among the actions of
-- every file.

local program = glint.option("program", { title = "Program", kind = "file",
    default = os.getenv("LOCALAPPDATA") .. "\\Programs\\beam\\beam.exe" })
local everywhere = glint.option("actions", { title = "Among the actions of every file", default = false })
if not glint.info(program) then return end

-- The paired PCs, asked from beam once and again each time "beam" is typed.
local peers
local function paired()
    local result = glint.execute { program = program, arguments = { "peers" } }
    peers = {}
    for name in (result and result.output or ""):gmatch("%x+  ([^\r\n]+)") do peers[#peers + 1] = name end
    return peers
end

local function named(paths)
    local name = paths[1]:match("([^\\/]+)[\\/]*$") or paths[1]
    return #paths == 1 and name or name .. " and " .. #paths - 1 .. " more"
end

local function size(bytes)
    if bytes >= 1e9 then return ("%.1f GB"):format(bytes / 1e9) end
    return ("%.0f MB"):format(bytes / 1e6)
end

local function howFar(event)
    local text = size(event.done) .. " of " .. size(event.total)
    return event.speed > 0 and text .. ", " .. size(event.speed) .. "/s" or text
end

-- Runs beam and gives each of its events (beam's docs/json.md). False for a beam before 0.1.4, which has none.
local function events(arguments, take)
    local any = false
    local result, problem = glint.execute { program = program, arguments = arguments, line = function(line)
        local event = glint.decode(line)
        if type(event) == "table" and event.event then
            any = true
            take(event)
        end
    end }
    if not result then
        take { event = "error", problem = problem }
        return true
    end
    return any
end

local function send(name, paths)
    return function()
        local title = named(paths) .. " to " .. name
        glint.activity { title = title, text = "Connecting" }
        local ended, problem
        local new = events({ "send", "--json", "--wait", name, unpack(paths) }, function(event)
            if event.event == "connecting" then
                glint.activity { text = event.problem and "Waiting: " .. event.problem or "Connecting" }
            elseif event.event == "progress" then
                glint.activity { text = howFar(event), progress = event.total > 0 and event.done / event.total or 1 }
            elseif event.event == "failed" then
                problem = event.file .. ": " .. event.problem
            elseif event.event == "error" then
                problem = event.problem
            elseif event.event == "finished" then
                ended = event
            end
        end)
        if not new then
            glint.activity { gone = true }
            glint.run(program, { "--send", name, unpack(paths) })
        elseif ended and ended.failed == 0 then
            glint.activity { text = ended.sent == 0 and "Already there" or "Sent" }
            glint.notify("Sent to " .. name, named(paths))
        else
            if ended then problem = ended.failed .. " not sent. " .. (problem or "") end
            glint.activity { text = problem or "beam ended", failed = true }
            glint.notify("Not sent to " .. name, problem)
        end
    end
end

-- The link lives as long as this goes on.
local function link(paths)
    return function()
        local title = "Link to " .. named(paths)
        glint.activity { title = title, text = "Making the link" }
        local people, problem = {}, nil
        local function tell()
            local done, busy = 0, nil
            for _, one in pairs(people) do
                if one.state == "done" then done = done + 1 end
                if one.state == "receiving" then busy = one end
            end
            glint.activity { text = busy and howFar(busy) or done > 0 and "Downloaded by " .. done or "Copied. Stop ends the link",
                progress = busy and busy.total > 0 and busy.done / busy.total or nil }
        end
        local new = events({ "link", "--json", unpack(paths) }, function(event)
            if event.event == "link" then
                glint.copy(event.url)
                glint.activity { copy = event.url }
            elseif event.event == "ready" then
                tell()
                glint.notify("Link copied", "It works until you stop it in Glint.")
            elseif event.event == "reconnecting" then
                glint.activity { text = "Connecting again" }
            elseif event.event == "receiver" then
                people[event.number] = event
                tell()
            elseif event.event == "error" then
                problem = event.problem
            end
        end)
        if not new then
            glint.activity { gone = true }
            glint.run(program, { "--link", unpack(paths) })
        else
            glint.activity { text = problem or "beam ended", failed = true }
        end
    end
end
local function targets(paths)
    local rows = {}
    for _, name in ipairs(peers or paired()) do
        rows[#rows + 1] = { title = "Beam to " .. name, symbol = "paperplane", action = send(name, paths) }
    end
    rows[#rows + 1] = { title = "Beam to Anyone, with a Link", symbol = "link", action = link(paths) }
    return rows
end

if everywhere then
    glint.fileActions(function(path) return targets { path } end)
    glint.filesActions(targets)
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
