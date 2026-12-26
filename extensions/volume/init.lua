-- "vol 30" sets the volume, "vol" steps it.

local ffi = require("ffi")
ffi.cdef [[ void keybd_event(unsigned char key, unsigned char scan, unsigned flags, uintptr_t extra); ]]
local user = ffi.load("user32")

-- With the volume keys, which go by two percent.
local function press(key, times)
    for _ = 1, times do
        user.keybd_event(key, 0, 0, 0)
        user.keybd_event(key, 0, 2, 0)
    end
end

launcher.command("vol", { title = "Volume", subtitle = "vol 30", symbol = "speaker.wave.2", words = "sound" }, function(query)
    local wanted = tonumber(query:match("^%d+$"))
    if wanted and wanted <= 100 then
        return { { title = ("Set to %d%%"):format(wanted - wanted % 2), symbol = "speaker.wave.2", action = function()
            press(0xAE, 50)
            press(0xAF, math.floor(wanted / 2))
        end } }
    end
    return {
        { title = "Louder", symbol = "speaker.wave.2", keepOpen = true, action = function() press(0xAF, 3) end },
        { title = "Quieter", symbol = "speaker.wave.2", keepOpen = true, action = function() press(0xAE, 3) end },
        { title = "Mute", symbol = "speaker.slash", keepOpen = true, action = function() press(0xAD, 1) end },
    }
end)
