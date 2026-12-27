-- Convert currencies and crypto: "100 usd to eur", "cc 5 btc sek". Rates from [Frankfurter](https://frankfurter.dev) and [CoinGecko](https://www.coingecko.com).
--
-- "100 usd to eur" and "5 btc to usd" work as they are. "cc 5 btc" is for the currencies of the settings, "cc" alone shows prices.
-- Currencies are the European Central Bank's, fetched once a day when they are asked for; the 250 largest coins every 5 minutes.

local names = {
    ["$"] = "USD", ["€"] = "EUR", ["£"] = "GBP", ["¥"] = "JPY", dollar = "USD", dollars = "USD", euro = "EUR", euros = "EUR",
    pound = "GBP", pounds = "GBP", yen = "JPY", kr = "DKK", bitcoin = "BTC", bitcoins = "BTC", ethereum = "ETH", solana = "SOL",
    monero = "XMR", dogecoin = "DOGE", litecoin = "LTC",
}
local money, common = {}, {}
for code in ("AUD BRL CAD CHF CNY CZK DKK EUR GBP HKD HUF IDR ILS INR ISK JPY KRW MXN MYR NOK NZD PHP PLN RON SEK SGD THB TRY USD ZAR")
    :gmatch("%a+") do money[code] = true end
-- Those that count without "cc"; others could be words or units.
for code in ("BTC ETH SOL XMR XRP ADA DOGE LTC DOT LINK AVAX BNB TRX TON USDT USDC DAI XLM BCH ATOM UNI AAVE SHIB PEPE SUI"):gmatch("%a+") do
    common[code] = true
end

local function code(text) return text and (names[text:lower()] or text:upper()) end

local favorites = glint.option("to", { title = "Into", default = { "EUR", "USD", "GBP", "DKK", "SEK", "NOK", "JPY" } })
local shown = glint.option("coins", { title = "Coins", about = "Shown by \"cc\" alone", default = { "BTC", "ETH", "SOL", "XMR" } })

local function rates()
    local saved = glint.load()
    if saved and os.time() - saved.time < 86400 then return saved end
    local answer, problem = glint.fetch("https://api.frankfurter.dev/v1/latest?base=EUR")
    local fresh = answer and answer.ok and glint.decode(answer.body)
    if not fresh then return saved, problem or "The rates could not be fetched" end
    fresh.rates.EUR = 1
    saved = { time = os.time(), date = fresh.date, rates = fresh.rates }
    glint.save(saved)
    return saved
end

local kept
local function coins()
    if kept and os.time() - kept.time < 300 then return kept.coins end
    local answer, problem = glint.fetch("https://api.coingecko.com/api/v3/coins/markets?vs_currency=eur&per_page=250&price_change_percentage=7d")
    local list = answer and answer.ok and glint.decode(answer.body)
    if not list then
        return kept and kept.coins, answer and answer.status == 429 and "coingecko.com was asked too often; try again in a minute"
            or problem or "coingecko.com did not answer"
    end
    kept = { time = os.time(), coins = {} }
    for _, coin in ipairs(list) do
        local symbol = tostring(coin.symbol):upper()
        -- Several can have the same; the largest comes first.
        if not kept.coins[symbol] and tonumber(coin.current_price) and coin.current_price > 0 then kept.coins[symbol] = coin end
    end
    return kept.coins
end

-- "1234567.89" as "1,234,567.89"
local function grouped(number)
    local whole, rest = number:match("^(%d+)(.*)$")
    if not whole or rest:find("e") then return number end
    return whole:reverse():gsub("(%d%d%d)", "%1,"):reverse():gsub("^,", "") .. rest
end

local function trouble(text) return { { title = "No answer", subtitle = text, symbol = "exclamationmark.triangle" } } end

local function convert(amount, from, targets)
    local table, problem = rates()
    if not table then return trouble(problem) end
    local all = {}
    local crypto = not money[from]
    for _, to in ipairs(targets) do crypto = crypto or not money[to] end
    if crypto then
        all, problem = coins()
        if not all then return trouble(problem) end
    end
    -- How many of it one euro buys.
    local function rate(name)
        return money[name] and table.rates[name] or all[name] and 1 / all[name].current_price
    end
    if not rate(from) then return { { title = "\"" .. from .. "\" is not known", symbol = "dollarsign.circle" } } end
    local rows = {}
    for _, to in ipairs(targets) do
        if to ~= from and rate(to) then
            local value = amount / rate(from) * rate(to)
            local number = (value < 0.1 and "%.4g" or money[to] and "%.2f" or "%.6g"):format(value)
            local coin = all[from] or all[to]
            local change = coin and tonumber(coin.price_change_percentage_24h)
            rows[#rows + 1] = {
                title = grouped(number) .. " " .. to,
                subtitle = ("%.10g %s"):format(amount, coin and all[from] and coin.name or from) .. (coin and "" or ", rate of " .. table.date),
                icon = coin and coin.image, symbol = coin and "bitcoinsign.circle" or "dollarsign.circle",
                accessory = change and ("%+.1f %% day"):format(change) or nil,
                actionTitle = "Copy", action = function() glint.copy(number) end,
                actions = coin and { { title = "Open on coingecko.com", symbol = "globe",
                    action = function() glint.open("https://www.coingecko.com/en/coins/" .. coin.id) end } } or nil,
            }
        end
    end
    return rows
end

-- The amount, from what, and into what if that is said.
local function parse(text)
    local sign, amount, rest = text:match("^%s*([$€£¥\194\165\163\226\130\172]*)%s*([%d.,]+)%s*(.*)$")
    if not amount then return end
    -- "1,5" and "1.5" are the same, "1,000" is a thousand.
    amount = tonumber((amount:gsub(",(%d%d%d)", "%1"):gsub(",", ".")))
    if not amount then return end
    if sign ~= "" then rest = sign .. " " .. rest end
    local from, to = rest:match("^(%S+)%s+[tT][oO]%s+(%S+)%s*$")
    if not from then from, to = rest:match("^(%S+)%s+[iI][nN]%s+(%S+)%s*$") end
    if not from then from, to = rest:match("^(%S+)%s+(%S+)%s*$") end
    return amount, code(from or rest:match("^(%S+)%s*$")), code(to)
end

glint.query(function(query)
    local amount, from, to = parse(query)
    if amount and from and to and (money[from] or common[from]) and (money[to] or common[to]) then return convert(amount, from, { to }) end
end)

glint.command("cc", { title = "Convert Currency", subtitle = "cc 100 usd, cc 5 btc sek, or just: 100 usd to eur", symbol = "dollarsign.circle",
    words = "money exchange rate crypto bitcoin coin price" }, function(query)
    if query == "" then
        local rows = {}
        for _, coin in ipairs(shown) do
            for _, row in ipairs(convert(1, code(coin), { code(favorites[1] or "EUR") })) do rows[#rows + 1] = row end
        end
        return rows
    end
    local amount, from, to = parse(query)
    if not amount then
        amount, from, to = parse("1 " .. query)
    end
    if not from then return end
    -- A coin's name is typed letter by letter.
    if not money[from] or to and not money[to] then glint.wait(0.25) end
    if to and #to < 3 then to = nil end
    return convert(amount, from, to and { to } or favorites)
end)
