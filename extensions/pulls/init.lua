-- Show your pull requests, reviews and issues on GitHub. Uses [gh](https://cli.github.com).
--
-- "pr" shows your open pull requests, what waits for your review and issues assigned to you, through GitHub's program gh.
-- "pr words" searches among them.

local kinds = {
    { "Review", { "prs", "--review-requested=@me", "--state=open" }, "eye" },
    { "Yours", { "prs", "--author=@me", "--state=open" }, "arrow.left.arrow.right" },
    { "Issue", { "issues", "--assignee=@me", "--state=open" }, "exclamationmark.triangle" },
}
local kept

glint.command("pr", { title = "Pull Requests and Issues", subtitle = "Yours and those that wait for you", symbol = "arrow.left.arrow.right", words = "github review" },
    function(query)
        local missing = glint.missing("gh", "GitHub CLI", "GitHub.cli")
        if missing then return missing end
        if not kept or os.time() - kept.time > 60 then
            local new = { time = os.time() }
            for _, kind in ipairs(kinds) do
                local arguments = { "search", kind[2][1], "--limit", "30", "--json", "title,url,repository,number,updatedAt" }
                for i = 2, #kind[2] do arguments[#arguments + 1] = kind[2][i] end
                local result, problem = glint.execute { program = "gh", arguments = arguments }
                if result and result.code == 4 then
                    return { { title = "Sign In to GitHub", subtitle = "Once, in a terminal", symbol = "person", actionTitle = "Sign In",
                        action = function() glint.run("cmd", { "/k", "gh", "auth", "login" }) end } }
                end
                if not result or result.code ~= 0 then
                    return { { title = "GitHub did not answer", subtitle = problem or result.errors:match("[^\r\n]+"), symbol = "exclamationmark.triangle" } }
                end
                for _, each in ipairs(glint.decode(result.output) or {}) do
                    new[#new + 1] = { kind = kind, title = each.title, url = each.url, about = each.repository.nameWithOwner .. " #" .. each.number, time = each.updatedAt }
                end
            end
            kept = new
        end
        local rows = {}
        for _, each in ipairs(kept) do
            if (each.title .. " " .. each.about):lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = each.title, subtitle = each.about .. "   " .. each.time:sub(1, 10), accessory = each.kind[1], symbol = each.kind[3],
                    action = function() glint.open(each.url) end, actions = {
                        { title = "Copy Address", symbol = "link", shortcut = "ctrl+shift+c", action = function() glint.copy(each.url) end } } }
            end
        end
        if #rows == 0 then rows[1] = { title = query == "" and "Nothing is open" or "Nothing was found", symbol = "checkmark" } end
        return rows
    end)
