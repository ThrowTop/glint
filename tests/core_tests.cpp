#include "core/calculator.h"
#include "core/clips.h"
#include "core/shown_path.h"
#include "core/shown_text.h"
#include "core/config.h"
#include "core/emoji_font.h"
#include "core/hotkey.h"
#include "core/icon_store.h"
#include "core/search.h"
#include "core/store.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <string>
#include <string_view>
#include <vector>

using namespace launcher;

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (condition)
        return;
    std::println("FAIL: {}", what);
    ++failures;
}

constexpr int64_t day = 24 * 60 * 60;
constexpr int64_t today = 20000 * day;

Item app(std::string title, std::string keywords = "", ItemKind kind = ItemKind::application) {
    std::string id = "id:" + title;
    return {std::move(id), std::move(title), std::move(keywords), "", kind, false, "", {}};
}

const Search& sample() {
    static const Search search({
        app("Counter-Strike 2"),
        app("Counter-Strike Global Offensive"),
        app("Visual Studio"),
        app("Visual Studio Code", "Code"),
        app("Visual Studio Installer"),
        app("Discord"),
        app("Steam"),
        app("Steam Desktop Authenticator"),
        app("Steam Support Center", "", ItemKind::extra),
        app("Registry Editor", "regedit"),
        app("Remote Desktop Connection", "mstsc"),
        app("7-Zip File Manager", "7zFM"),
        app("NVCleanstall"),
        app("Don't Touch this Button!"),
        app("TrackMania\u00B2 Stadium"),
        app("Uninstall ShareX", "", ItemKind::extra),
        app("ShareX"),
        app("Portal 2"),
        app("Portal Revolution"),
        app("Core Temp"),
        app("Spotify"),
        app("Caf\u00E9 M\u00FCller"),
        app("Sound", "audio playback", ItemKind::control),
        app("Sound", "audio volume", ItemKind::setting),
        app("Night Light", "blue", ItemKind::setting),
        app("Bluetooth", "devices", ItemKind::setting),
        app("Volume Mixer", "audio sound", ItemKind::setting),
    });
    return search;
}

std::vector<std::string> titles(
    std::string_view query, const History& history = {}, const Pins& pins = {}, const Search& search = sample()) {
    std::vector<std::string> result;
    for (const Result& found : search.find(query, history, pins, today, 8))
        result.push_back(found.item->title);
    return result;
}

void expectFirst(std::string_view query, std::string_view title, const History& history = {}) {
    const auto found = titles(query, history);
    expect(!found.empty() && found.front() == title,
        std::format("\"{}\" finds {} first, got {}", query, title, found.empty() ? "nothing" : found.front()));
}

void testMatching() {
    expectFirst("steam", "Steam");
    expectFirst("STEAM", "Steam");
    expectFirst("disc", "Discord");
    expectFirst("code", "Visual Studio Code");
    expectFirst("vsc", "Visual Studio Code");
    expectFirst("vscode", "Visual Studio Code");
    expectFirst("visual studio", "Visual Studio");
    expectFirst("visualstudio", "Visual Studio");
    expectFirst("studio code", "Visual Studio Code");
    expectFirst("code visual", "Visual Studio Code");
    expectFirst("cs2", "Counter-Strike 2");
    expectFirst("csgo", "Counter-Strike Global Offensive");
    expectFirst("counterstrike", "Counter-Strike 2");
    expectFirst("regedit", "Registry Editor");
    expectFirst("mstsc", "Remote Desktop Connection");
    expectFirst("7zip", "7-Zip File Manager");
    expectFirst("cleanstall", "NVCleanstall");
    expectFirst("dont touch", "Don't Touch this Button!");
    expectFirst("trackmania2", "TrackMania\u00B2 Stadium");
    expectFirst("cafe muller", "Caf\u00E9 M\u00FCller");
    expectFirst("caf\u00E9", "Caf\u00E9 M\u00FCller");
    expectFirst("sharex", "ShareX");
    expectFirst("portal", "Portal 2");
    expectFirst("sound", "Sound");
    const auto sounds = sample().find("sound", {}, {}, today, 8);
    expect(sounds.size() > 1 && sounds[0].item->kind == ItemKind::setting && sounds[1].item->kind == ItemKind::control,
        "The Control Panel's comes below the settings page of the same name");
    expectFirst("blue", "Bluetooth");
    expect(titles("blue").size() == 2, "A keyword still finds its page");
    expectFirst("audio mixer", "Volume Mixer");
    expectFirst("cord", "Discord");

    expect(titles("qqq").empty(), "Nonsense finds nothing");
    expect(titles("!?").empty(), "Only punctuation finds nothing");
    expect(titles("steam qqq").empty(), "Every word has to match");
    expect(titles("\xC3").empty(), "Broken UTF-8 is harmless");
}

