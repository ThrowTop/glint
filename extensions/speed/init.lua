-- "Internet Speed" measures the connection against Cloudflare, about 10 s and up to 200 MB. Nothing is sent before Enter.

local address = "https://speed.cloudflare.com/"

local function megabits(result, name)
    local speed = result and result.code == 0 and tonumber(result.output:match(name .. "=([%d.]+)"))
    return speed and speed * 8 / 1e6
end

launcher.item { title = "Internet Speed", subtitle = "Measured against Cloudflare", symbol = "waveform", words = "test bandwidth download upload mbit",
    action = function()
        launcher.activity { title = "Internet speed", text = "Download…", progress = 0.1 }
        local best = 0
        -- Larger ones only when the smaller one was too quick to tell.
        for i, bytes in ipairs { 1e6, 1e7, 5e7, 1.4e8 } do
            local result = launcher.execute { program = "curl", arguments = { "-s", "-o", "NUL", "--max-time", "8", "-w",
                "down=%{speed_download} time=%{time_total}", ("%s__down?bytes=%d"):format(address, bytes) } }
            local down = result and tonumber(result.output:match("down=([%d.]+)"))
            if not down then break end
            best = math.max(best, down * 8 / 1e6)
            launcher.activity { text = ("%.0f Mbit/s down"):format(best), progress = 0.1 + i * 0.15 }
            if (tonumber(result.output:match("time=([%d.]+)")) or 9) > 2 then break end
        end
        if best == 0 then launcher.activity { text = "No answer", failed = true } return end
        local up = megabits(launcher.execute { program = "curl", input = ("0"):rep(2e7), arguments = { "-s", "-o", "NUL", "--max-time", "10",
            "-w", "up=%{speed_upload}", "--data-binary", "@-", address .. "__up" } }, "up")
        local text = ("%.0f Mbit/s down"):format(best) .. (up and (", %.0f up"):format(up) or "")
        launcher.activity { text = text }
        launcher.notify("Internet speed", text)
    end }
