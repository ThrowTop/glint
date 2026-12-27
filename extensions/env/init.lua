-- Search environment variables.
--
-- "env" finds the environment variables. A list such as PATH opens as a page of its own.

local ffi = require("ffi")
ffi.cdef [[
    wchar_t* GetEnvironmentStringsW(void);
    int FreeEnvironmentStringsW(wchar_t* block);
    int WideCharToMultiByte(unsigned page, unsigned flags, const wchar_t* text, int length, char* into, int room,
        const char* other, int* used);
]]

local function variables()
    local block, list = ffi.C.GetEnvironmentStringsW(), {}
    local at = 0
    while block[at] ~= 0 do
        local size = ffi.C.WideCharToMultiByte(65001, 0, block + at, -1, nil, 0, nil, nil)
        local text = ffi.new("char[?]", size)
        ffi.C.WideCharToMultiByte(65001, 0, block + at, -1, text, size, nil, nil)
        local name, value = ffi.string(text):match("^([^=]+)=(.*)$")
        if name then list[#list + 1] = { name = name, value = value } end
        while block[at] ~= 0 do at = at + 1 end
        at = at + 1
    end
    ffi.C.FreeEnvironmentStringsW(block)
    return list
end

glint.command("env", { title = "Environment Variables", symbol = "list.bullet", words = "path" }, function(query)
    local rows = {}
    for _, variable in ipairs(variables()) do
        if (variable.name .. "=" .. variable.value):lower():find(query:lower(), 1, true) then
            local row = { title = variable.name, subtitle = variable.value, symbol = "list.bullet",
                preview = { text = (variable.value:gsub(";", "\n")), code = true },
                actions = {
                    { title = "Copy Value", symbol = "doc.on.doc", action = function() glint.copy(variable.value) end },
                    { title = "Copy Name", symbol = "tag", action = function() glint.copy(variable.name) end },
                } }
            if variable.value:find(";", 1, true) then
                table.insert(row.actions, 1, { title = "Show List", symbol = "chevron.right", page = function(wanted)
                    local parts = {}
                    for part in variable.value:gmatch("[^;]+") do
                        if part:lower():find(wanted:lower(), 1, true) then
                            parts[#parts + 1] = { title = part, iconOf = part, symbol = "folder",
                                action = function() glint.open(part) end,
                                actions = { { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                                    action = function() glint.copy(part) end } } }
                        end
                    end
                    return parts
                end })
            end
            rows[#rows + 1] = row
        end
    end
    return rows
end)
glint.item { title = "Edit Environment Variables", symbol = "pencil", words = "path system",
    action = function() glint.run("rundll32", "sysdm.cpl,EditEnvironmentVariables") end }