void testWeak() {
    History history;
    const auto weak = [&](std::string_view query) {
        const auto found = sample().find(query, history, {}, today, 8);
        return !found.empty() && found.front().weak;
    };
    expect(!weak("vscode") && !weak("steam") && !weak("blue") && !weak("audio mixer"), "Beginnings of words are good");
    expect(weak("setam") && weak("cord"), "Mistakes and the middle of a word are not");
    history.choose(fold("cord").letters, "id:Discord", today);
    expect(!weak("cord"), "until they are chosen");
    expect(beginsLike("hando", "handoff.md") && beginsLike("off", "hand-off.md") && beginsLike("plan big", "Big Plan.md") &&
               !beginsLike("off", "handoff.md") && !beginsLike("big off", "Big handoff.md") && !beginsLike("", "a"),
        "What a name begins like");
}

void testTypos() {
    expectFirst("setam", "Steam");
    expectFirst("disocrd", "Discord");
    expectFirst("dicord", "Discord");
    expectFirst("discorrd", "Discord");
    expectFirst("spotfy", "Spotify");
    expectFirst("tseam", "Steam");
    expectFirst("visaul stduio", "Visual Studio");
    expect(titles("dsi").empty(), "Short queries have no mistakes");
    for (const std::string& title : titles("code"))
        expect(title != "Core Temp", "A query that matches is not also taken as mistyped");
}

void testHistory() {
    History history;
    history.choose(fold("vs").letters, "id:Visual Studio Code", today);
    expectFirst("vs", "Visual Studio Code", history);
    expectFirst("v", "Visual Studio Code", history);
    expectFirst("visual studio", "Visual Studio", history);

    history.choose(fold("vs").letters, "id:Visual Studio", today);
    history.choose(fold("vs").letters, "id:Visual Studio", today);
    expectFirst("vs", "Visual Studio", history);

    History older;
    for (int i = 0; i < 3; ++i)
        older.choose(fold("steam").letters, "id:Steam Desktop Authenticator", today - 60 * day);
    expectFirst("steam", "Steam Desktop Authenticator", older);
    older.choose(fold("steam").letters, "id:Steam", today);
    expectFirst("steam", "Steam", older);

    expect(titles("").empty(), "An empty query without a history finds nothing");
    expect(titles("", older) == std::vector<std::string>{"Steam", "Steam Desktop Authenticator"},
        "An empty query gives what was used");
    expect(
        titles("disc", history) == std::vector<std::string>{"Discord"}, "The history adds nothing that does not match");

    older.prune(today + 365 * day);
    expect(older.records.empty(), "A year later nothing counts");
}

