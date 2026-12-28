-- Convert, join and cut videos, sounds and pictures, from the actions of a file. Uses [ffmpeg](https://ffmpeg.org).
--
-- Converts videos, sounds and pictures with ffmpeg: "Convert" among the actions of a file, on the right arrow. The new
-- file is written beside the old one. Several marked files are converted one after the other, or joined; "Cut Out a Part"
-- takes times such as "1:05 1:30".

local limit = glint.option("size", { title = "Size for a chat", about = "Megabytes that a file may have there", default = 10, min = 5, max = 100, step = 5 })

local kinds = {}
for kind, endings in pairs {
    video = "mp4 mkv mov avi webm wmv flv m4v ts mpg mpeg",
    sound = "mp3 wav flac m4a aac ogg opus wma",
    picture = "png jpg jpeg webp bmp tif tiff heic avif ico tga",
    gif = "gif",
} do
    for ending in endings:gmatch("%S+") do kinds[ending] = kind end
end

local h264 = { "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k",
    "-movflags", "+faststart" }

-- As good as fits into the size.
local function fitting(seconds)
    local total = limit * 8 * 1000 * 0.93 / math.max(seconds, 1) -- kilobits a second
    local sound = math.min(128, total * 0.15)
    local picture = math.max(total - sound, 40)
    local height = picture > 3500 and 1080 or picture > 1200 and 720 or picture > 500 and 480 or 360
    return { "-c:v", "libx264", "-preset", "slow", "-b:v", math.floor(picture) .. "k",
        "-maxrate", math.floor(picture * 1.2) .. "k", "-bufsize", math.floor(picture * 2) .. "k",
        "-vf", "scale=-2:'min(" .. height .. ",ih)'", "-pix_fmt", "yuv420p", "-c:a", "aac",
        "-b:a", math.max(24, math.floor(sound)) .. "k", "-movflags", "+faststart" }
end

local gif = { "-vf", "fps=15,scale='min(640,iw)':-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse", "-loop",
    "0" }
local sounds = {
    { "MP3", "mp3", { "-vn", "-c:a", "libmp3lame", "-q:a", "0" } },
    { "WAV", "wav", { "-vn" } },
    { "FLAC", "flac", { "-vn" } },
}
local videos = {
    { "MP4", "mp4", h264, "Plays everywhere" },
    { "MP4 below " .. limit .. " MB", "mp4", fitting, "For a chat such as Discord", " small" },
    { "MP4 without Sound", "mp4", { "-an", "-c:v", "libx264", "-crf", "20", "-pix_fmt", "yuv420p" }, nil, " silent" },
    { "GIF", "gif", gif, "640 wide, 15 pictures a second" },
    { "WebM", "webm", { "-c:v", "libsvtav1", "-crf", "32", "-c:a", "libopus" }, "AV1, small" },
    { "First Picture", "png", { "-frames:v", "1" } },
}
local choices = {
    video = videos,
    gif = { videos[1], videos[2], videos[5], videos[6] },
    sound = sounds,
    picture = {
        { "PNG", "png", {} },
        { "JPEG", "jpg", { "-q:v", "2" } },
        { "WebP", "webp", { "-quality", "85" }, "Small" },
        { "Half the Size", "png", { "-vf", "scale=iw/2:-1:flags=lanczos" }, nil, " half" },
        { "Icon", "ico", { "-vf", "scale=256:256:force_original_aspect_ratio=decrease,format=rgba,pad=256:256:-1:-1:0x00000000" },
            "256 pixels" },
    },
}

local function lengthOf(path)
    local result = glint.execute { program = "ffprobe", arguments = { "-v", "error", "-show_entries", "format=duration",
        "-of", "csv=p=0", path } }
    return result and tonumber(result.output:match("[%d.]+")) or 0
end

-- The part is where it begins and ends, in seconds.
local function convert(path, choice, part)
    return function()
        local ending, options, mark = choice[2], choice[3], choice[5] or ""
        local stem = path:gsub("%.[^.\\]+$", "")
        local name = path:match("[^\\]+$")
        local to, number = stem .. mark .. "." .. ending, 2
        while glint.info(to) do
            to, number = ("%s%s %d.%s"):format(stem, mark, number, ending), number + 1
        end
        glint.activity { title = name .. " to " .. choice[1], text = "Starting" }
        local length = part and part[2] - part[1] or lengthOf(path)
        if type(options) == "function" then options = options(length) end
        local arguments = { "-hide_banner", "-nostdin", "-v", "error", "-progress", "pipe:1" }
        for _, option in ipairs(part and { "-ss", part[1], "-to", part[2] } or {}) do arguments[#arguments + 1] = option end
        arguments[#arguments + 1], arguments[#arguments + 2] = "-i", path
        for _, option in ipairs(options) do arguments[#arguments + 1] = option end
        arguments[#arguments + 1] = to
        local result, problem = glint.execute { program = "ffmpeg", arguments = arguments, line = function(line)
            local at = tonumber(line:match("^out_time_us=(%d+)"))
            if at and length > 0 then
                local part = math.min(1, at / 1e6 / length)
                glint.activity { text = math.floor(part * 100) .. " %", progress = part }
            end
        end }
        local made = result and result.code == 0 and glint.info(to)
        if made then
            glint.activity { title = to:match("[^\\]+$"), text = ("%.1f MB"):format(made.size / 1e6), file = to }
        else
            glint.activity { failed = true,
                text = problem or result.errors:match("([^\r\n]+)%s*$") or "ffmpeg could not do it" }
        end
    end
end

local function kindOf(path)
    local ending = path:match("%.(%w+)$")
    return ending and kinds[ending:lower()]
end

local function missing() return glint.missing("ffmpeg", "FFmpeg", "Gyan.FFmpeg") end

-- What a kind can become; make gives the action for a choice.
local function targets(kind, make)
    return function(query)
        local install = missing()
        if install then return install end
        local rows = {}
        local function add(list, title, symbol)
            for _, choice in ipairs(list) do
                local text = title .. choice[1]
                if text:lower():find(query:lower(), 1, true) then
                    rows[#rows + 1] = { title = text, subtitle = choice[4], symbol = symbol, actionTitle = "Convert", action = make(choice) }
                end
            end
        end
        add(choices[kind], "To ", kind == "sound" and "music.note" or kind == "picture" and "photo" or "film")
        if kind == "video" then add(sounds, "Only the Sound to ", "music.note") end
        return rows
    end
end

local function seconds(text)
    local total = 0
    for part in text:gmatch("[^:]+") do total = total * 60 + (tonumber(part) or 0) end
    return total
end

local function cut(path, kind)
    return function(query)
        local install = missing()
        if install then return install end
        local length = lengthOf(path)
        local from, to = query:match("^%s*([%d:.]+)%s*[%s-]%s*([%d:.]+)%s*$")
        from, to = from and seconds(from) or query:match("^%s*[%d:.]+%s*$") and seconds(query), to and seconds(to) or length
        if not from then
            return { { title = "Type where it begins and ends", subtitle = ("1:05 1:30, of %d:%02d"):format(length / 60, length % 60), symbol = "timer" } }
        end
        to = math.min(to, length)
        if to <= from then return { { title = "It ends before it begins", symbol = "exclamationmark.triangle" } } end
        local rows = {}
        local about = ("%.1f seconds"):format(to - from)
        for _, choice in ipairs(kind == "sound" and sounds or { videos[1], videos[2], videos[4], sounds[1] }) do
            local own = { choice[1], choice[2], choice[3], choice[4], " cut" }
            rows[#rows + 1] = { title = "Cut to " .. choice[1], subtitle = about, symbol = "timer", actionTitle = "Cut", action = convert(path, own, { from, to }) }
        end
        return rows
    end
end

glint.fileActions(function(path, folder)
    local kind = not folder and kindOf(path)
    if not kind then return end
    local rows = { { title = "Convert", symbol = "arrow.triangle.2.circlepath", page = targets(kind, function(choice) return convert(path, choice) end) } }
    if kind == "video" or kind == "sound" then
        rows[2] = { title = "Cut Out a Part", symbol = "timer", page = cut(path, kind) }
    end
    return rows
end)

local function join(paths, kind)
    return function()
        local stem = paths[1]:gsub("%.[^.\\]+$", "")
        local ending = kind == "sound" and "mp3" or "mp4"
        local to, number = stem .. " joined." .. ending, 2
        while glint.info(to) do to, number = stem .. " joined " .. number .. "." .. ending, number + 1 end
        glint.activity { title = "Join " .. #paths .. " files", text = "Working" }
        -- Each is brought to the size of 1080p first, so they need not be alike.
        local arguments, filter, inputs = { "-hide_banner", "-nostdin", "-v", "error" }, {}, {}
        for i, path in ipairs(paths) do
            arguments[#arguments + 1], arguments[#arguments + 2] = "-i", path
            if kind == "video" then
                filter[#filter + 1] = ("[%d:v]scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:-1:-1,setsar=1,fps=60[v%d];"):format(i - 1, i)
                inputs[#inputs + 1] = ("[v%d]"):format(i)
            end
            inputs[#inputs + 1] = ("[%d:a]"):format(i - 1)
        end
        filter = table.concat(filter) .. table.concat(inputs) .. ("concat=n=%d:v=%d:a=1%s[a]"):format(#paths, kind == "video" and 1 or 0, kind == "video" and "[v]" or "")
        for _, option in ipairs { "-filter_complex", filter, "-map", "[a]" } do arguments[#arguments + 1] = option end
        for _, option in ipairs(kind == "video" and { "-map", "[v]", unpack(h264) } or { "-q:a", "0" }) do arguments[#arguments + 1] = option end
        arguments[#arguments + 1] = to
        local result, problem = glint.execute { program = "ffmpeg", arguments = arguments }
        local made = result and result.code == 0 and glint.info(to)
        glint.activity { title = made and to:match("[^\\]+$") or nil, text = made and ("%.1f MB"):format(made.size / 1e6) or problem or result.errors:match("([^\r\n]+)%s*$"),
            file = made and to or nil, failed = not made }
    end
end

glint.filesActions(function(paths)
    local kind = kindOf(paths[1])
    for _, path in ipairs(paths) do
        if kindOf(path) ~= kind then return end
    end
    if not kind then return end
    local rows = { { title = "Convert All", symbol = "arrow.triangle.2.circlepath", page = targets(kind, function(choice)
        return function()
            for _, path in ipairs(paths) do convert(path, choice)() end
        end
    end) } }
    if kind == "video" or kind == "sound" then rows[2] = { title = "Join", subtitle = "In the order they were marked", symbol = "plus", action = join(paths, kind) } end
    return rows
end)
