-- End a running program: "kill chrome". Tab sorts by memory, processor or graphics card.
--
-- "kill chrome" lists the running programs of that name, those that use the most first. Processes of the same program are one row
-- with what they use together, and Enter ends them all; Ctrl+Enter shows each of them.

local about = {
    title = "End Program",
    subtitle = "What is running, by memory, processor or graphics card",
    symbol = "xmark.octagon",
    words = "ram cpu gpu task manager process",
}

local orders = {
    { field = "memory", short = "RAM" },
    { field = "processor", short = "CPU" },
    { field = "graphics", short = "GPU" },
}
local order = 1
-- How busy each process was, and when that was measured. Both only while the panel is open.
local use, measured

glint.on("close", function() order, use, measured = 1, nil, nil end)

local choices = {}
for i, each in ipairs(orders) do choices[i] = { title = each.short, action = function() order = i end } end

local function shown(one, field)
    if field == "memory" then return glint.size(one.memory) end
    return use and ("%.1f %%"):format(one[field] * 100) or "…"
end

-- By memory when two are the same, as most do nothing.
local function sort(list)
    local field = orders[order].field
    table.sort(list, function(a, b)
        if a[field] ~= b[field] then return a[field] > b[field] end
        if a.memory ~= b.memory then return a.memory > b.memory end
        return a.id < b.id
    end)
end

local function finish(processes)
    for _, process in ipairs(processes) do glint.endProcess(process.id, process.name) end
    glint.wait(0.1) -- Windows lists them for a moment longer
end

local function rowOf(one, title, first)
    local says, by = { first }, orders[order]
    for _, other in ipairs(orders) do
        if other ~= by then says[#says + 1] = other.short .. " " .. shown(one, other.field) end
    end
    return {
        title = title,
        subtitle = table.concat(says, "   "),
        accessory = by.short .. " " .. shown(one, by.field),
        file = one.path ~= "" and one.path or nil,
        symbol = "app",
        preview = false,
    }
end

-- The processes that wanted(process) is true for, with what they use.
local function running(wanted)
    local found = {}
    for _, process in ipairs(glint.processes()) do
        -- What Windows does not tell the memory of, it does not let us end either.
        if process.memory and wanted(process) then
            local busy = use and use[process.id]
            process.processor, process.graphics = busy and busy.processor or 0, busy and busy.graphics or 0
            found[#found + 1] = process
        end
    end
    return found
end

-- Calls make() for the rows, and once more when what they use is measured.
local function answer(make)
    local function rows()
        local rows = make()
        if #rows == 0 then rows[1] = { title = "Nothing runs with this name", symbol = "questionmark.circle" } end
        rows.choices = choices
        choices.chosen = order
        return rows
    end
    -- Measured again only after a while, so that rows do not move under the finger at every letter.
    if measured and os.time() - measured < 10 then return rows() end
    -- By memory the rows stay where they are when the rest is known. Otherwise they wait for it.
    if order == 1 then glint.show(rows()) end
    use = glint.processUse(0.5)
    measured = os.time()
    return rows()
end

local function each(name, path)
    return function(query)
        return answer(function()
            local rows = {}
            local found = running(function(process)
                return process.name == name and process.path == path and tostring(process.id):find(query, 1, true) ~= nil
            end)
            sort(found)
            for i = 1, math.min(#found, 100) do
                local process = found[i]
                rows[i] = rowOf(process, "Process " .. process.id, process.name)
                rows[i].actions = { { title = "End", symbol = "xmark", keepOpen = true, action = function() finish { process } end } }
            end
            return rows
        end)
    end
end

glint.command("kill", about, function(query)
    query = query:lower()
    return answer(function()
        local programs, by = {}, {}
        for _, process in ipairs(running(function(process) return process.name:lower():find(query, 1, true) ~= nil end)) do
            local key = process.name .. "\n" .. process.path
            local program = by[key]
            if not program then
                program = { name = process.name, path = process.path, id = process.id, memory = 0, processor = 0, graphics = 0 }
                by[key], programs[#programs + 1] = program, program
            end
            program[#program + 1] = process
            program.memory = program.memory + process.memory
            program.processor = math.min(program.processor + process.processor, 1)
            program.graphics = math.min(program.graphics + process.graphics, 1)
        end
        sort(programs)
        local rows = {}
        for i = 1, math.min(#programs, 100) do
            local program = programs[i]
            local many = #program > 1
            local row = rowOf(program, program.name, many and #program .. " processes" or "Process " .. program.id)
            row.actions = { { title = many and ("End all %d"):format(#program) or "End", symbol = "xmark", keepOpen = true,
                action = function()
                    -- Those of now: some have started or ended since.
                    finish(running(function(process) return process.name == program.name and process.path == program.path end))
                end } }
            if many then
                row.actions[2] = { title = "Show Each Process", symbol = "list.bullet", shortcut = "ctrl+enter", page = each(program.name, program.path) }
            end
            rows[i] = row
        end
        return rows
    end)
end)
