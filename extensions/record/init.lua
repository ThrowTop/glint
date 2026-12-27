-- Record the screen: "rec", "rec 30". Uses [ffmpeg](https://ffmpeg.org).
--
-- "rec" records the main monitor with ffmpeg, "rec 30" for 30 seconds. "Stop Recording" or stopping the activity ends it.

local folder = glint.option("folder", { title = "Folder", kind = "folder", default = glint.userFolder("videos") .. "\\Recordings" })
local rate = glint.option("rate", { title = "Pictures a second", choices = { 30, 60, 120 }, default = 60 })
local sound = glint.option("sound", { title = "Microphone", about = "By the name ffmpeg has for it; without one there is no sound" })
local encoder = glint.option("encoder", { title = "Made by", choices = { { "h264_nvenc", "Nvidia" }, { "h264_amf", "AMD" },
    { "h264_qsv", "Intel" }, { "libx264", "The processor" } }, default = "h264_nvenc" })

local function record(seconds)
    return function()
        glint.makeFolder(folder)
        local file = folder .. "\\" .. os.date("%Y-%m-%d %H.%M.%S") .. ".mkv"
        glint.activity { title = "Recording", text = "Starting" }
        glint.wait(0.4) -- the panel is gone by then
        local arguments = { "-hide_banner", "-nostdin", "-v", "error", "-progress", "pipe:1", "-f", "lavfi", "-i",
            "ddagrab=framerate=" .. rate }
        if sound then
            for _, each in ipairs { "-f", "dshow", "-i", "audio=" .. sound } do arguments[#arguments + 1] = each end
        end
        if seconds then
            arguments[#arguments + 1] = "-t"
            arguments[#arguments + 1] = tostring(seconds)
        end
        for _, each in ipairs { "-c:v", encoder, "-cq", "23", "-c:a", "aac", file } do
            arguments[#arguments + 1] = each
        end
        local result, problem = glint.execute { program = "ffmpeg", arguments = arguments, line = function(line)
            local time = line:match("^out_time=(%d+:%d+:%d+)")
            if time then glint.activity { text = time .. (seconds and " of " .. seconds .. " s" or "") } end
        end }
        if result and result.code == 0 then
            glint.activity { title = "Recording", text = file, file = file }
        else
            glint.activity { failed = true, text = problem or result.errors:match("([^\r\n]+)") or "ffmpeg ended" }
        end
    end
end

glint.command("rec", { title = "Record Screen", subtitle = "The main monitor, with ffmpeg", symbol = "video", words = "capture video" },
    function(query)
        local seconds = tonumber(query)
        return {
            { title = seconds and "Record " .. seconds .. " Seconds" or "Record", symbol = "video",
                subtitle = "Into " .. folder .. (seconds and "" or "; stop it on the empty panel"), actionTitle = "Record", action = record(seconds) },
            { title = "Open the Recordings", symbol = "folder", action = function() glint.open(folder) end },
        }
    end)
