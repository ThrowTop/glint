-- Find, install, update and remove programs with winget.
--
-- "wg name" finds programs. Tab goes on to what has an update and to what is installed. Enter installs or updates one, which goes on
-- while the launcher is closed. "wgu" begins with the updates.

-- What is installed, by id, and when that was asked. Asking takes about a second.
local installed, asked
-- Programs whose new version has another kind of installer, by id: winget does not update these, only uninstall and install them.
local replaced = {}

-- Runs winget for one program. True, or false and what it said last. Meanwhile tell gets how far it is: a text, and 0 to 1 while it
-- downloads. winget's words are in the owner's language, so only addresses, numbers and their order count.
local function winget(verb, id, tell)
    local arguments = { verb, "--id", id, "--exact", "--silent", "--disable-interactivity", "--accept-source-agreements" }
    if verb ~= "uninstall" then arguments[#arguments + 1] = "--accept-package-agreements" end
    if verb == "upgrade" then arguments[#arguments + 1] = "--include-unknown" end
    local last, size, part, downloads
    local function line(text)
        local percent = tonumber(text:match("^\27(%d+)$"))
        if percent then
            part = percent / 100
        elseif text:find("https?://") and verb ~= "uninstall" then
            downloads = true
            return tell("Downloading")
        elseif text:match("[%d.,]+ %a+ +/ +[%d.,]+ %a+") then
            size = text:match("[%d.,]+ %a+ +/ +[%d.,]+ %a+"):gsub(" +", " ")
        else
            if not text:match("%a%a") then return end
            last = text
            -- What it says after the download is that the file is good, and then the installer runs.
            if downloads and (part or size) then
                downloads = false
                local whole = size and size:match("/ (.+)$")
                tell("Installing since " .. os.date("%H:%M") .. (whole and ", " .. whole .. " downloaded" or ""))
            end
            return
        end
        if downloads then tell("Downloading" .. (size and " " .. size:gsub(" / ", " of ") or ""), part) end
    end
    local result, problem = glint.execute { program = "winget", arguments = arguments, terminal = true, line = line }
    installed = nil
    if result and result.code == 0 then
        replaced[id] = nil
        return true
    end
    if result and result.code % 2 ^ 32 == 0x8A15008E then
        replaced[id] = true
        return false, "Its installer has changed. Choose it again to reinstall it."
    end
    return false, problem or last or ""
end

-- For the pill of one program.
local function tell(text, part) glint.activity { text = text, progress = part or -1 } end

local words = { install = { "Installing", "Installed" }, upgrade = { "Updating", "Updated" }, uninstall = { "Uninstalling", "Uninstalled" } }

local function change(id, title, verb)
    return function()
        glint.activity { title = title, text = words[verb][1] }
        local done, problem = winget(verb, id, tell)
        glint.activity { text = done and words[verb][2] or problem, failed = not done }
        glint.notify(title, done and words[verb][2] or problem)
    end
end

local function reinstall(id, title)
    return function()
        glint.activity { title = title, text = "Uninstalling" }
        local done, problem = winget("uninstall", id, tell)
        if done then
            glint.activity { text = "Installing" }
            done, problem = winget("install", id, tell)
            if not done then problem = "Uninstalled, but the new version was not installed: " .. problem end
        end
        glint.activity { text = done and "Updated" or problem, failed = not done }
        glint.notify(title, done and "Updated" or problem)
    end
end

-- Where each letter of a UTF-8 text begins, and one place behind it. The wide ones of Chinese, Japanese and Korean take
-- two columns of the table.
local function letters(text)
    local at = {}
    for place, first in text:gmatch("()([%z\1-\127\194-\244])") do
        at[#at + 1] = place
        if first:byte() >= 227 and first:byte() <= 237 then at[#at + 1] = place end
    end
    at[#at + 1] = #text + 1
    return at
end

-- winget only writes a table for people: the columns begin where their headings do.
local function parse(output)
    local places, found
    for line in output:gmatch("[^\r\n]+") do
        line = line:gsub("^[%s%-\\|/]*\r", "")
        if found then
            local cells, at = {}, letters(line)
            for i, place in ipairs(places) do
                local stop = places[i + 1] and at[places[i + 1]] or #line + 1
                cells[i] = line:sub(at[place] or #line + 1, stop - 1):gsub("%s+$", "")
            end
            if cells[2] and cells[2]:match("^%S+$") then found[#found + 1] = cells end
        elseif line:match("^%-%-%-+$") then
            found = {}
        else
            places = {}
            local at, columns = letters(line), {}
            for column, place in ipairs(at) do columns[place] = columns[place] or column end
            for place in line:gmatch("()%S+") do places[#places + 1] = columns[place] end
        end
    end
    return found or {}
end

local function known()
    if installed and os.time() - asked < 300 then return installed end
    local result, problem = glint.execute { program = "winget", arguments = { "list", "--source", "winget", "--disable-interactivity",
        "--accept-source-agreements" } }
    if not result then return nil, problem end
    local all = {}
    for _, cells in ipairs(parse(result.output)) do
        local one = { title = cells[1], id = cells[2], version = cells[3] or "", newer = cells[4] and cells[4]:match("^%d%S*$") }
        all[#all + 1], all[one.id] = one, one
    end
    table.sort(all, function(a, b) return a.title:lower() < b.title:lower() end)
    installed, asked = all, os.time()
    return all
end

local function updateAll(list)
    return function()
        glint.activity { title = "Update programs", text = "Starting" }
        local failed = {}
        for i, one in ipairs(list) do
            local name = ("%d of %d: %s"):format(i, #list, one.title)
            glint.activity { text = name, progress = (i - 1) / #list }
            local done, problem = winget("upgrade", one.id, function(text, part)
                -- The download is the longer half of an update, more or less.
                glint.activity { text = name .. "\n" .. text, progress = (i - 1 + (part and part * 0.7 or text:find("^Inst") and 0.7 or 0)) / #list }
            end)
            if not done then failed[#failed + 1] = one.title .. "\t" .. problem end
        end
        local text = #failed == 0 and #list .. " updated" or ("%d updated, %d not"):format(#list - #failed, #failed)
        glint.activity { text = text, failed = #failed > 0, details = #failed > 0 and table.concat(failed, "\n") or nil }
        glint.notify("Update programs", text)
    end
end

-- The row of a program: what is installed of it, if anything, decides what Enter does.
local function rowOf(title, id, version, have)
    local newer = have and have.newer
    local actions = {}
    if newer and replaced[id] then
        actions[1] = { title = "Reinstall", symbol = "arrow.clockwise", action = reinstall(id, title),
            confirm = "Uninstalls " .. have.version .. ", then installs " .. newer }
    elseif newer then
        actions[1] = { title = "Update", symbol = "arrow.clockwise", action = change(id, title, "upgrade") }
    elseif not have then
        actions[1] = { title = "Install", symbol = "square.and.arrow.down", action = change(id, title, "install") }
    end
    actions[#actions + 1] = { title = "Show on winget.run", symbol = "globe", shortcut = "ctrl+o",
        action = function() glint.open("https://winget.run/pkg/" .. id:gsub("%.", "/", 1)) end }
    if have then
        actions[#actions + 1] = { title = "Uninstall", symbol = "trash", confirm = "Removes " .. title, action = change(id, title, "uninstall") }
    end
    actions[#actions + 1] = { title = "Copy Name for winget", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
        action = function() glint.copy(id) end }
    return { title = title, subtitle = id, symbol = have and not newer and "checkmark.circle" or "cube", actions = actions,
        accessory = newer and have.version .. " → " .. newer or have and "Installed  " .. have.version or version }
end

local function broken(problem) return { { title = "winget does not start", subtitle = problem, symbol = "exclamationmark.triangle" } } end

local function search(query, show)
    if #query < 2 then return { { title = "Type the name of a program", subtitle = "Tab shows what has an update", symbol = "magnifyingglass" } } end
    glint.wait(0.35)
    local result, problem = glint.execute { program = "winget", arguments = { "search", "--query", query, "--count", "40",
        "--source", "winget", "--disable-interactivity", "--accept-source-agreements" } }
    if not result then return broken(problem) end
    local found = parse(result.output)
    local function rows()
        local rows = {}
        for i, cells in ipairs(found) do rows[i] = rowOf(cells[1], cells[2], cells[3], installed and installed[cells[2]]) end
        if #rows == 0 then rows[1] = { title = "Nothing found", subtitle = query, symbol = "cube" } end
        return rows
    end
    if #found > 0 and not installed then
        show(rows())
        known()
    end
    return rows()
end

-- What is installed, or only what has an update.
local function list(query, show, updates)
    if not installed then show { { title = updates and "Looking for updates" or "Asking winget", symbol = "arrow.clockwise" } } end
    local all, problem = known()
    if not all then return broken(problem) end
    local rows, those = {}, {}
    for _, one in ipairs(all) do
        if (one.newer or not updates) and (one.title .. " " .. one.id):lower():find(query:lower(), 1, true) then
            rows[#rows + 1] = rowOf(one.title, one.id, one.version, one)
            -- winget cannot tell whether these are old, and would install them again each time.
            if one.newer and one.version ~= "Unknown" and not replaced[one.id] then those[#those + 1] = one end
        end
    end
    if updates and #those > 1 then
        table.insert(rows, 1, { title = ("Update All %d"):format(#those), subtitle = "One after the other, also while Glint is closed", symbol = "arrow.clockwise",
            actionTitle = "Update All", confirm = "Programs that are open can be closed by their update", action = updateAll(those) })
    end
    if #rows == 0 then
        rows[1] = { title = query ~= "" and "Nothing found" or updates and "All is up to date" or "Nothing is installed", symbol = "checkmark" }
    end
    return rows
end

-- A list with Search, Updates and Installed beside the field, which begins with one of them each time the panel opens.
local function command(usual)
    local choices = glint.choices({ "Search", "Updates", "Installed" }, usual)
    return function(query)
        local now = choices.chosen
        local function with(rows)
            rows.choices = choices
            return rows
        end
        local function show(rows) glint.show(with(rows)) end
        return with(now == 1 and search(query, show) or list(query, show, now == 2))
    end
end

glint.command("wg", { title = "Install a Program", subtitle = "With winget", symbol = "square.and.arrow.down",
    words = "winget package download" }, command(1))
glint.command("wgu", { title = "Update Programs", subtitle = "With winget", symbol = "arrow.clockwise",
    words = "winget upgrade updates newer version" }, command(2))
