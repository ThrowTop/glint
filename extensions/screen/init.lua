-- Copy text or a color from the screen.
--
-- Reads text from any part of the screen and picks colors from it. Nothing leaves this PC.

local function read(file)
    local text = file and glint.textInPicture(file)
    if not file then return end
    if not text or text == "" then
        glint.notify("No text was found")
        return
    end
    glint.copy(text)
    glint.notify("Copied", text)
end

glint.item { title = "Read Text from Screen", subtitle = "Choose a part of the screen; its text is copied",
    symbol = "textformat", words = "ocr recognize image copy", action = function() read(glint.captureRegion()) end }

glint.item { title = "Read Text from Clipboard Picture", subtitle = "Its text is copied", symbol = "textformat",
    words = "ocr recognize image", action = function()
        local file = glint.clipboardPicture()
        if not file then glint.notify("There is no picture on the clipboard") end
        read(file)
    end }

glint.item { title = "Pick Color from Screen", subtitle = "Click anywhere; its color is copied", symbol = "eyedropper",
    words = "colour picker pixel hex", action = function()
        local color = glint.pickColor()
        if not color then return end
        glint.copy(color)
        glint.openWith(color)
    end }

glint.item { title = "Capture Part of Screen", subtitle = "To a file, which is copied too", symbol = "camera",
    words = "screenshot snip", action = function()
        local file = glint.captureRegion()
        if not file then return end
        local kept = glint.userFolder("pictures") .. "\\Captures"
        glint.makeFolder(kept)
        local to = kept .. "\\" .. file:match("[^\\]+$")
        glint.activity { title = "Capture", text = to, file = glint.move(file, to) and to or file }
    end }

glint.fileActions(function(path, folder)
    local ending = not folder and path:lower():match("%.(%w+)$")
    if not ending or not ("png jpg jpeg bmp gif tiff webp"):find(ending, 1, true) then return end
    return { { title = "Copy Text in Picture", symbol = "textformat", action = function() read(path) end } }
end)
