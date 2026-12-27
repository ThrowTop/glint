-- Convert currencies: "100 usd to eur". Rates from [Frankfurter](https://frankfurter.dev).
--
-- "100 usd to eur", or "cc 100 usd" for the currencies of the settings. The rates are the European Central Bank's, from
-- frankfurter.dev, fetched once a day when they are asked for.

local names = {
    ["$"] = "USD", ["€"] = "EUR", ["£"] = "GBP", ["¥"] = "JPY", dollar = "USD", dollars = "USD", euro = "EUR", euros = "EUR",
    pound = "GBP", pounds = "GBP", yen = "JPY", kr = "DKK",
}
local known = {}
for code in ("AUD BRL CAD CHF CNY CZK DKK EUR GBP HKD HUF IDR ILS INR ISK JPY KRW MXN MYR NOK NZD PHP PLN RON SEK SGD THB TRY USD ZAR")
    :gmatch("%a+") do
    known[code] = true
end

local function code(text)
    text = text and (names[text:lower()] or text:upper())
    return known[text] and text
end

local function rates()
    local saved = glint.load()
    if saved and os.time() - saved.time < 86400 then return saved end
    local answer, problem = glint.fetch("https://api.frankfurter.dev/v1/latest?base=EUR")
    local fresh = answer and answer.ok and glint.decode(answer.body)
    if not fresh then
        return saved, problem or "The rates could not be fetched"
    end
    fresh.rates.EUR = 1
    saved = { time = os.time(), date = fresh.date, rates = fresh.rates }
    glint.save(saved)
    return saved
end

local function convert(amount, from, targets)
    local table, problem = rates()
    if not table then return { { title = problem, symbol = "wifi" } } end
    local rows = {}
    for _, to in ipairs(targets) do
        if to ~= from and table.rates[to] and table.rates[from] then
            local value = amount / table.rates[from] * table.rates[to]
            local number = ("%.2f"):format(value)
            if value < 0.1 then number = ("%.4g"):format(value) end
            rows[#rows + 1] = {
                title = number .. " " .. to,
                subtitle = ("%g %s, rate of %s"):format(amount, from, table.date),
                symbol = "dollarsign.circle",
                actionTitle = "Copy",
                action = function() glint.copy(number) end,
            }
        end
    end
    return rows
end

local function parse(text)
    local sign, amount, rest = text:match("^%s*([$€£¥\194\165\163\226\130\172]*)%s*([%d.,]+)%s*(.*)$")
    if not amount then return end
    -- "1,5" and "1.5" are the same, "1,000" is a thousand.
    amount = amount:gsub(",(%d%d%d)", "%1"):gsub(",", ".")
    amount = tonumber(amount)
    if not amount then return end
    if sign ~= "" then rest = sign .. " " .. rest end
    local from, to = rest:match("^(%S+)%s+[tT][oO]%s+(%S+)$")
    if not from then from, to = rest:match("^(%S+)%s+[iI][nN]%s+(%S+)$") end
    if not from then from, to = rest:match("^(%S+)%s+(%S+)$") end
    return amount, code(from or rest:match("^(%S+)%s*$")), to and code(to), to ~= nil
end

local favorites = glint.option("to", { title = "Into", default = { "EUR", "USD", "GBP", "DKK", "SEK", "NOK", "JPY" } })

glint.query(function(query)
    local amount, from, to = parse(query)
    if amount and from and to then return convert(amount, from, { to }) end
end)

local about = { title = "Convert Currency", subtitle = "cc 100 usd, or just: 100 usd to eur", symbol = "dollarsign.circle",
    words = "money exchange rate" }
glint.command("cc", about, function(query)
    local amount, from, to, wanted = parse(query)
    if not amount then
        from = code(query)
        amount = from and 1
    end
    if from and (to or not wanted) then return convert(amount, from, to and { to } or favorites) end
end)
