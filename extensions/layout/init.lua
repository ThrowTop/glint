-- Move the front window: "Left Half", "Center", "Next Screen".
--
-- Puts the window in front into a half, a third or a corner of the screen: "Left Half", "Center", "Next Screen".
-- With glint.hotkey("ctrl+alt+left", { run = "Left Half" }) in config.lua it happens without opening the launcher.

local ffi = require("ffi")
ffi.cdef [[
    typedef struct { long left, top, right, bottom; } layout_rect;
    typedef struct { unsigned size; layout_rect all, work; unsigned flags; } layout_screen;
    void* MonitorFromWindow(void* window, unsigned flags);
    int GetMonitorInfoW(void* screen, layout_screen* info);
    int EnumDisplayMonitors(void* dc, void* clip, int (__stdcall *each)(void*, void*, layout_rect*, intptr_t), intptr_t data);
    int GetWindowRect(void* window, layout_rect* rect);
    int SetWindowPos(void* window, void* after, int x, int y, int width, int height, unsigned flags);
    int ShowWindow(void* window, int how);
    int IsZoomed(void* window);
    long DwmGetWindowAttribute(void* window, unsigned attribute, void* value, unsigned size);
]]
local user, dwm = ffi.load("user32"), ffi.load("dwmapi")
local gap = glint.option("gap", { title = "Gap", about = "Between the windows", default = 0, min = 0, max = 40, step = 2 })

local function front()
    for _, window in ipairs(glint.windows()) do
        if not window.minimized then return ffi.cast("void*", ffi.cast("intptr_t", window.id)) end
    end
end

local function work(screen)
    local info = ffi.new("layout_screen", { size = ffi.sizeof("layout_screen") })
    user.GetMonitorInfoW(screen, info)
    return info.work
end

local function screens()
    local all = {}
    local each = ffi.cast("int (__stdcall *)(void*, void*, layout_rect*, intptr_t)", function(screen) all[#all + 1] = screen return 1 end)
    user.EnumDisplayMonitors(nil, nil, each, 0)
    each:free()
    return all
end
jit.off(screens) -- it is called back from C

-- The place is what is seen. Windows counts an invisible border too, which is as wide as before.
local function place(window, x, y, width, height)
    if user.IsZoomed(window) ~= 0 then user.ShowWindow(window, 9) end
    local rect, seen = ffi.new("layout_rect"), ffi.new("layout_rect")
    user.GetWindowRect(window, rect)
    if dwm.DwmGetWindowAttribute(window, 9, seen, ffi.sizeof(seen)) ~= 0 then seen = rect end
    local left, top = seen.left - rect.left, seen.top - rect.top
    user.SetWindowPos(window, nil, x - left, y - top, width + left + rect.right - seen.right, height + top + rect.bottom - seen.bottom, 0x14)
end

local function item(title, symbol, words, action)
    glint.item { title = title, subtitle = "The window in front", symbol = symbol, words = "window layout snap " .. words, action = function()
        local window = front()
        if window then action(window) end
    end }
end

local function part(title, symbol, words, x, y, width, height)
    item(title, symbol, words, function(window)
        local area = work(user.MonitorFromWindow(window, 2))
        local w, h = area.right - area.left, area.bottom - area.top
        local function edge(share, size) return math.floor(size * share + 0.5) end
        local l, t, r, b = edge(x, w), edge(y, h), edge(x + width, w), edge(y + height, h)
        -- As much room between two windows as at the edge.
        l, t = l + (x == 0 and gap or gap / 2), t + (y == 0 and gap or gap / 2)
        r, b = r - (x + width > 0.999 and gap or gap / 2), b - (y + height > 0.999 and gap or gap / 2)
        place(window, area.left + l, area.top + t, r - l, b - t)
    end)
end

local half, box = "rectangle.split.2x1", "macwindow"
part("Left Half", half, "", 0, 0, 1 / 2, 1)
part("Right Half", half, "", 1 / 2, 0, 1 / 2, 1)
part("Top Half", box, "upper", 0, 0, 1, 1 / 2)
part("Bottom Half", box, "lower", 0, 1 / 2, 1, 1 / 2)
part("Top Left Quarter", box, "corner", 0, 0, 1 / 2, 1 / 2)
part("Top Right Quarter", box, "corner", 1 / 2, 0, 1 / 2, 1 / 2)
part("Bottom Left Quarter", box, "corner", 0, 1 / 2, 1 / 2, 1 / 2)
part("Bottom Right Quarter", box, "corner", 1 / 2, 1 / 2, 1 / 2, 1 / 2)
part("First Third", half, "left", 0, 0, 1 / 3, 1)
part("Middle Third", half, "center", 1 / 3, 0, 1 / 3, 1)
part("Last Third", half, "right", 2 / 3, 0, 1 / 3, 1)
part("First Two Thirds", half, "left", 0, 0, 2 / 3, 1)
part("Last Two Thirds", half, "right", 1 / 3, 0, 2 / 3, 1)
part("Almost Full Screen", box, "large", 0.04, 0.04, 0.92, 0.92)

item("Center Window", box, "middle", function(window)
    local area, seen = work(user.MonitorFromWindow(window, 2)), ffi.new("layout_rect")
    if dwm.DwmGetWindowAttribute(window, 9, seen, ffi.sizeof(seen)) ~= 0 then user.GetWindowRect(window, seen) end
    local w, h = seen.right - seen.left, seen.bottom - seen.top
    place(window, area.left + math.floor((area.right - area.left - w) / 2), area.top + math.floor((area.bottom - area.top - h) / 2), w, h)
end)

item("Maximize Window", box, "full large", function(window) user.ShowWindow(window, user.IsZoomed(window) ~= 0 and 9 or 3) end)

item("Move to Next Screen", "display", "monitor", function(window)
    local all, now = screens(), user.MonitorFromWindow(window, 2)
    for i, screen in ipairs(all) do
        if screen == now and #all > 1 then
            local zoomed = user.IsZoomed(window) ~= 0
            if zoomed then user.ShowWindow(window, 9) end
            local from, to, rect = work(now), work(all[i % #all + 1]), ffi.new("layout_rect")
            user.GetWindowRect(window, rect)
            local w, h = math.min(rect.right - rect.left, to.right - to.left), math.min(rect.bottom - rect.top, to.bottom - to.top)
            user.SetWindowPos(window, nil, math.min(to.left + rect.left - from.left, to.right - w), math.min(to.top + rect.top - from.top, to.bottom - h), w, h, 0x14)
            if zoomed then user.ShowWindow(window, 3) end
            return
        end
    end
    glint.notify("There is only one screen")
end)
