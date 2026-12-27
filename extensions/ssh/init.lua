-- Open a terminal on an SSH host.
--
-- "ssh name" lists the hosts of ~/.ssh/config. Enter opens a terminal there; another name is taken as it is.

local shell = glint.option("shell", { title = "Shell there", about = "Such as pwsh; empty for the one the machine gives", default = "" })

local function connect(host)
    return function() glint.run("ssh", shell == "" and { "--", host } or { "-t", "--", host, shell }) end
end

glint.command("ssh", { title = "SSH", subtitle = "Open a terminal on another machine", symbol = "server.rack" },
    function(query)
        local rows = {}
        local config = glint.readFile(glint.userFolder("home") .. "\\.ssh\\config")
        local host
        for line in (config or ""):gmatch("[^\r\n]+") do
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
        if #rows == 0 and query ~= "" then
            rows[1] = { title = query, subtitle = "Connect", symbol = "server.rack", action = connect(query) }
        end
        return rows
    end)
