-- Since when what plays is paused, known only from looking at it now and then.

---@return fun(media: glint.Media, now: number): number? Gives when the pause began, nil while it plays.
return function()
    local app, title, position, since
    local played = 0
    return function(media, now)
        if media.playing then
            played, since = now, nil
            return nil
        end
        -- Some programs go on telling the same position, which does not begin the pause anew.
        if since and app == media.app and title == media.title and position == media.position then return since end
        app, title, position = media.app, media.title, media.position
        since = math.min(now, media.told and math.max(media.told, played) or now)
        return since
    end
end
