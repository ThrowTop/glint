-- Reads text from any part of the screen and picks colors from it. Nothing leaves this PC.

local function read(file)
    local text = file and launcher.textInPicture(file)
    if not file then return end
    if not text or text == "" then
        launcher.notify("No text was found")
        return
    end
    launcher.copy(text)
    launcher.notify("Copied", text)
end

launcher.item { title = "Read Text from Screen", subtitle = "Choose a part of the screen; its text is copied",
    symbol = "textformat", words = "ocr recognize image copy", action = function() read(launcher.captureRegion()) end }

launcher.item { title = "Read Text from Clipboard Picture", subtitle = "Its text is copied", symbol = "textformat",
    words = "ocr recognize image", action = function()
        local file = launcher.clipboardPicture()
        if not file then launcher.notify("There is no picture on the clipboard") end
        read(file)
    end }

launcher.item { title = "Pick Color from Screen", subtitle = "Click anywhere; its color is copied", symbol = "eyedropper",
    words = "colour picker pixel hex", action = function()
        local color = launcher.pickColor()
        if not color then return end
        launcher.copy(color)
        launcher.openWith(color)
    end }

launcher.item { title = "Capture Part of Screen", subtitle = "To a file, which is copied too", symbol = "camera",
    words = "screenshot snip", action = function()
        local file = launcher.captureRegion()
        if not file then return end
        local kept = launcher.userFolder("pictures") .. "\\Captures"
        launcher.makeFolder(kept)
        local to = kept .. "\\" .. file:match("[^\\]+$")
        launcher.activity { title = "Capture", text = to, file = launcher.move(file, to) and to or file }
    end }

launcher.fileActions(function(path, folder)
    local ending = not folder and path:lower():match("%.(%w+)$")
    if not ending or not ("png jpg jpeg bmp gif tiff webp"):find(ending, 1, true) then return end
    return { { title = "Copy Text in Picture", symbol = "textformat", action = function() read(path) end } }
end)