void testStore() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "launcher-tests";
    std::filesystem::remove_all(folder);

    const auto indexFile = folder / "index.tsv";
    expect(!loadIndex(indexFile), "A missing index gives nothing");
    expect(saveIndex(indexFile, sample().items()), "The index is saved");
    expect(saveIndex(indexFile, sample().items()), "The index is replaced");
    expect(loadIndex(indexFile) == sample().items(), "The index comes back as it was");

    std::vector<Item> odd = {app("Tab\there\nand line")};
    expect(saveIndex(indexFile, odd), "A title with a tab is saved");
    const auto loaded = loadIndex(indexFile);
    expect(loaded && loaded->size() == 1 && loaded->front().title == "Tab here and line",
        "A tab in a title breaks nothing");

    std::ofstream(indexFile, std::ios::binary | std::ios::trunc) << "launcher index 1\n0\tid\tcut off";
    expect(!loadIndex(indexFile), "A damaged index gives nothing");
    std::ofstream(indexFile, std::ios::binary | std::ios::trunc) << "launcher index 999\n";
    expect(!loadIndex(indexFile), "Another version gives nothing");

    History history;
    history.choose(fold("caf\u00E9 2").letters, "id:Caf\u00E9 M\u00FCller", today);
    history.choose({}, "id:Steam", today);
    history.choose({}, "id:Steam", today + day);
    const auto historyFile = folder / "history.tsv";
    expect(saveHistory(historyFile, history), "The history is saved");
    const auto back = loadHistory(historyFile);
    expect(back && back->records.size() == 2 && back->records[0].query == U"cafe2" && back->records[1].query.empty() &&
               back->records[1].weight == history.records[1].weight && back->records[1].last == today + day,
        "The history comes back as it was");

    Pins pins;
    pins.add(fold("portal").letters, "id:Portal Revolution");
    pins.add({}, "id:Steam");
    expect(savePins(folder / "pins.tsv", pins), "The pins are saved");
    const auto pinsBack = loadPins(folder / "pins.tsv");
    expect(pinsBack && pinsBack->records == pins.records, "The pins come back as they were");

    IconStore icons;
    const IconPixels pixels(size_t(IconStore::size) * IconStore::size * 4, uint8_t(7));
    icons.icons["one"] = {"stamp", std::make_shared<const IconPixels>(pixels)};
    icons.icons["two"] = {"", std::make_shared<const IconPixels>(pixels)};
    const auto iconFile = folder / "icons.bin";
    expect(saveIcons(iconFile, icons), "The icons are saved");
    const IconStore iconsBack = loadIcons(iconFile);
    expect(iconsBack.icons.size() == 2 && iconsBack.find("one") && iconsBack.find("one")->stamp == "stamp" &&
               *iconsBack.find("one")->pixels == pixels,
        "The icons come back as they were");
    std::filesystem::resize_file(iconFile, std::filesystem::file_size(iconFile) - 1);
    expect(loadIcons(iconFile).icons.empty(), "Damaged icons give nothing");

    std::filesystem::remove_all(folder);
}

void testPins() {
    History history;
    history.choose(fold("portal").letters, "id:Portal 2", today);
    Pins pins;
    pins.add(fold("portal").letters, "id:Portal Revolution");
    expect(titles("Portal", history, pins) == std::vector<std::string>{"Portal Revolution", "Portal 2"},
        "A pin is above what was chosen");
    expect(titles("porta", history, pins).front() == "Portal 2", "A pin is only for its query");
    pins.add(fold("portal").letters, "id:Steam");
    expect(titles("portal", history, pins).front() == "Steam", "The latest pin is first, even if it does not match");
    pins.remove(fold("portal").letters, "id:Steam");
    pins.add(fold("portal").letters, "id:gone");
    expect(titles("portal", history, pins).front() == "Portal Revolution", "A pinned item that is gone is left out");
    pins.add({}, "id:Spotify");
    expect(
        titles("", history, pins) == std::vector<std::string>{"Spotify", "Portal 2"}, "An empty query can have pins");
}

void testAliases() {
    std::vector<Item> items = sample().items();
    const auto problems = applyAliases(items,
        {{"vs", "visual studio", ""}, {"steam", "Discord", ""}, {"csfloat", "https://csfloat.com/search", "CSFloat"},
            {"notes", "C:/notes.txt", ""}, {"x", "qqq", ""}});
    expect(problems.size() == 1, "Only the alias of nothing is a problem");
    const Search search(items);
    const auto first = [&](std::string_view query) { return titles(query, {}, {}, search).front(); };
    expect(first("vs") == "Visual Studio", "An alias finds its item");
    expect(first("csf") == "CSFloat", "An alias matches while it is typed");
    expect(first("notes") == "C:/notes.txt", "A file can have an alias");
    expect(first("steam") == "Discord", "An alias in full is above a title");
    expect(first("stea") == "Steam", "An alias in part is not");
}

