-- Find and set wallpapers from [Wallhaven](https://wallhaven.cc).
--
-- "wall mountains" finds wallpapers on wallhaven.cc. Enter puts one on the desktop; it is kept in Pictures\Wallpapers.

local ffi = require("ffi")
ffi.cdef [[
int SystemParametersInfoW(unsigned action, unsigned number, const wchar_t* text, unsigned flags);
int MultiByteToWideChar(unsigned page, unsigned flags, const char* text, int length, wchar_t* wide, int room);
]]
local user32 = ffi.load("user32")
local folder = glint.option("folder", { title = "Folder", kind = "folder", default = glint.userFolder("pictures") .. "\\Wallpapers" })
local least = glint.option("least", { title = "Smallest size", choices = { "1920x1080", "2560x1440", "3840x2160" }, default = "1920x1080" })

local function onDesktop(path)
    local wide = ffi.new("wchar_t[1024]")
    ffi.C.MultiByteToWideChar(65001, 0, path:gsub("/", "\\"), -1, wide, 1024)
    return user32.SystemParametersInfoW(0x14, 0, wide, 3) ~= 0 -- SPI_SETDESKWALLPAPER, kept and told to all
end

local function get(picture, use)
    return function()
        local name = picture.path:match("[^/]+$")
        local file = folder .. "\\" .. name
        glint.activity { title = "Wallpaper " .. picture.id, text = "Downloading" }
        if not glint.info(file) then
            local answer, problem = glint.fetch(picture.path)
            if not answer or not answer.ok then
                glint.activity { failed = true, text = problem or "Status " .. answer.status }
                return
            end
            glint.makeFolder(folder)
            glint.writeFile(file, answer.body)
        end
        if use and onDesktop(file) then glint.activity { gone = true }
        else glint.activity { text = file, file = file, failed = use } end
    end
end

glint.command("wall", { title = "Wallpapers", subtitle = "From wallhaven.cc", symbol = "photo", words = "desktop background" },
    function(query)
        glint.wait(0.35)
        local answer, problem = glint.fetch("https://wallhaven.cc/api/v1/search?purity=100&atleast="
            .. least .. (query == "" and "&sorting=toplist" or "&sorting=relevance&q=")
            .. query:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end))
        local found = answer and answer.ok and glint.decode(answer.body)
        if not found then
            return { { title = "wallhaven.cc did not answer", subtitle = problem, symbol = "wifi" } }
        end
        local rows = { columns = 3 }
        for i, picture in ipairs(found.data) do
            rows[i] = { title = picture.resolution .. "   " .. picture.category, icon = picture.thumbs.small, symbol = "photo", actions = {
                { title = "Put on Desktop", symbol = "display", action = get(picture, true) },
                { title = "Download", symbol = "square.and.arrow.down", shortcut = "ctrl+enter", action = get(picture) },
                { title = "Open Page", symbol = "globe", shortcut = "ctrl+o", action = function() glint.open(picture.url) end },
            } }
        end
        if #rows == 0 then return { { title = "Nothing was found", symbol = "photo" } } end
        return rows
    end)

glint.fileActions(function(path, isFolder)
    local ending = not isFolder and path:lower():match("%.(%w+)$")
    if ending == "jpg" or ending == "jpeg" or ending == "png" or ending == "bmp" then
        return { { title = "Put on Desktop", symbol = "display", action = function() onDesktop(path) end } }
    end
end)
