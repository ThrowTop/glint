-- End a running program: "kill chrome". Tab sorts by memory, processor or graphics card.
--
-- "kill chrome" lists the running programs of that name, those that use the most first. Enter ends one.

local about = {
    title = "End Program",
    subtitle = "Lists what is running; Tab sorts by memory, processor or graphics card",
    symbol = "xmark.octagon",
    words = "ram cpu gpu task manager process",
}

local orders = {
    { field = "memory", title = "Memory", short = "RAM" },
    { field = "processor", title = "Processor", short = "CPU" },
    { field = "graphics", title = "Graphics Card", short = "GPU" },
}
local order = 1
-- How busy each process was, and when that was measured. Both only while the panel is open.
local use, measured

glint.on("close", function() order, use, measured = 1, nil, nil end)

local function shown(process, field)
    if field == "memory" then return glint.size(process.memory) end
    local share = use and (use[process.id] and use[process.id][field] or 0)
    return share and ("%.1f %%"):format(share * 100) or "…"
end

local function amount(process)
    local field = orders[order].field
    if field == "memory" then return process.memory end
    return use and use[process.id] and use[process.id][field] or 0
end

-- By memory when two are the same, as most do nothing.
local function sort(found)
    table.sort(found, function(a, b)
        local first, second = amount(a), amount(b)
        if first ~= second then return first > second end
        if a.memory ~= b.memory then return a.memory > b.memory end
        return a.id < b.id
    end)
end

local function rowsOf(found, count)
    local rows, by, after = {}, orders[order], order % #orders + 1
    for i = 1, math.min(#found, 100) do
        local process = found[i]
        local says = { "Process " .. process.id }
        for _, other in ipairs(orders) do
            if other ~= by then says[#says + 1] = other.short .. " " .. shown(process, other.field) end
        end
        local row = {
            title = process.name,
            subtitle = table.concat(says, "   "),
            accessory = by.short .. " " .. shown(process, by.field),
            file = process.path ~= "" and process.path or nil,
            symbol = "app",
            preview = false,
            actions = {
                { title = "End", symbol = "xmark", keepOpen = true, action = function() glint.endProcess(process.id, process.name) end },
            },
        }
        if count[process.name] > 1 then
            row.actions[2] = {
                title = ("End all %d"):format(count[process.name]),
                symbol = "xmark.circle",
                action = function()
                    for _, other in ipairs(glint.processes()) do
                        if other.name == process.name then
                            glint.endProcess(other.id, other.name)
                        end
                    end
                end,
            }
        end
        row.actions[#row.actions + 1] = { title = "Sort by " .. orders[after].title, symbol = "arrow.up.arrow.down",
            shortcut = "tab", keepOpen = true, action = function() order = after end }
        rows[i] = row
    end
    return rows
end

glint.command("kill", about, function(query)
    query = query:lower()
    local found, count = {}, {}
    for _, process in ipairs(glint.processes()) do
        -- What Windows does not tell the memory of, it does not let us end either.
        if process.memory and process.name:lower():find(query, 1, true) then
            found[#found + 1] = process
            count[process.name] = (count[process.name] or 0) + 1
        end
    end
    if #found == 0 then return {} end
    sort(found)
    -- Measured again only after a while, so that rows do not move under the finger at every letter.
    if measured and os.time() - measured < 10 then return rowsOf(found, count) end
    -- By memory the rows stay where they are when the rest is known. Otherwise they wait for it.
    if order == 1 then glint.show(rowsOf(found, count)) end
    use = glint.processUse(0.5)
    measured = os.time()
    if order ~= 1 then sort(found) end
    return rowsOf(found, count)
end)