void testCalculator() {
    const std::pair<std::string_view, std::string_view> sums[] = {{"1+2", "3"}, {"2*(3+4)", "14"}, {"2 + 3 * 4", "14"},
        {"0.1+0.2", "0.3"}, {"2^3^2", "512"}, {"-2^2", "-4"}, {"15% * 80", "12"}, {"10 % 4", "2"}, {"10 mod 4", "2"},
        {"sqrt(16)", "4"}, {"SQRT(16) + 1", "5"}, {"2*pi", "6.28318530718"}, {"(1+2", "3"}, {"1/3", "0.333333333333"},
        {"6 \u00D7 7", "42"}, {"0*-1", "0"}, {"2^40", "1099511627776"}, {"50%", "0.5"}};
    for (const auto& [sum, result] : sums) {
        const auto found = calculate(sum);
        expect(found == result, std::format("{} is {}, got {}", sum, result, found.value_or("nothing")));
    }
    for (const std::string_view text :
        {"", "7", "7-zip", "e", "pi", "1/0", "1+", "()", "steam", "2 3", "excel", "1+2)", "-5", "--"})
        expect(!calculate(text), std::format("\"{}\" is no sum", text));
    expect(!calculate(std::string(100000, '(')), "Many brackets are harmless");
}

void testHotkeys() {
    expect(parseHotkey("Alt + Space") == Hotkey{1, 0x20}, "alt+space");
    expect(parseHotkey("ctrl+shift+k") == Hotkey{6, 'K'}, "ctrl+shift+k");
    expect(parseHotkey("f13") == Hotkey{0, 0x7C}, "f13");
    for (const std::string_view text : {"", "k", "shift+k", "alt", "alt+", "alt+nothing", "f25", "hyper+k"})
        expect(!parseHotkey(text), std::format("\"{}\" is no shortcut", text));
    expect(plainShortcut("Shift + Ctrl+K") == "ctrl+shift+k" && plainShortcut("hyper+k").empty(), "One way to write a shortcut");
    expect(panelShortcut("Esc") == "escape" && panelShortcut("shift+Up") == "shift+up" && panelShortcut("ctrl+,") == "ctrl+," &&
               panelShortcut("k").empty() && panelShortcut("shift+k").empty() && panelShortcut("space").empty(),
        "Keys of the panel are what types nothing");
}

void testClips() {
    const auto clip = [](std::string text, uint64_t bytes = 0) {
        Clip made{.bytes = bytes ? bytes : text.size(), .hash = clipHash(text)};
        made.text = std::move(text);
        return made;
    };
    const auto texts = [](const Clips& clips) {
        std::string all;
        for (const Clip& each : clips.all)
            all += each.text + (each.pinned ? "* " : " ");
        return all;
    };
    const ClipLimits three{.count = 3, .bytes = 100};
    Clips clips;
    clips.add(clip("a"), three);
    const uint64_t b = clips.add(clip("b"), three).id;
    clips.add(clip("c"), three);
    expect(texts(clips) == "c b a ", "The latest is first");
    const Clips::Added again = clips.add(clip("a"), three);
    expect(again.known && again.id == 1 && again.dropped.empty() && texts(clips) == "a c b ", "The same again only moves to the top");
    expect(clips.pin(b, true) && !clips.pin(99, true), "One can be pinned");
    clips.add(clip("d"), three);
    expect(texts(clips) == "d a c b* ", "A pinned one does not count");
    const Clips::Added fifth = clips.add(clip("e"), three);
    expect(texts(clips) == "e d a b* " && fifth.dropped.size() == 1 && fifth.dropped[0].text == "c", "and stays when the oldest goes");
    clips.add(clip("b"), three);
    expect(texts(clips) == "b* e d a ", "Copied again it is still pinned");

    clips.add(clip("large", 99), three);
    expect(texts(clips) == "large b* e ", "The size counts too");
    expect(clips.add(clip("larger", 101), three).id == 0 && texts(clips) == "large b* e ", "What is larger than all may be is not kept");
    clips.pin(b, false);
    expect(clips.add(clip("f"), {.count = 1, .bytes = 100}).dropped.size() == 3 && texts(clips) == "f ", "Smaller limits count at once");

    clips.add(clip("two\nlines\t\u00E9 1 2 3\n"), three);
    clips.add(clip(""), three);
    clips.all[0].kind = ClipKind::picture;
    clips.all[0].apart = true;
    clips.all[1].kind = ClipKind::files;
    clips.pin(clips.all[1].id, true);
    const std::string written = writeClips(clips);
    const auto read = readClips(written);
    const auto old = readClips("launcher clips 1 7\n7 1 0 1 5 9 3 6\n4 \u00D7 4\n3 0 1 0 4 2 1 2\nab\n");
    expect(old && old->all.size() == 2 && old->all[0].kind == ClipKind::picture && old->all[1].kind == ClipKind::text && old->all[1].pinned,
        "What an older version has written is read");
    expect(read && read->all == clips.all && read->last == clips.last, "They are read back as they were");
    expect(readClips(writeClips({})) && !readClips("") && !readClips("launcher clips 9 1\n") && !readClips(written + "x"),
        "Anything else is not read");
    for (size_t length = 0; length < written.size(); ++length) {
        const auto part = readClips(written.substr(0, length));
        expect(!part || part->all.size() < clips.all.size(), "nor half of one");
    }

    expect(clips.clear().size() == 2 && clips.all.size() == 1 && clips.all[0].pinned, "Clearing leaves the pinned ones");
    const uint64_t left = clips.all[0].id;
    expect(clips.remove(left).has_value() && !clips.remove(left) && clips.all.empty(), "One can be removed");
    expect(clips.add(clip("new"), three).id > left, "A number is used once");
}

