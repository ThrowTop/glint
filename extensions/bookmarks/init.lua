-- Search the bookmarks of Brave, Chrome, Edge and Vivaldi.
--
-- "b" finds the bookmarks of Brave, Chrome, Edge and Vivaldi.

local browsers = {
    Brave = "BraveSoftware/Brave-Browser", Chrome = "Google/Chrome", Edge = "Microsoft/Edge", Vivaldi = "Vivaldi",
}
local base = os.getenv("LOCALAPPDATA"):gsub("\\", "/")

local function read()
    local found, seen = {}, {}
    local function walk(node, folder, browser)
        if node.type == "url" and not seen[node.url] then
            seen[node.url] = true
            found[#found + 1] = { title = node.name ~= "" and node.name or node.url, address = node.url,
                folder = folder, browser = browser }
        end
        for _, child in ipairs(node.children or {}) do
            walk(child, node.type == "folder" and node.name or folder, browser)
        end
    end
    for browser, place in pairs(browsers) do
        for _, profile in ipairs(glint.list(base .. "/" .. place .. "/User Data") or {}) do
            local file = profile.folder and glint.readFile(profile.path .. "\\Bookmarks")
            if file then
                local content = glint.decode(file)
                for _, root in pairs(content and content.roots or {}) do
                    if type(root) == "table" then walk(root, "", browser) end
                end
            end
        end
    end
    return found
end

glint.command("b", { title = "Bookmarks", subtitle = "Of the browsers on this PC", symbol = "bookmark" }, function(query)
    local rows = {}
    for _, mark in ipairs(read()) do
        local text, all = (mark.title .. " " .. mark.folder .. " " .. mark.address):lower(), true
        for word in query:lower():gmatch("%S+") do all = all and text:find(word, 1, true) end
        if all and #rows < 100 then
            rows[#rows + 1] = {
                title = mark.title,
                subtitle = mark.address,
                symbol = "bookmark",
                accessory = mark.folder,
                action = function() glint.open(mark.address) end,
                actions = { { title = "Copy Address", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                    action = function() glint.copy(mark.address) end } },
            }
        end
    end
    return rows
end)
