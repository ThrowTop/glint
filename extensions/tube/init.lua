-- Search and play YouTube videos. Uses [yt-dlp](https://github.com/yt-dlp/yt-dlp).
--
-- "tube words" finds videos on YouTube with yt-dlp, when typing pauses. Enter plays one, Ctrl+Enter downloads it.

local function count(number)
    number = tonumber(number)
    if not number then return "" end
    if number >= 1e6 then return (" · %.1f M"):format(number / 1e6) end
    if number >= 1e3 then return (" · %d K"):format(number / 1e3) end
    return " · " .. number
end

glint.command("tube", { title = "YouTube", subtitle = "Find a video", symbol = "play.rectangle", words = "video watch" },
    function(query)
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
