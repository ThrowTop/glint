-- "rec" records the main monitor with ffmpeg, "rec 30" for 30 seconds. "Stop Recording" or stopping the activity ends it.
-- Settings: folder = "D:/Recordings", rate = 60, sound = "name of a microphone as ffmpeg knows it"

local folder = launcher.settings.folder or launcher.userFolder("videos") .. "\\Recordings"

local function record(seconds)
    return function()
        launcher.makeFolder(folder)
        local file = folder .. "\\" .. os.date("%Y-%m-%d %H.%M.%S") .. ".mkv"
        launcher.activity { title = "Recording", text = "Starting" }
        launcher.wait(0.4) -- the panel is gone by then
        local arguments = { "-hide_banner", "-nostdin", "-v", "error", "-progress", "pipe:1", "-f", "lavfi", "-i",
            "ddagrab=framerate=" .. (launcher.settings.rate or 60) }
        if launcher.settings.sound then
            for _, each in ipairs { "-f", "dshow", "-i", "audio=" .. launcher.settings.sound } do arguments[#arguments + 1] = each end
        end
        if seconds then
            arguments[#arguments + 1] = "-t"
            arguments[#arguments + 1] = tostring(seconds)
        end
        for _, each in ipairs { "-c:v", launcher.settings.encoder or "h264_nvenc", "-cq", "23", "-c:a", "aac", file } do
            arguments[#arguments + 1] = each
        end
        local result, problem = launcher.execute { program = "ffmpeg", arguments = arguments, line = function(line)
            local time = line:match("^out_time=(%d+:%d+:%d+)")
            if time then launcher.activity { text = time .. (seconds and " of " .. seconds .. " s" or "") } end
        end }
        if result and result.code == 0 then
            launcher.activity { title = "Recording", text = file, file = file }
        else
            launcher.activity { failed = true, text = problem or result.errors:match("([^\r\n]+)") or "ffmpeg ended" }
        end
    end
end

launcher.command("rec", { title = "Record Screen", subtitle = "The main monitor, with ffmpeg", symbol = "video", words = "capture video" },
    function(query)
        local seconds = tonumber(query)
        return {
            { title = seconds and "Record " .. seconds .. " Seconds" or "Record", symbol = "video",
                subtitle = "Into " .. folder .. (seconds and "" or "; stop it on the empty panel"), actionTitle = "Record", action = record(seconds) },
            { title = "Open the Recordings", symbol = "folder", action = function() launcher.open(folder) end },
        }
    end)
