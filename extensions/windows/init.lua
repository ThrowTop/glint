-- Switch to an open window.
--
-- "w" lists the open windows. Enter goes to one.

local about = { title = "Switch Window", subtitle = "The open windows, the front one first", symbol = "macwindow.on.rectangle" }

glint.command("w", about, function(query)
    query = query:lower()
    local rows = {}
    for _, window in ipairs(glint.windows()) do
        local program = window.program:match("([^\\]+)%.%w+$") or ""
        if (window.title .. " " .. program):lower():find(query, 1, true) then
            rows[#rows + 1] = {
                title = window.title,
                subtitle = program,
                file = window.program ~= "" and window.program or nil,
                symbol = "macwindow",
                accessory = window.minimized and "minimized" or nil,
                action = function() glint.showWindow(window.id) end,
                actions = {
                    { title = "Close Window", symbol = "xmark", shortcut = "ctrl+w", keepOpen = true,
                        action = function()
                            glint.closeWindow(window.id)
                            glint.wait(0.2)
                        end },
                },
            }
        end
    end
    return rows
end)
