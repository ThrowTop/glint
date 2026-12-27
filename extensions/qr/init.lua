-- Show a text or the clipboard as a QR code.
--
-- "qr text" shows a QR code, for a phone to read. Without a text, of what is on the clipboard.

local code = require("code")

-- A picture as BMP, one byte for each point, with the white edge that readers need.
local function picture(dark, size)
    local scale = math.floor(720 / (size + 8))
    local width = (size + 8) * scale
    local fill = (4 - width % 4) % 4
    local function number(value, bytes)
        local text = ""
        for _ = 1, bytes do
            text = text .. string.char(value % 256)
            value = math.floor(value / 256)
        end
        return text
    end
    local parts = { "BM", number(62 + (width + fill) * width, 4), number(0, 4), number(62, 4), number(40, 4), number(width, 4),
        number(width, 4), number(1, 2), number(8, 2), number(0, 4), number(0, 4), number(2835, 4), number(2835, 4),
        number(2, 4), number(2, 4), "\0\0\0\0\255\255\255\0" }
    -- The lowest line comes first.
    for y = size + 3, -4, -1 do
        local line = {}
        for x = -4, size + 3 do
            local on = dark[y] and dark[y][x]
            line[#line + 1] = string.rep(on and "\0" or "\1", scale)
        end
        parts[#parts + 1] = string.rep(table.concat(line) .. string.rep("\0", fill), scale)
    end
    return table.concat(parts)
end

glint.command("qr", { title = "QR Code", subtitle = "Of a text or the clipboard", symbol = "qrcode", words = "phone link" },
    function(query)
        local text = query ~= "" and query or glint.clipboard()
        if text == "" then return { { title = "Type a text or copy one", symbol = "qrcode" } } end
        local dark, size = code(text)
        if not dark then
            return { { title = "That is too long", subtitle = #text .. " of 271 bytes", symbol = "exclamationmark.triangle" } }
        end
        -- Another name for each, because the preview knows a picture by it. The oldest goes.
        local number = (glint.load() or 0) % 20 + 1
        glint.save(number)
        local file = os.getenv("TEMP") .. "\\launcher-qr-" .. number .. ".bmp"
        if not glint.writeFile(file, picture(dark, size)) then error(file .. " cannot be written") end
        return { { title = text:gsub("%s+", " "):sub(1, 200), subtitle = query == "" and "From the clipboard" or nil,
            symbol = "qrcode", preview = { file = file }, actionTitle = "Open the Picture",
            action = function() glint.open(file) end } }
    end)
