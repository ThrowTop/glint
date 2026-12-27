-- Eject USB drives.
--
-- "eject" lists the USB sticks and cards. Enter ejects one, so it can be pulled out.

local ffi = require("ffi")
ffi.cdef [[
    uint32_t GetLogicalDrives(void);
    unsigned GetDriveTypeA(const char* root);
    int GetVolumeInformationA(const char* root, char* name, uint32_t size, void*, void*, void*, void*, uint32_t);
]]

glint.command("eject", { title = "Eject Drive", subtitle = "USB sticks and cards", symbol = "externaldrive", words = "usb remove unplug safely" },
    function()
        local rows, drives = {}, ffi.C.GetLogicalDrives()
        for i = 0, 25 do
            local letter = string.char(65 + i) .. ":"
            if bit.band(drives, bit.lshift(1, i)) ~= 0 and ffi.C.GetDriveTypeA(letter .. "\\") == 2 then
                local name = ffi.new("char[261]")
                local there = ffi.C.GetVolumeInformationA(letter .. "\\", name, 261, nil, nil, nil, nil, 0) ~= 0
                if there then
                    rows[#rows + 1] = { title = letter .. " " .. ffi.string(name), subtitle = "Enter ejects it", symbol = "externaldrive",
                        actions = {
                            { title = "Eject", symbol = "externaldrive", action = function()
                                glint.execute { program = "powershell", arguments = { "-NoProfile", "-Command",
                                    "(New-Object -ComObject Shell.Application).Namespace(17).ParseName('" .. letter .. "').InvokeVerb('Eject'); Start-Sleep 2" } }
                                local gone = ffi.C.GetVolumeInformationA(letter .. "\\", nil, 0, nil, nil, nil, nil, 0) == 0
                                glint.notify(gone and letter .. " can be pulled out" or letter .. " is still in use")
                            end },
                            { title = "Open", symbol = "folder", shortcut = "ctrl+o", action = function() glint.open(letter .. "\\") end },
                        } }
                end
            end
        end
        if #rows == 0 then rows[1] = { title = "No stick or card is plugged in", symbol = "externaldrive" } end
        return rows
    end)
