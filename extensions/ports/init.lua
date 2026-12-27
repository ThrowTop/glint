-- "port 3000" shows which program listens on a port, "port" all of them. Ctrl+Delete ends the program.

launcher.command("port", { title = "Ports", subtitle = "Which program listens where", symbol = "network",
    words = "tcp listen localhost server netstat" }, function(query)
    local result = launcher.execute { program = "netstat", arguments = { "-ano", "-p", "tcp" } }
    if not result then return end
    local programs = {}
    for _, process in ipairs(launcher.processes()) do programs[process.id] = process end
    local rows, seen = {}, {}
    -- Of a listening port the other side is 0.0.0.0:0, in every language of Windows.
    for address, port, id in result.output:gmatch("TCP%s+(%S+):(%d+)%s+0%.0%.0%.0:0%s+%S+%s+(%d+)") do
        local process = programs[tonumber(id)] or { name = "Process " .. id, path = "" }
        local key = port .. " " .. id
        if not seen[key] and (port:find(query, 1, true) == 1 or process.name:lower():find(query:lower(), 1, true)) then
            seen[key] = true
            rows[#rows + 1] = { title = port .. "  " .. process.name, port = tonumber(port),
                subtitle = (address == "0.0.0.0" and "Open to the network" or address) .. "  " .. process.path,
                iconOf = process.path ~= "" and process.path or nil, symbol = "network", actions = {
                    { title = "Open in the Browser", symbol = "globe",
                        action = function() launcher.open("http://localhost:" .. port) end },
                    process.id and { title = "End " .. process.name, symbol = "xmark.octagon", shortcut = "ctrl+delete",
                        keepOpen = true, action = function() launcher.endProcess(process.id, process.name) end } or nil,
                } }
        end
    end
    table.sort(rows, function(a, b) return a.port < b.port end)
    if #rows == 0 then rows[1] = { title = "Nothing listens there", subtitle = query, symbol = "network" } end
    return rows
end)
