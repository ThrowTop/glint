#include "core/store.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

namespace launcher {
namespace {

constexpr std::string_view indexHeader = "launcher index 2";
constexpr std::string_view historyHeader = "launcher history 1";
constexpr std::string_view choicesHeader = "launcher settings 1";
constexpr std::string_view pinsHeader = "launcher pins 1";

std::string field(std::string_view text) {
    std::string result(text);
    std::ranges::replace_if(result, [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
    return result;
}

// Calls line with the fields of every line after the header; false when anything is not as written by save.
template <size_t Fields, class Line>
bool load(const std::filesystem::path& file, std::string_view header, Line line) {
    const std::optional<std::string> content = readFile(file);
    if (!content)
        return false;
    std::string_view rest = *content;
    const auto nextLine = [&rest](std::string_view& text) {
        const size_t end = rest.find('\n');
        if (end == std::string_view::npos)
            return false;
        text = rest.substr(0, end);
        rest.remove_prefix(end + 1);
        return true;
    };
    std::string_view text;
    if (!nextLine(text) || text != header)
        return false;
    while (nextLine(text)) {
        std::array<std::string_view, Fields> fields;
        for (size_t i = 0; i < Fields; ++i) {
            const size_t end = text.find('\t');
            if ((end == std::string_view::npos) != (i == Fields - 1))
                return false;
            fields[i] = text.substr(0, end);
            text.remove_prefix(i == Fields - 1 ? 0 : end + 1);
        }
        if (!line(fields))
            return false;
    }
    return rest.empty();
}

template <class Number> bool parse(std::string_view text, Number& number) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size();
}

// A query as its code points, because it is kept folded and only ever compared.
std::string writeLetters(std::u32string_view query) {
    std::string text;
    for (const char32_t letter : query)
        std::format_to(std::back_inserter(text), "{}{}", text.empty() ? "" : " ", static_cast<uint32_t>(letter));
    return text;
}

bool parseLetters(std::string_view text, std::u32string& query) {
    while (!text.empty()) {
        const size_t end = std::min(text.find(' '), text.size());
        uint32_t letter = 0;
        if (!parse(text.substr(0, end), letter))
            return false;
        query.push_back(letter);
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return true;
}

} // namespace

bool replaceFile(const std::filesystem::path& file, std::string_view content) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::filesystem::path temporary = file;
    temporary += ".new";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(content.data(), static_cast<std::streamsize>(content.size()));
        stream.close();
        if (!stream)
            return false;
    }
    std::filesystem::rename(temporary, file, error);
    return !error;
}

std::optional<std::string> readFile(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

std::optional<std::vector<Item>> loadIndex(const std::filesystem::path& file) {
    std::vector<Item> items;
    const bool loaded = load<7>(file, indexHeader, [&items](const std::array<std::string_view, 7>& fields) {
        int kind = 0;
        if (!parse(fields[0], kind) || kind < 0 || kind > static_cast<int>(ItemKind::setting))
            return false;
        items.push_back({std::string(fields[1]), std::string(fields[2]), std::string(fields[3]), std::string(fields[4]),
            static_cast<ItemKind>(kind), fields[5] == "1", std::string(fields[6]), {}});
        return true;
    });
    return loaded ? std::optional(std::move(items)) : std::nullopt;
}

bool saveIndex(const std::filesystem::path& file, const std::vector<Item>& items) {
    std::string content = std::format("{}\n", indexHeader);
    for (const Item& item : items) {
        std::format_to(std::back_inserter(content), "{}\t{}\t{}\t{}\t{}\t{}\t{}\n", static_cast<int>(item.kind),
            field(item.id), field(item.title), field(item.keywords), field(item.path), item.elevates ? 1 : 0,
            field(item.version));
    }
    return replaceFile(file, content);
}

std::optional<History> loadHistory(const std::filesystem::path& file) {
    History history;
    const bool loaded = load<4>(file, historyHeader, [&history](const std::array<std::string_view, 4>& fields) {
        History::Record record;
        if (!parse(fields[0], record.last) || !parse(fields[1], record.weight) || !(record.weight >= 0))
            return false;
        if (!parseLetters(fields[2], record.query))
            return false;
        record.item = fields[3];
        history.records.push_back(std::move(record));
        return true;
    });
    return loaded ? std::optional(std::move(history)) : std::nullopt;
}

bool saveHistory(const std::filesystem::path& file, const History& history) {
    std::string content = std::format("{}\n", historyHeader);
    for (const History::Record& record : history.records) {
        std::format_to(std::back_inserter(content), "{}\t{}\t{}\t{}\n", record.last, record.weight,
            writeLetters(record.query), field(record.item));
    }
    return replaceFile(file, content);
}

std::optional<Pins> loadPins(const std::filesystem::path& file) {
    Pins pins;
    const bool loaded = load<2>(file, pinsHeader, [&pins](const std::array<std::string_view, 2>& fields) {
        Pins::Record record;
        if (!parseLetters(fields[0], record.query))
            return false;
        record.item = fields[1];
        pins.records.push_back(std::move(record));
        return true;
    });
    return loaded ? std::optional(std::move(pins)) : std::nullopt;
}

bool savePins(const std::filesystem::path& file, const Pins& pins) {
    std::string content = std::format("{}\n", pinsHeader);
    for (const Pins::Record& record : pins.records)
        std::format_to(std::back_inserter(content), "{}\t{}\n", writeLetters(record.query), field(record.item));
    return replaceFile(file, content);
}

std::optional<Choices> loadChoices(const std::filesystem::path& file) {
    Choices choices;
    const bool loaded = load<2>(file, choicesHeader, [&choices](const std::array<std::string_view, 2>& fields) {
        choices.emplace(fields[0], fields[1]);
        return true;
    });
    return loaded ? std::optional(std::move(choices)) : std::nullopt;
}

bool saveChoices(const std::filesystem::path& file, const Choices& choices) {
    std::string content = std::format("{}\n", choicesHeader);
    for (const auto& [name, value] : choices)
        std::format_to(std::back_inserter(content), "{}\t{}\n", field(name), field(value));
    return replaceFile(file, content);
}

} // namespace launcher
