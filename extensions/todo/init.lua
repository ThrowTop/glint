-- Keep a to-do list: "todo milk".
--
-- "todo milk" writes something down to do; "todo" lists what is left. Enter ticks one off.

local function all() return glint.load() or {} end

local function rowsOf(query)
    local rows = {}
    for i, each in ipairs(all()) do
        if each.text:lower():find(query:lower(), 1, true) then
            rows[#rows + 1] = { title = each.text, symbol = each.done and "checkmark.circle" or "stop.circle",
                accessory = os.date("%d %b", each.time), actions = {
                    { title = each.done and "Not Done Yet" or "Done", symbol = "checkmark", keepOpen = true, action = function()
                        local now = all()
                        if now[i] and now[i].time == each.time then now[i].done = not each.done or nil end
                        glint.save(now)
                    end },
                    { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true, action = function()
                        local now = all()
                        if now[i] and now[i].time == each.time then table.remove(now, i) end
                        glint.save(now)
                    end },
                } }
        end
    end
    return rows
end

glint.command("todo", { title = "To Do", subtitle = "Write down and tick off", symbol = "list.bullet", words = "tasks list reminders" },
    function(query)
        local rows = rowsOf(query)
        table.sort(rows, function(a, b) return a.symbol > b.symbol end) -- what is left first
        if query ~= "" then
            table.insert(rows, 1, { title = "Add \"" .. query .. "\"", symbol = "plus", actionTitle = "Add", action = function()
                local now = all()
                table.insert(now, 1, { text = query, time = os.time() })
                glint.save(now)
            end })
        elseif #rows == 0 then
            rows[1] = { title = "Nothing to do", subtitle = "todo milk", symbol = "checkmark" }
        end
        return rows
    end)

if glint.option("home", { title = "On the empty panel", default = false }) then
    glint.home(function()
        local left = {}
        for _, row in ipairs(rowsOf("")) do
            if row.symbol == "stop.circle" and #left < 4 then left[#left + 1] = row end
        end
        return left
    end)
end
