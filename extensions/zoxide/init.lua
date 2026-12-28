-- Go to your most used folders. Uses [zoxide](https://github.com/ajeetdsouza/zoxide).
--
-- "z name" goes to the folders used most, as zoxide knows them from the terminal. "z code/glint" goes on from there into
-- folders it does not know yet, and finds them by their name the next time.

local function nameOf(path) return path:match("([^\\/]+)[\\/]*$") or path end

local function known(words)
    local arguments = { "query", "--list", "--" }
    for word in words:gmatch("%S+") do arguments[#arguments + 1] = word end
    local result = glint.execute { program = "zoxide", arguments = arguments }
    if not result then return end
    local paths = {}
    for path in result.output:gmatch("[^\r\n]+") do paths[#paths + 1] = path end
    return paths
end

-- The folders below these whose names have the next part, those that begin with it first. When more follows, a folder with
-- just this name is meant.
local function below(folders, part, more)
    local first, second, exact = {}, {}, {}
    part = part:lower()
    for _, folder in ipairs(folders) do
        for _, entry in ipairs(glint.list(folder) or {}) do
            local at = entry.folder and entry.name:lower():find(part, 1, true)
            if at and (part ~= "" or entry.name:sub(1, 1) ~= ".") then
                local found = at == 1 and first or second
                local path = entry.path:gsub("/", "\\")
                found[#found + 1] = path
                if entry.name:lower() == part then exact[#exact + 1] = path end
            end
        end
    end
    if more and #exact > 0 then return exact end
    for _, path in ipairs(second) do first[#first + 1] = path end
    return first
end

local function walk(query)
    local start, rest = query:match("^([^\\]*)\\(.*)$")
    local folders
    if start:match("^%a:$") then
        folders = { start .. "\\" }
    elseif start == "~" then
        folders = { os.getenv("USERPROFILE") }
    else
        folders = {}
        -- Those with the name itself come before those that only have it inside.
        local paths, word = known(start) or {}, (start:match("(%S+)%s*$") or ""):lower()
        for _, exact in ipairs { true, false } do
            for _, path in ipairs(paths) do
                if (nameOf(path):lower() == word) == exact and #folders < 20 then folders[#folders + 1] = path end
            end
        end
    end
    for part, separator in rest:gmatch("([^\\]*)(\\?)") do
        if part == "" and separator == "" then break end
        folders = below(folders, part, separator ~= "")
        if separator == "" then return folders end
    end
    return below(folders, "")
end

glint.command("z", { title = "Often Used Folders", subtitle = "From zoxide; code/glint goes further", symbol = "folder", words = "cd jump" },
    function(query)
        local missing = glint.missing("zoxide", "zoxide", "ajeetdsouza.zoxide")
        if missing then return missing end
        query = query:gsub("/", "\\")
        local paths, seen = {}, {}
        local function add(more)
            for _, path in ipairs(more) do
                if not seen[path:lower()] then
                    seen[path:lower()] = true
                    paths[#paths + 1] = path
                end
            end
        end
        local often = known(query)
        if not often then return { { title = "zoxide does not start", symbol = "exclamationmark.triangle" } } end
        add(often)
        if query:find("\\", 1, true) then
            add(walk(query))
        elseif #paths == 0 and #query > 1 then
            -- Never been there: any folder with this name.
            for _, file in ipairs(glint.findFiles(query, 100)) do
                if file.folder then add { file.path } end
            end
        end
        local rows = {}
        for i = 1, math.min(#paths, 100) do
            local path = paths[i]
            local function go(action)
                return function()
                    action()
                    glint.execute { program = "zoxide", arguments = { "add", path } }
                end
            end
            rows[i] = { title = nameOf(path), subtitle = path, file = path,
                symbol = "folder", actions = {
                    { title = "Open Folder", symbol = "folder", action = go(function() glint.open(path) end) },
                    { title = "Go Into", symbol = "arrow.right", shortcut = "ctrl+right", query = "z " .. path .. "\\" },
                    { title = "Open Terminal", symbol = "terminal", shortcut = "ctrl+enter",
                        action = go(function() glint.run("wt", { "-d", (path:gsub(";", "\\;")) }) end) },
                    { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right", shortcut = "ctrl+e",
                        action = go(function() glint.edit(path) end) },
                    { title = "Copy Path", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                        action = function() glint.copy(path) end },
                } }
        end
        if #rows == 0 then return { { title = "No such folder", symbol = "questionmark.circle" } } end
        return rows
    end)
