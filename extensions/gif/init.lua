-- Paste a picture as if it were a GIF, so that Discord can keep it among the favorites.
--
-- "Paste Picture as GIF" takes the picture or image file that was copied last. Only the name ends in .gif: the picture is not converted.
-- Give it a key of its own under Shortcuts to do it without opening Glint.

local folder = os.getenv("TEMP") .. "\\glint-gif"

-- Of a picture some programs copy only a form without compression, which does not pass as a GIF.
local function asPng(file)
    local to = file:gsub("%.%w+$", "") .. ".png"
    local result = glint.execute { program = "powershell", arguments = { "-NoProfile", "-NonInteractive", "-Command",
        ("Add-Type -AssemblyName System.Drawing; $picture = [Drawing.Image]::FromFile('%s'); $picture.Save('%s', [Drawing.Imaging.ImageFormat]::Png); $picture.Dispose()")
            :format((file:gsub("'", "''")), (to:gsub("'", "''"))) } }
    return result and result.code == 0 and to or nil
end

local function paste(file)
    if file:lower():match("%.bmp$") then file = asPng(file) end
    local content = file and glint.readFile(file)
    if not content then return glint.notify("Not pasted", "The picture cannot be read.") end
    glint.makeFolder(folder)
    -- Those of before can go, once nothing uploads them any more.
    for _, old in ipairs(glint.list(folder) or {}) do
        if os.time() - old.time > 3600 then os.remove(old.path) end
    end
    local to = folder .. "\\" .. file:match("([^\\/]+)%.%w+$") .. ".gif"
    if not glint.writeFile(to, content) or not glint.copyFiles { to } then
        return glint.notify("Not pasted", "The file could not be copied.")
    end
    glint.paste()
end

local endings = { png = true, jpg = true, jpeg = true, webp = true, bmp = true, gif = true }
local function isPicture(path) return endings[(path:lower():match("%.(%w+)$"))] end

-- What was copied can also be a file.
local function copiedFile()
    local latest = (glint.clipboardHistory() or {})[1]
    if latest and latest.files and #latest.files == 1 and isPicture(latest.files[1]) then return latest.files[1] end
end

glint.item { title = "Paste Picture as GIF", subtitle = "For the favorites of Discord", symbol = "photo",
    words = "image favourite favorite discord png clipboard", action = function()
        local file = glint.clipboardPicture() or copiedFile()
        if not file then return glint.notify("There is no picture on the clipboard") end
        paste(file)
    end }

glint.fileActions(function(path, isFolder)
    if isFolder or not isPicture(path) then return end
    return { { title = "Paste as GIF", symbol = "photo", action = function() paste(path) end } }
end)