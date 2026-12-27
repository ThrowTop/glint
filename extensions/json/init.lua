-- Browse the JSON on the clipboard.
--
-- "json" shows the JSON on the clipboard, one level at a time: Enter goes into an object or list, and copies a value.

local function brief(value)
    if type(value) ~= "table" then return tostring(value) end
    if #value > 0 then return #value .. " entries" end
    local names = {}
    for name in pairs(value) do names[#names + 1] = tostring(name) end
    table.sort(names)
    return #names == 0 and "empty" or "{ " .. table.concat(names, ", "):sub(1, 120) .. " }"
end

local page
function page(value, path)
    return function(query)
        local names = {}
        for name in pairs(value) do names[#names + 1] = name end
        table.sort(names, function(a, b)
            if type(a) == type(b) then return a < b end
            return type(a) == "number"
        end)
        local rows = {}
        for _, name in ipairs(names) do
            local each = value[name]
            local shown = brief(each)
            if (tostring(name) .. " " .. shown):lower():find(query:lower(), 1, true) then
                -- Lists begin with 0, as in JavaScript.
                local where = type(name) == "number" and path .. "[" .. name - 1 .. "]" or path .. (path ~= "" and "." or "") .. name
                local text = type(each) == "table" and glint.encode(each) or tostring(each)
                local copy = { title = "Copy Value", symbol = "doc.on.doc", action = function() glint.copy(text) end }
                rows[#rows + 1] = { title = type(name) == "number" and tostring(name - 1) or name, subtitle = shown,
                    symbol = type(each) == "table" and (#each > 0 and "list.bullet" or "curlybraces") or type(each) == "number" and "number" or "textformat",
                    preview = #text > 80 and { text = text, code = true } or nil,
                    actions = { type(each) == "table" and { title = "Look Inside", symbol = "arrow.right", page = page(each, where) } or copy,
                        type(each) == "table" and copy or nil,
                        { title = "Copy Path", symbol = "link", shortcut = "ctrl+shift+c", action = function() glint.copy(where) end } } }
                if #rows == 200 then break end
            end
        end
        return rows
    end
end

glint.command("json", { title = "JSON", subtitle = "Look through what is on the clipboard", symbol = "curlybraces",
    words = "format object" }, function(query)
    local value = glint.decode(glint.clipboard())
    if type(value) ~= "table" then return { { title = "There is no JSON on the clipboard", symbol = "curlybraces" } } end
    return page(value, "")(query)
end)
glint.fileActions(function(path)
    if path:lower():match("%.json$") then
        return { { title = "Look Through", symbol = "curlybraces", page = function(query)
            local value = glint.decode(glint.readFile(path) or "")
            if type(value) ~= "table" then return { { title = "It could not be read", symbol = "curlybraces" } } end
            return page(value, "")(query)
        end } }
    end
end)
