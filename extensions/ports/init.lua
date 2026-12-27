-- Show which program uses a port: "port 3000".
--
-- "port 3000" shows which program listens on a port, "port" all of them. Ctrl+Delete ends the program.

glint.command("port", { title = "Ports", subtitle = "Which program listens where", symbol = "network",
    words = "tcp listen localhost server netstat" }, function(query)
    local result = glint.execute { program = "netstat", arguments = { "-ano" } }
    if not result then return end
    local programs = {}
    for _, process in ipairs(glint.processes()) do programs[process.id] = process end
    local rows, seen = {}, {}
    -- Of a listening port the other side is 0.0.0.0:0 or [::]:0, in every language of Windows. The state can be two words.
    for line in result.output:gmatch("[^\r\n]+") do
        local address, port, other, id = line:match("^%s*TCP%s+(%S+):(%d+)%s+(%S+)%s.-(%d+)%s*$")
        if other ~= "0.0.0.0:0" and other ~= "[::]:0" then port, id = nil, nil end
        local process = programs[tonumber(id or "")] or { name = "Process " .. (id or ""), path = "" }
        local key = (port or "") .. " " .. (id or "")
        if port and not seen[key] and (port:find(query, 1, true) == 1 or process.name:lower():find(query:lower(), 1, true)) then
            seen[key] = true
            rows[#rows + 1] = { title = port .. "  " .. process.name, port = tonumber(port),
                subtitle = ((address == "0.0.0.0" or address == "[::]") and "Open to the network" or address) .. "  " .. process.path,
                iconOf = process.path ~= "" and process.path or nil, symbol = "network", actions = {
                    { title = "Open in the Browser", symbol = "globe",
                        action = function() glint.open("http://localhost:" .. port) end },
                    process.id and { title = "End " .. process.name, symbol = "xmark.octagon", shortcut = "ctrl+delete",
                        keepOpen = true, action = function() glint.endProcess(process.id, process.name) end } or nil,
                } }
        end
    end
    table.sort(rows, function(a, b) return a.port < b.port end)
    if #rows == 0 then rows[1] = { title = "Nothing listens there", subtitle = query, symbol = "network" } end
    return rows
end)
