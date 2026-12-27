-- "ssh name" lists the hosts of ~/.ssh/config. Enter opens a terminal there; another name is taken as it is.

local function connect(host)
    return function() launcher.run("wt", 'ssh "' .. host:gsub('"', "") .. '"') end
end

launcher.command("ssh", { title = "SSH", subtitle = "Open a terminal on another machine", symbol = "server.rack" },
    function(query)
        local rows = {}
        local file = io.open(launcher.userFolder("home") .. "\\.ssh\\config")
        local host
        for line in (file and file:read("*a") or ""):gmatch("[^\r\n]+") do
            local name, value = line:match("^%s*(%a+)%s+(.-)%s*$")
            name = name and name:lower()
            if name == "host" then
                host = not value:find("[*?!]") and value:match("%S+")
                if host and host:lower():find(query:lower(), 1, true) then
                    rows[#rows + 1] = { title = host, symbol = "server.rack", actionTitle = "Connect",
                        action = connect(host) }
                else
                    host = nil
                end
            elseif host and name == "hostname" then
                rows[#rows].subtitle = value
            end
        end
        if file then file:close() end
        if #rows == 0 and query ~= "" then
            rows[1] = { title = query, subtitle = "Connect", symbol = "server.rack", action = connect(query) }
        end
        return rows
    end)
