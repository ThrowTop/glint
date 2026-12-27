-- Converts videos, sounds and pictures with ffmpeg: "Convert" among the actions of a file, on the right arrow. The new
-- file is written beside the old one.
-- Settings: size = 10, the megabytes that a file for a chat may have

local limit = launcher.settings.size or 10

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
    local result = launcher.execute { program = "ffprobe", arguments = { "-v", "error", "-show_entries", "format=duration",
        "-of", "csv=p=0", path } }
    return result and tonumber(result.output:match("[%d.]+")) or 0
end

local function convert(path, choice)
    return function()
        local ending, options, mark = choice[2], choice[3], choice[5] or ""
        local stem = path:gsub("%.[^.\\]+$", "")
        local name = path:match("[^\\]+$")
        local to, number = stem .. mark .. "." .. ending, 2
        while launcher.info(to) do
            to, number = ("%s%s %d.%s"):format(stem, mark, number, ending), number + 1
        end
        launcher.activity { title = name .. " to " .. choice[1], text = "Starting" }
        local length = lengthOf(path)
        if type(options) == "function" then options = options(length) end
        local arguments = { "-hide_banner", "-nostdin", "-v", "error", "-progress", "pipe:1", "-i", path }
        for _, option in ipairs(options) do arguments[#arguments + 1] = option end
        arguments[#arguments + 1] = to
        local result, problem = launcher.execute { program = "ffmpeg", arguments = arguments, line = function(line)
            local at = tonumber(line:match("^out_time_us=(%d+)"))
            if at and length > 0 then
                local part = math.min(1, at / 1e6 / length)
                launcher.activity { text = math.floor(part * 100) .. " %", progress = part }
            end
        end }
        local made = result and result.code == 0 and launcher.info(to)
        if made then
            launcher.activity { title = to:match("[^\\]+$"), text = ("%.1f MB"):format(made.size / 1e6), file = to }
        else
            launcher.activity { failed = true,
                text = problem or result.errors:match("([^\r\n]+)%s*$") or "ffmpeg could not do it" }
        end
    end
end

launcher.fileActions(function(path, folder)
    local ending = not folder and path:match("%.(%w+)$")
    local kind = ending and kinds[ending:lower()]
    if not kind then return end
    return { { title = "Convert", symbol = "arrow.triangle.2.circlepath", page = function(query)
        local rows = {}
        local function add(list, title, symbol)
            for _, choice in ipairs(list) do
                local text = title .. choice[1]
                if text:lower():find(query:lower(), 1, true) then
                    rows[#rows + 1] = { title = text, subtitle = choice[4], symbol = symbol, actionTitle = "Convert",
                        action = convert(path, choice) }
                end
            end
        end
        add(choices[kind], "To ", kind == "sound" and "music.note" or kind == "picture" and "photo" or "film")
        if kind == "video" then add(sounds, "Only the Sound to ", "music.note") end
        return rows
    end } }
end)
