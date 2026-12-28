-- Find YouTube videos, and download from there and other sites. Uses [yt-dlp](https://github.com/yt-dlp/yt-dlp).
--
-- "dl address" downloads a video or its sound with yt-dlp, from YouTube and the many other sites it knows. Without an
-- address, the one on the clipboard is taken. It goes on while the launcher is closed and shows how far it is.
--
-- "tube words" finds videos on YouTube, when typing pauses. Enter plays one, Ctrl+Enter downloads it.

local about = {
    title = "Download Video",
    subtitle = "With yt-dlp; takes the address on the clipboard",
    symbol = "square.and.arrow.down",
    words = "youtube yt-dlp mp3 mp4 audio",
}

local folder = glint.option("folder", { title = "Folder", kind = "folder", default = glint.userFolder("downloads") })

local function download(address, options)
    return function()
        local title, file, problem, parts = address, nil, nil, 0
        glint.activity { title = title, text = "Starting" }
        local arguments = {
            "--encoding", "utf-8", "--newline", "--no-colors", "--progress", "--no-simulate",
            options.playlist and "--yes-playlist" or "--no-playlist",
            "--progress-template",
            "download:AT %(progress.downloaded_bytes)s %(progress.total_bytes)s %(progress.total_bytes_estimate)s "
                .. "%(progress.speed)s %(progress.eta)s",
            "--print", "before_dl:TITLE %(title)s",
            "--print", "after_move:DONE %(filepath)s",
            "-o", "%(title)s.%(ext)s",
        }
        for _, argument in ipairs(options.format) do arguments[#arguments + 1] = argument end
        arguments[#arguments + 1] = "--"
        arguments[#arguments + 1] = address

        local result, failed = glint.execute {
            program = "yt-dlp",
            arguments = arguments,
            folder = folder,
            line = function(line)
                local done, total, estimate, speed, left = line:match("^AT (%S+) (%S+) (%S+) (%S+) (%S+)")
                if done then
                    -- "NA" stands for what is not known.
                    done, total = tonumber(done), tonumber(total) or tonumber(estimate)
                    local text = total and glint.size(total) or ""
                    if tonumber(speed) then text = text .. ", " .. glint.size(tonumber(speed)) .. "/s" end
                    if tonumber(left) then text = text .. (", %d:%02d left"):format(left / 60, left % 60) end
                    glint.activity { title = title, text = text,
                        progress = done and total and total > 0 and math.min(1, done / total) or nil }
                elseif line:match("^TITLE ") then
                    title = line:sub(7)
                    glint.activity { title = title, text = "Starting" }
                elseif line:match("^DONE ") then
                    file, parts = line:sub(6), parts + 1
                end
            end,
        }
        if file then
            glint.activity { title = title, text = parts > 1 and parts .. " files in " .. folder or "Downloaded",
                file = file }
            glint.notify("Downloaded", title)
        else
            problem = failed or result.errors:match("ERROR: ([^\r\n]+)") or "Nothing came down"
            glint.activity { title = title, text = problem, failed = true }
            glint.notify("Not downloaded: " .. title, problem)
        end
    end
end

local video = { "-f", "bv*+ba/b", "--merge-output-format", "mp4" }

local function missing() return glint.missing("yt-dlp", "yt-dlp", "yt-dlp.yt-dlp") end

glint.command("dl", about, function(query)
    local install = missing()
    if install then return install end
    local address = query:match("https?://%S+")
    local from = "Into " .. folder
    if not address then
        address = glint.clipboard():match("^%s*(https?://%S+)%s*$")
        if not address then
            return { { title = "Paste the address of a video", subtitle = "Or copy it first", symbol = "link" } }
        end
        from = "From the clipboard: " .. address
    end
    local rows = {
        { title = "Download Video", subtitle = from, symbol = "film", format = video },
        { title = "Download Sound as MP3", subtitle = from, symbol = "music.note",
            format = { "-f", "ba/b", "-x", "--audio-format", "mp3", "--audio-quality", "0" } },
        { title = "Download Video, 1080p at Most", subtitle = from, symbol = "film",
            format = { "-f", "bv*[height<=1080]+ba/b[height<=1080]", "--merge-output-format", "mp4" } },
    }
    if address:find("list=", 1, true) then
        rows[#rows + 1] = { title = "Download the Whole Playlist", subtitle = from, symbol = "list.bullet",
            format = video, playlist = true }
    end
    for _, row in ipairs(rows) do row.action = download(address, { format = row.format, playlist = row.playlist }) end

    -- What it is, while the choice is made already.
    glint.show(rows)
    local result = glint.execute { program = "yt-dlp", arguments = { "--encoding", "utf-8", "--no-warnings",
        "--no-playlist", "--skip-download", "--print", "%(title)s\t%(uploader)s\t%(duration_string)s", "--", address } }
    local title, by, long = (result and result.output or ""):match("^([^\t\r\n]*)\t([^\t]*)\t([^\r\n]*)")
    if title then
        for _, row in ipairs(rows) do
            row.subtitle = title .. " by " .. by
            row.accessory = long
        end
    end
    return rows
end)

glint.item { title = "Update yt-dlp", subtitle = "Downloads stop working when it gets old", symbol = "arrow.clockwise",
    action = function()
        glint.activity { title = "Updating yt-dlp" }
        -- What came from winget is updated by it.
        local result, failed = glint.execute { program = "winget", arguments = { "upgrade", "yt-dlp.yt-dlp",
            "--accept-source-agreements", "--accept-package-agreements", "--disable-interactivity" } }
        glint.activity { text = failed or (result.code == 0 and "Up to date") or "There was no newer one" }
    end }

local function count(number)
    number = tonumber(number)
    if not number then return "" end
    if number >= 1e6 then return (" · %.1f M"):format(number / 1e6) end
    if number >= 1e3 then return (" · %d K"):format(number / 1e3) end
    return " · " .. number
end

glint.command("tube", { title = "YouTube", subtitle = "Find a video", symbol = "play.rectangle", words = "video watch" },
    function(query)
        local install = missing()
        if install then return install end
        if query == "" then return end
        glint.wait(0.4)
        local result, problem = glint.execute { program = "yt-dlp", arguments = { "--encoding", "utf-8", "--flat-playlist",
            "--no-warnings", "--print", "%(id)s\t%(title)s\t%(uploader)s\t%(duration_string)s\t%(view_count)s", "--",
            "ytsearch15:" .. query } }
        local rows = { columns = 3 }
        for id, title, by, long, views in (result and result.output or ""):gmatch("([^\t\r\n]+)\t([^\t]*)\t([^\t]*)\t([^\t]*)\t([^\r\n]*)") do
            -- Channels are found too, and have no length.
            if #id == 11 then
                local address = "https://www.youtube.com/watch?v=" .. id
                rows[#rows + 1] = { title = (long ~= "NA" and long .. "  " or "") .. title, icon = "https://i.ytimg.com/vi/" .. id .. "/mqdefault.jpg",
                    subtitle = by .. count(views), symbol = "play.rectangle", actions = {
                        { title = "Play", symbol = "play", action = function() glint.open(address) end },
                        { title = "Download", symbol = "square.and.arrow.down", shortcut = "ctrl+enter", query = "dl " .. address },
                        { title = "Copy Address", symbol = "doc.on.doc", shortcut = "ctrl+shift+c", action = function() glint.copy(address) end },
                    } }
            end
        end
        if #rows == 0 then
            return { { title = "Nothing was found", subtitle = problem or result.errors:match("[^\r\n]+"), symbol = "play.rectangle" } }
        end
        return rows
    end)
