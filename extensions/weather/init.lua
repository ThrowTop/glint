-- Show the weather, from [Open-Meteo](https://open-meteo.com).
--
-- "weather amsterdam", from open-meteo.com.

local place = glint.option("place", { title = "Place", about = "When none is typed" })

local kinds = {
    [0] = { "Clear", "☀️" }, [1] = { "Mostly clear", "🌤️" }, [2] = { "Partly cloudy", "⛅" }, [3] = { "Cloudy", "☁️" },
    [45] = { "Fog", "🌫️" }, [48] = { "Fog", "🌫️" }, [51] = { "Light drizzle", "🌦️" }, [53] = { "Drizzle", "🌦️" },
    [55] = { "Drizzle", "🌧️" }, [61] = { "Light rain", "🌦️" }, [63] = { "Rain", "🌧️" }, [65] = { "Heavy rain", "🌧️" },
    [66] = { "Freezing rain", "🌧️" }, [67] = { "Freezing rain", "🌧️" }, [71] = { "Light snow", "🌨️" }, [73] = { "Snow", "🌨️" },
    [75] = { "Heavy snow", "❄️" }, [77] = { "Snow", "🌨️" }, [80] = { "Showers", "🌦️" }, [81] = { "Showers", "🌧️" },
    [82] = { "Heavy showers", "🌧️" }, [85] = { "Snow showers", "🌨️" }, [86] = { "Snow showers", "🌨️" },
    [95] = { "Thunderstorm", "⛈️" }, [96] = { "Thunderstorm", "⛈️" }, [99] = { "Thunderstorm", "⛈️" },
}

local function degrees(value)
    return ("%d°"):format(math.floor(value + 0.5))
end

local function get(address)
    local answer, problem = glint.fetch(address)
    return answer and answer.ok and glint.decode(answer.body), problem
end

glint.command("weather", { title = "Weather", subtitle = "weather and a place", symbol = "sun.max" }, function(query)
    query = query ~= "" and query or place
    if not query then return { { title = "Where?", subtitle = "weather and a place", symbol = "map" } } end
    glint.wait(0.35)
    local place, problem = get("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" ..
        query:gsub("[^%w]", function(c) return ("%%%02X"):format(c:byte()) end))
    place = place and place.results and place.results[1]
    if not place then return { { title = problem or "No such place", subtitle = query, symbol = "map" } } end
    local data = get(("https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&timezone=auto&forecast_days=7"
        .. "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,relative_humidity_2m"
        .. "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"):format(
        place.latitude, place.longitude))
    if not data then return { { title = "The forecast could not be fetched", symbol = "wifi" } } end
    local now = data.current
    local kind = kinds[now.weather_code] or { "?", "🌡️" }
    local rows = { {
        title = degrees(now.temperature_2m) .. ", " .. kind[1],
        subtitle = ("%s, %s. Feels like %s, wind %.0f km/h, humidity %.0f%%"):format(place.name, place.country or "",
            degrees(now.apparent_temperature), now.wind_speed_10m, now.relative_humidity_2m),
        symbol = kind[2],
    } }
    for i, day in ipairs(data.daily.time) do
        local year, month, date = day:match("(%d+)-(%d+)-(%d+)")
        local kind = kinds[data.daily.weather_code[i]] or { "?", "🌡️" }
        rows[#rows + 1] = {
            title = i == 1 and "Today" or os.date("%A", os.time { year = year, month = month, day = date, hour = 12 }),
            subtitle = ("%s, %.0f%% rain"):format(kind[1], data.daily.precipitation_probability_max[i] or 0),
            symbol = kind[2],
            accessory = degrees(data.daily.temperature_2m_max[i]) .. " / " .. degrees(data.daily.temperature_2m_min[i]),
        }
    end
    return rows
end)
