-- "kill chrome" lists the running programs of that name, the largest first. Enter ends one.

local function size(bytes)
    if bytes >= 2 ^ 30 then
        return ("%.1f GB"):format(bytes / 2 ^ 30)
    end
    return ("%.0f MB"):format(bytes / 2 ^ 20)
end

launcher.command("kill", function(query)
    query = query:lower()
    local found, count = {}, {}
    for _, process in ipairs(launcher.processes()) do
        -- What Windows does not tell the memory of, it does not let us end either.
        if process.memory > 0 and process.name:lower():find(query, 1, true) then
            found[#found + 1] = process
            count[process.name] = (count[process.name] or 0) + 1
        end
    end
    table.sort(found, function(a, b) return a.memory > b.memory end)

    local rows = {}
    for i = 1, math.min(#found, 20) do
        local process = found[i]
        local row = {
            title = process.name,
            subtitle = size(process.memory) .. ", process " .. process.id,
            actions = {
                { title = "End", action = function() launcher.endProcess(process.id, process.name) end },
            },
        }
        if count[process.name] > 1 then
            row.actions[2] = {
                title = ("End all %d"):format(count[process.name]),
                action = function()
                    for _, other in ipairs(launcher.processes()) do
                        if other.name == process.name then
                            launcher.endProcess(other.id, other.name)
                        end
                    end
                end,
            }
        end
        rows[i] = row
    end
    return rows
end)
