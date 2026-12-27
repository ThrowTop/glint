-- Read the front page of [Hacker News](https://news.ycombinator.com).
--
-- "hn" lists the front page of Hacker News.

glint.command("hn", { title = "Hacker News", subtitle = "The front page", symbol = "list.bullet", words = "news" }, function(query)
    local kept = glint.load()
    if not kept or os.time() - kept.time > 600 then
        local answer, problem = glint.fetch("https://hn.algolia.com/api/v1/search?tags=front_page&hitsPerPage=50")
        local data = answer and answer.ok and glint.decode(answer.body)
        if not data then return { { title = problem or "It could not be fetched", symbol = "wifi" } } end
        kept = { time = os.time(), stories = {} }
        for i, hit in ipairs(data.hits) do
            kept.stories[i] = { id = hit.objectID, title = hit.title, url = hit.url, points = hit.points, comments = hit.num_comments }
        end
        glint.save(kept)
    end
    local rows = {}
    for _, story in ipairs(kept.stories) do
        if story.title:lower():find(query:lower(), 1, true) then
            local comments = "https://news.ycombinator.com/item?id=" .. story.id
            rows[#rows + 1] = {
                title = story.title,
                subtitle = ("%d points, %d comments, %s"):format(story.points or 0, story.comments or 0,
                    type(story.url) == "string" and story.url:match("//([^/]+)") or "Hacker News"),
                symbol = "list.bullet",
                action = function() glint.open(type(story.url) == "string" and story.url or comments) end,
                actions = { { title = "Open Comments", symbol = "bubble.left", shortcut = "ctrl+enter",
                    action = function() glint.open(comments) end } },
            }
        end
    end
    return rows
end)
