-- Roll dice, pick one or toss a coin: "roll 2d20+3", "roll pizza, sushi".
--
-- "roll" throws a die, "roll 2d20+3", "roll 1-100", "roll pizza, sushi, pasta" picks one and "roll heads" throws a coin.

math.randomseed(os.time() + math.floor(os.clock() * 1e6))

local function answer(title, subtitle, symbol)
    return { title = title, subtitle = subtitle, symbol = symbol or "dice", actionTitle = "Copy", action = function() glint.copy(title) end }
end

glint.command("roll", { title = "Roll", subtitle = "Dice, numbers or one of several", symbol = "dice", words = "random dice coin pick choose" },
    function(query)
        query = query:match("^%s*(.-)%s*$")
        if query == "coin" or query == "heads" or query == "tails" then return { answer(math.random(2) == 1 and "Heads" or "Tails", "A coin") } end
        if query:find("[,;]") then
            local all = {}
            for each in query:gmatch("[^,;]+") do
                each = each:match("^%s*(.-)%s*$")
                if each ~= "" then all[#all + 1] = each end
            end
            if #all == 0 then return end
            for i = #all, 2, -1 do
                local other = math.random(i)
                all[i], all[other] = all[other], all[i]
            end
            return { answer(all[1], "One of " .. #all), answer(table.concat(all, ", "), "All of them, mixed", "arrow.left.arrow.right") }
        end
        local from, to = query:match("^(%-?%d+)%s*%-%s*(%d+)$")
        if from and tonumber(from) <= tonumber(to) then return { answer(tostring(math.random(tonumber(from), tonumber(to))), "From " .. from .. " to " .. to) } end
        local count, sides, more = query:match("^(%d*)d(%d+)%s*([+-]?%s*%d*)$")
        if query == "" then count, sides, more = "1", "6", "" end
        count, sides, more = tonumber(count) or 1, tonumber(sides), tonumber((more or ""):gsub("%s", ""), 10) or 0
        if not sides or sides < 1 or count > 100 or count < 1 then return { { title = "2d20+3, 1-100 or a, b, c", symbol = "dice" } } end
        local sum, thrown = more, {}
        for i = 1, count do
            thrown[i] = math.random(sides)
            sum = sum + thrown[i]
        end
        return { answer(tostring(sum), count .. "d" .. sides .. (count > 1 and ": " .. table.concat(thrown, ", ") or "") .. (more ~= 0 and " and " .. more or "")) }
    end)
