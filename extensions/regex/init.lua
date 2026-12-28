-- Try a regular expression on the clipboard: "re (\d+)", "re a(.) => b$1".
--
-- "re (\d+)-(\d+)" tries a .NET regular expression on the text in the clipboard. "re a(.) => b$1" replaces.

local script = [=[
[Console]::InputEncoding = [Console]::OutputEncoding = [Text.Encoding]::UTF8
$all = [Console]::In.ReadToEnd() | ConvertFrom-Json
try { $re = [regex]::new($all.pattern, 'Multiline', '00:00:02') } catch { @{ problem = $_.Exception.InnerException.Message } | ConvertTo-Json; exit }
try {
    if ($null -ne $all.with) { @{ replaced = $re.Replace($all.text, $all.with); count = $re.Matches($all.text).Count } | ConvertTo-Json; exit }
    $found = $re.Matches($all.text)
    @{ count = $found.Count; matches = @($found | Select-Object -First 100 | ForEach-Object { @{ text = $_.Value; at = $_.Index
        groups = @($_.Groups | Select-Object -Skip 1 | ForEach-Object { @{ name = $_.Name; text = $_.Value } }) } }) } | ConvertTo-Json -Depth 5
} catch { @{ problem = 'It takes too long on this text' } | ConvertTo-Json }
]=]

glint.command("re", { title = "Regular Expression", subtitle = "Tried on the text in the clipboard", symbol = "text.magnifyingglass",
    words = "regex pattern replace" }, function(query)
    local missing = glint.missing("pwsh", "PowerShell 7", "Microsoft.PowerShell")
    if missing then return missing end
    local text = glint.clipboard()
    if not text or text == "" then return { { title = "There is no text in the clipboard", symbol = "exclamationmark.triangle" } } end
    if query == "" then return { { title = "Type an expression", subtitle = "a(.) => b$1 replaces", symbol = "text.magnifyingglass", preview = { text = text, code = true } } } end
    glint.wait(0.15)
    local pattern, with = query:match("^(.-) => ?(.*)$")
    local result, problem = glint.execute { program = "pwsh", arguments = { "-NoProfile", "-NonInteractive", "-Command", script },
        input = glint.encode { pattern = pattern or query, with = with, text = text:sub(1, 1000000) } }
    local answer = result and glint.decode(result.output)
    if not answer or answer.problem then
        return { { title = answer and answer.problem or "PowerShell 7 did not answer", subtitle = problem, symbol = "exclamationmark.triangle" } }
    end
    if answer.replaced then
        return { { title = answer.count .. " replaced", subtitle = "Enter copies the text", symbol = "text.magnifyingglass", preview = { text = answer.replaced, code = true },
            actionTitle = "Copy", action = function() glint.copy(answer.replaced) end,
            actions = { { title = "Paste", symbol = "doc.on.clipboard", action = function() glint.paste(answer.replaced) end } } } }
    end
    if answer.count == 0 then return { { title = "Nothing matches", symbol = "text.magnifyingglass", preview = { text = text, code = true } } } end
    local all, rows = {}, {}
    for i, match in ipairs(answer.matches) do
        all[i] = match.text
        local groups = {}
        for g, group in ipairs(match.groups) do groups[g] = group.name .. ": " .. group.text end
        rows[i] = { title = match.text ~= "" and match.text or "(empty)", subtitle = table.concat(groups, "   "), accessory = "at " .. match.at, symbol = "text.magnifyingglass",
            actionTitle = "Copy", action = function() glint.copy(match.text) end }
    end
    table.insert(rows, 1, { title = "Copy All", subtitle = answer.count .. " matches", symbol = "doc.on.doc",
        action = function() glint.copy(table.concat(all, "\r\n")) end, preview = { text = table.concat(all, "\n"), code = true } })
    return rows
end)
