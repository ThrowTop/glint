-- Show this PC's addresses. The public one comes from [ipify](https://www.ipify.org).
--
-- "ip" shows the addresses of this PC. The one on the internet comes from api.ipify.org, asked only then.

glint.command("ip", { title = "Network Addresses", subtitle = "Of this PC", symbol = "network", words = "ip lan" },
    function()
        local rows = {}
        local function row(address, subtitle, symbol)
            rows[#rows + 1] = { title = address, subtitle = subtitle, symbol = symbol, actionTitle = "Copy",
                action = function() glint.copy(address) end }
        end
        -- In UTF-8, for the names of the adapters.
        local result = glint.execute { program = "cmd", arguments = { "/d", "/c", "chcp 65001 >nul & ipconfig" } }
        local adapter
        for line in (result and result.output or ""):gmatch("[^\r\n]+") do
            if line:match("^%S.*:$") then adapter = line:sub(1, -2) end
            local address = line:match("IPv4.*:%s*(%d+%.%d+%.%d+%.%d+)")
            if address then row(address, adapter, "network") end
        end
        glint.show(rows)
        local answer = glint.fetch("https://api.ipify.org")
        if answer and answer.ok then row(answer.body, "On the internet", "globe") end
        return rows
    end)