// Typing waits for the search, so a query over far more items than Windows has must stay well inside one picture.
void testSpeed() {
    std::vector<Item> many;
    for (int i = 0; i < 100; ++i) {
        for (const Item& item : sample().items()) {
            many.push_back(item);
            many.back().id += std::to_string(i);
        }
    }
    const Search search(std::move(many));
    for (const std::string_view query : {"s", "visual studio code", "visaul stduio cdoe"}) {
        // The fastest of some: other programs can be busy too.
        double took = 1e9;
        for (int i = 0; i < 5; ++i) {
            const auto start = std::chrono::steady_clock::now();
            search.find(query, {}, {}, today, 8);
            took = std::min(took, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::println("\"{}\" over {} items: {:.2f} ms", query, search.items().size(), took);
        expect(took < 50, "A search is fast");
    }
}

} // namespace

void testShownText() {
    expect(shownText("one", 3) == "one", "A line stays as it is");
    expect(shownText("\r\n \r\n    if x {\r\n\ty();\r\n    }\r\n\r\n", 3) == "if x {\ny();\n}", "Blank lines around it and its indentation go");
    expect(shownText("  a\n\n    b", 3) == "a\n\n  b", "What lies within stays");
    expect(shownText("1\n2\n3\n4\n5", 3) == "1\n2\n3\n4", "One line more shows that there are more");
    expect(shownText(" \n\t ", 3).empty(), "Only blanks are nothing");
    expect(shownText("a" + std::string(799, 'b').append("\xC3\xA4"), 1).size() == 800, "A long line is cut");
    expect(shownText("a" + std::string(798, 'b').append("\xC3\xA4 c"), 1).size() == 799, "but not within a letter");
}

void testShownPath() {
    using Shown = std::vector<std::string>;
    expect(shorterPaths("C:\\custom\\media\\shots\\2026-10\\05_E.png") ==
               Shown{"C:\\custom\\media\\shots…05_E.png", "C:\\custom\\media…05_E.png", "C:\\custom…05_E.png", "C:\\…05_E.png", "…05_E.png", "05_E.png"},
        "A path loses the folders before its last part first");
    expect(shorterPaths("C:\\one.txt") == Shown{"…one.txt", "one.txt"}, "Without folders only the name is left");
    expect(shorterPaths("\\\\server\\share\\a b\\plan.pdf") ==
               Shown{"\\\\server\\share…plan.pdf", "\\\\server…plan.pdf", "…plan.pdf", "plan.pdf"}, "A server stays longest");
    expect(shorterPaths("C:\\a\\b\\last\\") == Shown{"C:\\a…last\\", "C:\\…last\\", "…last\\", "last\\"}, "A slash at the end belongs to the last part");
    expect(shorterPaths("d:/a/b/c.txt") == Shown{"d:/a…c.txt", "d:/…c.txt", "…c.txt", "c.txt"}, "Forward slashes");
    expect(shorterPaths("\"C:\\a\\b.txt\"") == Shown{"\"C:\\…b.txt\"", "\"…b.txt\"", "\"b.txt\""}, "In quotes, as Explorer copies it");
    expect(shorterPaths("C:\\ä\\日本\\ö.txt").front() == "C:\\ä…ö.txt", "Any letters");
    for (const std::string_view other : {"", "C:\\", "C:", "\\\\", "one two", "a\\b\\c", "https://example.org/a/b", "C:\\a\\b.exe \"C:\\c\"",
             "C:\\a\\b\nC:\\a\\c", "// a/b", "6 files · C:\\a\\b"})
        expect(shorterPaths(other).empty(), "Not a path and nothing else");
    expect(shorterPaths("6 files · C:\\a\\b\\c", true) == Shown{"6 files · C:\\a…c", "6 files · C:\\…c", "6 files · …c", "6 files · c"}, "What is before a path stays");
    expect(shorterPaths("1 of 2 not found · 2 files · several folders", true).empty(), "No path after it");
}

// Builds a font of the tables that are read, with a cmap for these characters.
std::string emojiFont(const std::vector<std::string>& tables, uint32_t groups, std::string_view characters) {
    const auto big = [](uint32_t value, int size) {
        std::string bytes;
        while (size--)
            bytes += static_cast<char>(value >> size * 8);
        return bytes;
    };
    const std::string cmap = big(1, 4) + big(0x0003000A, 4) + big(12, 4) + big(12 << 16, 4) + big(0, 4) + big(0, 4) + big(groups, 4) + std::string(characters);
    std::string font = std::string("\0\1\0\0", 4) + big(static_cast<uint32_t>(tables.size()), 2) + std::string(6, '\0');
    const size_t start = 12 + tables.size() * 16;
    for (const std::string& table : tables)
        font += table + big(0, 4) + big(static_cast<uint32_t>(start), 4) + big(table == "cmap" ? static_cast<uint32_t>(cmap.size()) : 4, 4);
    return font + cmap;
}

void testEmojiFont() {
    const auto file = std::filesystem::temp_directory_path() / L"launcher-tests-emoji-\u0416" / "font.ttf";
    const auto read = [&](std::string_view content) {
        replaceFile(file, content);
        return readEmojiFont(file);
    };
    // U+1F600 to U+1F602, then U+2764
    const std::string_view two("\0\1\xF6\0\0\1\xF6\2\0\0\0\1\0\0\x27\x64\0\0\x27\x64\0\0\0\5", 24);
    const std::string good = emojiFont({"CBDT", "CBLC", "cmap", "head"}, 2, two);
    const EmojiFont font = read(good);
    expect(font.problem.empty() && font.characters.size() == 2 && font.has(0x1F600) && font.has(0x1F602) && font.has(0x2764) &&
               !font.has(0x1F603) && !font.has(0x1F5FF) && !font.has(0x20),
        "A font of pictures and its characters");
    expect(read(emojiFont({"COLR", "CPAL", "cmap", "head"}, 2, two)).problem.empty(), "One of shapes");
    expect(read(emojiFont({"cmap", "glyf", "head"}, 2, two)).problem == "This font has no emoji in color.", "A font of letters");
    for (const uint32_t groups : {0u, 3u, 0xFFFFFFFFu})
        expect(!read(emojiFont({"CBDT", "CBLC", "cmap", "head"}, groups, two)).problem.empty(), "More characters than there are, or none");
    expect(!read("").problem.empty() && !read("no font").problem.empty() && !read("ttcf\1\1\1\1\1\1\1\1\xFF\xFF\xFF\xFF....").problem.empty(), "Other files");
    // Whatever is cut off or changed, it is read to an end.
    for (size_t i = 0; i < good.size(); ++i) {
        expect(!read(std::string_view(good).substr(0, i)).problem.empty(), "A file that ends too early");
        std::string changed = good;
        changed[i] = '\xFF';
        read(changed);
    }
    std::filesystem::remove_all(file.parent_path());
    expect(readEmojiFont(file).problem == "This file is not there." && !readEmojiFont(file.parent_path().parent_path()).problem.empty(), "No file");
}

int main() {
    testEmojiFont();
    testShownPath();
    testShownText();
    testMatching();
    testWeak();
    testTypos();
    testHistory();
    testStore();
    testPins();
    testAliases();
    testCalculator();
    testHotkeys();
    testClips();
    testSpeed();
    std::println("{}", failures ? std::format("{} failed", failures) : "All passed");
    return failures ? 1 : 0;
}
