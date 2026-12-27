-- Show crypto prices from [CoinGecko](https://www.coingecko.com): "coin sol", "coin 0.5 btc".
--
-- "coin" shows prices of cryptocurrencies from coingecko.com; "coin sol" finds others. "coin 0.5 btc" counts.

local coins = glint.option("coins", { title = "Coins", default = { "bitcoin", "ethereum", "solana", "monero" } })
local currency = glint.option("currency", { title = "Currency", choices = { { "eur", "Euro" }, { "usd", "Dollar" }, { "gbp", "Pound" } }, default = "eur" })
local kept = {}

local function ask(address)
    if kept[address] and os.time() - kept[address].time < 60 then return kept[address].value end
    local answer, problem = glint.fetch("https://api.coingecko.com/api/v3/" .. address)
    if not answer then return nil, problem end
    if answer.status == 429 then return nil, "coingecko.com was asked too often; try again in a minute" end
    local value = answer.ok and glint.decode(answer.body)
    if value then kept[address] = { time = os.time(), value = value } end
    return value
end

glint.command("coin", { title = "Cryptocurrencies", subtitle = "Prices from coingecko.com", symbol = "bitcoinsign.circle", words = "crypto bitcoin price" },
    function(query)
        local amount, name = query:match("^([%d.]+)%s*(.*)$")
        amount, name = tonumber(amount) or 1, name or query
        local ids = table.concat(coins, ",")
        if name ~= "" then
            glint.wait(0.4)
            local found, problem = ask("search?query=" .. name:gsub("[^%w-]", ""))
            if not found then return { { title = "No answer", subtitle = problem, symbol = "exclamationmark.triangle" } } end
            local all = {}
            for i = 1, math.min(8, #found.coins) do all[i] = found.coins[i].id end
            if #all == 0 then return { { title = "Nothing was found", symbol = "bitcoinsign.circle" } } end
            ids = table.concat(all, ",")
        end
        local prices, problem = ask("coins/markets?vs_currency=" .. currency .. "&ids=" .. ids .. "&price_change_percentage=7d")
        if not prices then return { { title = "No answer", subtitle = problem, symbol = "exclamationmark.triangle" } } end
        local rows = {}
        for i, coin in ipairs(prices) do
            local price = tonumber(coin.current_price) or 0
            local text = ("%." .. (price * amount < 1 and 6 or 2) .. "f"):format(price * amount)
            local day, week = tonumber(coin.price_change_percentage_24h) or 0, tonumber(coin.price_change_percentage_7d_in_currency) or 0
            rows[i] = { title = text .. " " .. currency:upper(), subtitle = (amount ~= 1 and amount .. " " or "") .. coin.name .. "   " .. coin.symbol:upper(), icon = coin.image,
                symbol = "bitcoinsign.circle", accessory = ("%+.1f %% day   %+.1f %% week"):format(day, week), actionTitle = "Copy", action = function() glint.copy(text) end,
                actions = { { title = "Open on coingecko.com", symbol = "globe", action = function() glint.open("https://www.coingecko.com/en/coins/" .. coin.id) end } } }
        end
        return rows
    end)
