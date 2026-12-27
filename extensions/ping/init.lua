-- Ping a host or look up its addresses: "ping host", "dns host".
--
-- "ping host" measures how long a computer takes to answer; without a host it asks 1.1.1.1. "dns host" shows its addresses.

glint.command("ping", { title = "Ping", subtitle = "Is it there, and how fast", symbol = "waveform", words = "latency internet network" },
    function(query)
        local host = query:match("^%s*([%w.:-]*)")
        if host == "" or host:sub(1, 1) == "-" then host = "1.1.1.1" end
        glint.wait(0.4)
        local rows, times, lost = {}, {}, 0
        for i = 1, 6 do
            local result = glint.execute { program = "ping", arguments = { "-n", "1", "-w", "1500", host } }
            -- The same in every language of Windows: "=12ms" or "<1ms", then TTL.
            local time = result and result.output:match("[=<](%d+)%s*ms[^\r\n]*TTL")
            if time then times[#times + 1] = tonumber(time) else lost = lost + 1 end
            local sum, most = 0, 1
            for _, each in ipairs(times) do sum, most = sum + each, math.max(most, each) end
            rows = { { title = #times > 0 and ("%.0f ms"):format(sum / #times) or "No answer", subtitle = host .. (lost > 0 and ", " .. lost .. " of " .. i .. " lost" or ""), symbol = "network",
                accessory = i < 6 and i .. " of 6" or nil } }
            for n, each in ipairs(times) do rows[n + 1] = { title = each .. " ms", symbol = "waveform", progress = each / most } end
            glint.show(rows)
            if lost == 2 and #times == 0 then break end
        end
        return rows
    end)

glint.command("dns", { title = "Look Up Addresses", subtitle = "Of a name in the internet", symbol = "network", words = "domain resolve ip" },
    function(query)
        local host = query:match("^%s*([%w.-]+)")
        if not host then return { { title = "Type a name", subtitle = "dns example.com", symbol = "network" } } end
        glint.wait(0.4)
        local rows = {}
        for _, kind in ipairs { "A", "AAAA", "CNAME", "MX", "TXT", "NS" } do
            local answer, problem = glint.fetch("https://cloudflare-dns.com/dns-query?name=" .. host .. "&type=" .. kind, { headers = { Accept = "application/dns-json" } })
            local found = answer and answer.ok and glint.decode(answer.body)
            if not answer then return { { title = "No answer", subtitle = problem, symbol = "exclamationmark.triangle" } } end
            for _, each in ipairs(found and found.Answer or {}) do
                rows[#rows + 1] = { title = each.data, subtitle = kind .. "   for " .. each.TTL .. " s", symbol = "network", actionTitle = "Copy", action = function() glint.copy(each.data) end }
            end
            glint.show(rows)
        end
        if #rows == 0 then rows[1] = { title = "There is no " .. host, symbol = "network" } end
        return rows
    end)
