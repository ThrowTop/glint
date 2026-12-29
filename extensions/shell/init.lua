-- Run a PowerShell command: "> command".
--
-- "> command" runs a command of PowerShell and shows what it writes. Ctrl+Enter opens a terminal with it, and
-- Ctrl+Shift+Enter runs it as administrator, for "sc stop" and such.

local shell = glint.option("shell", { title = "Shell", choices = { { "pwsh", "PowerShell 7" }, { "powershell", "Windows PowerShell" } }, default = "pwsh" })
local folder = glint.option("folder", { title = "Folder it runs in", kind = "folder" })
local about = { title = "Run Command", subtitle = "And see here what it says", symbol = "terminal",
    words = "shell powershell terminal cmd" }

local history = glint.load() or {}

local function remember(command)
    for i, other in ipairs(history) do
        if other == command then table.remove(history, i) break end
    end
    table.insert(history, 1, command)
    history[101] = nil
    glint.save(history)
end

local function output(command)
    local result, done
    -- A page asks again with every letter typed on it, which only filters.
    return function(query)
        if not done then
            remember(command)
            glint.show { { title = command, subtitle = "Running", symbol = "terminal" } }
            local problem
            result, problem = glint.execute { program = shell, arguments = { "-NoLogo", "-NoProfile", "-Command",
                "[Console]::OutputEncoding = [Text.Encoding]::UTF8; $PSStyle.OutputRendering = 'PlainText'; " .. command },
                folder = folder }
            result = result or { code = -1, output = "", errors = problem }
            done = true
        end
        local all = result.output .. result.errors
        local rows = { {
            title = result.code == 0 and "Done" or "Ended with " .. result.code,
            subtitle = command,
            symbol = result.code == 0 and "checkmark.circle" or "exclamationmark.triangle",
            preview = { text = all, code = true },
            actionTitle = "Copy All",
            action = function() glint.copy(all) end,
        } }
        for line in all:gmatch("[^\r\n]+") do
            if #rows > 200 then break end
            if line:match("%S") and line:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = line, symbol = "chevron.right", preview = { text = all, code = true },
                    actionTitle = "Copy Line", action = function() glint.copy(line) end }
            end
        end
        return rows
    end
end

-- A program without these rights cannot read what one with them writes. So this one waits at a pipe for the other, which
-- writes there. Neither the command nor the output is ever in a file, which another program could change on the way.
local waiting = [==[
$ErrorActionPreference = 'Stop'
$utf8 = [Text.UTF8Encoding]::new($false)
[Console]::InputEncoding = $utf8
[Console]::OutputEncoding = $utf8
$name = 'glint-' + [guid]::NewGuid().ToString('N')
$code = '$name = ''' + $name + '''; $folder = ''' + $PWD.ProviderPath.Replace('''', '''''') + '''; ' + [Console]::In.ReadToEnd()
$encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($code))
$pipe = [IO.Pipes.NamedPipeServerStream]::new($name, 'In', 1, 'Byte', 'Asynchronous')
$wait = $pipe.WaitForConnectionAsync()
try {
    $process = Start-Process SHELL -Verb RunAs -WindowStyle Hidden -PassThru -ArgumentList '-NoLogo', '-NoProfile', '-NonInteractive',
        '-EncodedCommand', $encoded
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1223
}
$null = $process.Handle
while (-not $wait.Wait(200)) { if ($process.HasExited) { exit $process.ExitCode } }
$reader = [IO.StreamReader]::new($pipe, $utf8)
while ($null -ne ($line = $reader.ReadLine())) { [Console]::Out.WriteLine($line) }
$process.WaitForExit()
exit $process.ExitCode
]==]
local elevated = [==[
$pipe = [IO.Pipes.NamedPipeClientStream]::new('.', $name, 'Out')
$pipe.Connect(10000)
$out = [IO.StreamWriter]::new($pipe, [Text.UTF8Encoding]::new($false))
$out.AutoFlush = $true
[Console]::OutputEncoding = [Text.Encoding]::UTF8
if ($PSStyle) { $PSStyle.OutputRendering = 'PlainText' }
Set-Location -LiteralPath $folder
$Error.Clear()
$global:LASTEXITCODE = $null
try { & ([ScriptBlock]::Create($command)) 2>&1 | Out-String -Stream -Width 200 | ForEach-Object { $out.WriteLine($_) } }
catch { $out.WriteLine($(if ($_.Exception.InnerException) { $_.Exception.InnerException.Message } else { $_.Exception.Message })) }
$code = if ($null -ne $global:LASTEXITCODE) { $global:LASTEXITCODE } elseif ($Error.Count) { 1 } else { 0 }
$out.Dispose()
exit $code
]==]

local function asAdministrator(command)
    remember(command)
    -- The panel closes when Windows asks, so what comes of it is in a pill and a notification.
    glint.activity { title = command, text = "Waiting for your permission" }
    local lines = {}
    local result, problem = glint.execute { program = shell, folder = folder,
        arguments = { "-NoLogo", "-NoProfile", "-Command", (waiting:gsub("SHELL", shell)) },
        input = "$command = '" .. command:gsub("'", "''") .. "'\n" .. elevated,
        line = function(line)
            if not line:match("%S") or #lines > 5000 then return end
            lines[#lines + 1] = line
            glint.activity { text = line, details = table.concat(lines, "\n", math.max(1, #lines - 19)) }
        end }
    local good = result and result.code == 0
    local text
    if not result then text = problem
    elseif result.code == 1223 then text = "Not run: permission was not given"
    elseif not good then text = "Ended with " .. result.code .. (lines[1] and ": " .. lines[#lines] or "")
    else text = lines[1] or "Done" end
    glint.activity { text = text, failed = not good, copy = #lines > 0 and table.concat(lines, "\n") or nil }
    glint.notify(command, text)
end

local function rowFor(command, subtitle)
    -- One for the page, so what it types there does not run it again.
    local show = output(command)
    return {
        title = command,
        subtitle = subtitle,
        symbol = "terminal",
        actions = {
            { title = "Run", symbol = "play", page = function(query)
                return show(query)
            end },
            { title = "Run in a Terminal", symbol = "macwindow", shortcut = "ctrl+enter", action = function()
                remember(command)
                local there = folder and "Set-Location -LiteralPath '" .. folder:gsub("'", "''") .. "'; " or ""
                glint.run(shell, { "-NoExit", "-Command", there .. command })
            end },
            { title = "Run as Administrator", symbol = "lock.shield", shortcut = "ctrl+shift+enter",
                action = function() asAdministrator(command) end },
            { title = "Change", symbol = "pencil", query = "> " .. command },
        },
    }
end

glint.command(">", about, function(query)
    local rows = {}
    if query ~= "" then rows[1] = rowFor(query, "Run with " .. shell) end
    for _, command in ipairs(history) do
        if #rows < 30 and command ~= query and command:lower():find(query:lower(), 1, true) then
            rows[#rows + 1] = rowFor(command, "Used before")
        end
    end
    return rows
end)
