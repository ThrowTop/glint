-- Find npm, crates.io and PyPI packages.
--
-- "npm words", "crate words" and "pip name" find packages. Enter copies the command that installs one.

local function encode(text) return (text:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end)) end

local function ask(address)
    glint.wait(0.35)
    local answer, problem = glint.fetch(address, { headers = { ["User-Agent"] = "launcher (a desktop launcher)" } })
    return answer and answer.ok and glint.decode(answer.body), problem or answer and "Status " .. answer.status
end

local function row(name, version, about, install, page, source)
    return { title = name, subtitle = about, accessory = version, symbol = "cube", actions = {
        { title = "Copy Install Command", symbol = "doc.on.doc", action = function() glint.copy(install) end },
        { title = "Open Page", symbol = "globe", shortcut = "ctrl+enter", action = function() glint.open(page) end },
        source and { title = "Source Code", symbol = "chevron.left.forwardslash.chevron.right", shortcut = "ctrl+o",
            action = function() glint.open(source) end } or nil,
    } }
end

local function command(keyword, title, words, find)
    glint.command(keyword, { title = title, subtitle = "Find a package", symbol = "cube", words = words }, function(query)
        if query == "" then return end
        local rows, problem = find(query)
        if not rows then return { { title = "No answer", subtitle = problem, symbol = "wifi" } } end
        if #rows == 0 then return { { title = "Nothing was found", symbol = "cube" } } end
        return rows
    end)
end

command("npm", "npm", "node javascript package", function(query)
    local found, problem = ask("https://registry.npmjs.org/-/v1/search?size=20&text=" .. encode(query))
    if not found then return nil, problem end
    local rows = {}
    for _, each in ipairs(found.objects) do
        local package = each.package
        rows[#rows + 1] = row(package.name, package.version, package.description, "npm install " .. package.name,
            "https://www.npmjs.com/package/" .. package.name, package.links and package.links.repository)
    end
    return rows
end)

command("crate", "crates.io", "rust cargo package", function(query)
    local found, problem = ask("https://crates.io/api/v1/crates?per_page=20&q=" .. encode(query))
    if not found then return nil, problem end
    local rows = {}
    for _, each in ipairs(found.crates) do
        rows[#rows + 1] = row(each.name, each.max_version, each.description and each.description:gsub("%s+", " "), "cargo add " .. each.name,
            "https://crates.io/crates/" .. each.name, each.repository)
    end
    return rows
end)

-- PyPI has no search for programs, only packages by their whole name.
command("pip", "PyPI", "python package", function(query)
    local found, problem = ask("https://pypi.org/pypi/" .. encode(query) .. "/json")
    if not found then return problem == "Status 404" and {} or nil, problem end
    return { row(found.info.name, found.info.version, found.info.summary, "pip install " .. found.info.name, found.info.package_url) }
end)
