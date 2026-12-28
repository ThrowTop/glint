-- Show and control what is playing.
--
-- "m" shows what is playing, in any program that Windows knows of. Enter pauses it or lets it go on. The same is above the panel,
-- until it has been paused for two minutes.

local function clock(seconds)
    if seconds >= 3600 then
        return string.format("%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60)
    end
    return string.format("%d:%02d", seconds / 60, seconds % 60)
end

local function control(app, title, symbol, action, shortcut, seconds)
    return { title = title, symbol = symbol, shortcut = shortcut, keepOpen = true, action = function()
        glint.controlMedia(app, action, seconds)
        glint.wait(0.3) -- until the program tells what it does now
    end }
end

local function list(query)
    local rows = {}
    for _, media in ipairs(glint.media()) do
        local about = media.artist
        if media.album ~= "" and media.album ~= media.artist then
            about = about .. (about ~= "" and " · " or "") .. media.album
        end
        local app = media.app
        local row = {
            title = media.title ~= "" and media.title or app,
            subtitle = about ~= "" and about or app,
            icon = media.picture, symbol = "music.note",
            preview = media.picture and { file = media.picture } or nil,
            actions = {
                control(app, media.playing and "Pause" or "Play", media.playing and "pause" or "play", "toggle"),
                control(app, "Next", "forward.fill", "next", "ctrl+right"),
                control(app, "Previous", "backward.fill", "previous", "ctrl+left"),
                { title = "Go to Player", symbol = "macwindow", action = function() glint.openPlayer(app, media.title) end },
            },
        }
        if media.duration > 0 then
            row.progress = media.position / media.duration
            row.accessory = clock(media.position) .. " / " .. clock(media.duration)
            -- "m 1:30" goes there.
            local minutes, seconds = query:match("^(%d+):(%d%d)$")
            if minutes then
                local to = minutes * 60 + seconds
                table.insert(row.actions, 1, control(app, "Go to " .. query, "clock", "seek", nil, to))
            end
        end
        table.insert(rows, media.current and 1 or #rows + 1, row)
    end
    return rows
end

glint.command("m", { title = "Now Playing", subtitle = "Music and videos", symbol = "music.note",
    words = "media song spotify pause" }, function(query)
    local rows = list(query)
    if #rows == 0 then rows[1] = { title = "Nothing is playing", symbol = "music.note" } end
    return rows
end)

if glint.option("pill", { title = "Above the panel", about = "With buttons, until it has been paused for two minutes", default = true }) then
    local pausedSince = require("pause")()
    local shown, wanted, untilThen
    local function button(app, title, symbol, action)
        return { title = title, symbol = symbol, action = function() glint.controlMedia(app, action) end }
    end

    glint.pill(function(opening)
        local now = os.time()
        for _, media in ipairs(glint.media()) do
            if media.current then
                local since = pausedSince(media, now)
                local expires = since and since + 120
                -- One that is there stays until the next opening.
                if expires and now >= expires and (opening or not shown) then break end
                -- Some programs tell the picture a moment after the title. If there is none, the next look says so.
                if shown and shown.app == media.app and shown.title ~= media.title and not media.picture then
                    media.picture = shown.picture
                end
                shown = media
                -- After the button, until the program tells it too.
                local playing = media.playing
                if wanted ~= nil and wanted ~= playing and now <= untilThen then playing = wanted else wanted = nil end
                local app = media.app
                return {
                    title = media.title ~= "" and media.title or app,
                    subtitle = media.artist,
                    icon = media.picture, symbol = "music.note",
                    expires = expires,
                    action = function() glint.openPlayer(app, media.title) end,
                    actions = {
                        button(app, "Previous", "backward.fill", "previous"),
                        { title = playing and "Pause" or "Play", symbol = playing and "pause.fill" or "play.fill", action = function()
                            wanted, untilThen = not playing, os.time() + 1
                            glint.controlMedia(app, "toggle")
                        end },
                        button(app, "Next", "forward.fill", "next"),
                    },
                }
            end
        end
        shown = nil
    end, { every = 1 })
end

if glint.option("home", { title = "On the empty panel", about = "While something plays", default = false }) then
    glint.home(function()
        for _, media in ipairs(glint.media()) do
            if media.playing then return { list("")[1] } end
        end
    end)
end

for _, each in ipairs {
    { "Play or Pause", "play.fill", "toggle", "music media resume stop" },
    { "Next Song", "forward.fill", "next", "music media skip track" },
    { "Previous Song", "backward.fill", "previous", "music media back track" },
} do
    glint.item { title = each[1], subtitle = "Music and videos", symbol = each[2], words = each[4], action = function()
        for _, media in ipairs(glint.media()) do
            if media.current then glint.controlMedia(media.app, each[3]) end
        end
    end }
end
