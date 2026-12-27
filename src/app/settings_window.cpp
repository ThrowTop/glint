#include "app/settings_window.h"

#include "app/colors.h"
#include "app/keys.h"
#include "core/hotkey.h"
#include "platform/windows_actions.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <string>
#include <utility>
#include <vector>

using namespace aui;

namespace launcher {
namespace {

// A setting by its name in config.lua, as text.
Binding<std::string> choice(PanelModel* model, const char* name, std::string (*read)(const Config&)) {
    return Binding<std::string>([model, read] { return read(model->config()); },
        [model, name](std::string value) { model->choose(name, std::move(value)); });
}

const std::vector<std::string>& fontFamilies() {
    static const std::vector<std::string> families = NSFontManager::shared().availableFontFamilies();
    return families;
}

std::string lower(std::string text) {
    for (char& letter : text) {
        if (letter >= 'A' && letter <= 'Z')
            letter += 'a' - 'A';
    }
    return text;
}

} // namespace

bool SettingsWindow::record(const KeyPress& press) {
    PanelModel* model = props.model;
    const Recording key = recording.get();
    if (key.place.empty())
        return false;
    const std::string shortcut = shortcutOf(press);
    const bool everywhere = key.place != "key:";
    if (shortcut == "escape") {
        stopRecording();
    } else if (shortcut == "backspace" && key.place != "hotkey") {
        model->rebind(key.place, key.before, "", key.use);
        stopRecording();
    } else if (everywhere ? parseHotkey(shortcut).has_value() : !panelShortcut(shortcut).empty()) {
        if (key.place == "hotkey") {
            model->choose("hotkey", shortcut);
        } else {
            const Session& session = model->session();
            std::string before;
            for (const Session::Key& other : everywhere ? session.globalKeys() : session.panelKeys()) {
                if (other.shortcut == shortcut && other.use != key.use)
                    before = session.titleOf(other.use);
            }
            replaced = before.empty() ? "" : std::format("{} did \"{}\" before.", shownShortcut(shortcut), before);
            model->rebind(key.place, key.before, shortcut, key.use);
            if (key.before.empty())
                newUse = "";
        }
        stopRecording();
    }
    return true;
}

void SettingsWindow::stopRecording() {
    if (recording.get().place.empty())
        return;
    recording = Recording();
    props.model->listen(true);
}

// Shows a key; a click waits for another one.
void SettingsWindow::keyButton(const Recording& key, const std::string& title) {
    PanelModel* model = props.model;
    const bool waits = recording.get() == key;
    Button(waits ? std::string("Press the keys…") : title,
        [this, model, key, waits] {
            recording = waits ? Recording() : key;
            recorder = waits ? "" : key.id();
            // The shortcut itself would do what it is for.
            model->listen(waits);
        })
        .focusable()
        .focused(recorder, key.id())
        .onKeyPress(KeyPress::Phases::Down,
            [this](const KeyPress& press) {
                return record(press) ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
            })
        .disabled(model->config().written.contains(key.place + key.before));
}

void SettingsWindow::general() {
    PanelModel* model = props.model;
    const Config& config = model->config();
    Section("Opening", [&] {
        LabeledContent([&] { keyButton({.place = "hotkey"}, shownShortcut(config.hotkey)); },
            [&] {
                Text("Shortcut");
                if (!model->shortcutProblem().empty())
                    Text(model->shortcutProblem());
            });
        Picker("Open on",
            choice(model, "display", [](const Config& now) -> std::string { return nameOf(now.display); }),
            [] {
                Text("Main display").tag(std::string("main"));
                Text("Display with the pointer").tag(std::string("pointer"));
                Text("Display with the active window").tag(std::string("active"));
            })
            .disabled(config.written.contains("display"));
        Toggle("Open at login", Binding<bool>([] { return startsWithWindows(); },
                                    [model](bool starts) {
                                        setStartsWithWindows(starts);
                                        model->redraw();
                                    }));
    });
    Section("Data", [&] {
        LabeledContent([&] { Button("Choose…", [this] { choosingFolder = true; }); },
            [&] {
                Text("Folder");
                Text(toUtf8(std::filesystem::path(model->folders().data).make_preferred().wstring()));
                if (!folderProblem.get().empty())
                    Text(folderProblem.get());
            });
        LabeledContent(
            [&] {
                Button("Open",
                    [model] {
                        openInEditor(model->config().editor, {toUtf8((model->folders().data / L"config.lua").wstring())});
                    });
            },
            [] {
                Text("config.lua");
                Text("Aliases and everything here, as Lua. What it says cannot be changed here.");
            });
        LabeledContent(
            [&] {
                Button("Export…", [this, model] { model->exportData([this](std::string result) { exported = result; }); });
            },
            [&] {
                Text("Everything as one file");
                Text(exported.get().empty() ? "Settings, extensions and history as a zip. Unpacked, it can be chosen as the folder."
                                            : exported.get());
            });
    });
}

// A choice among some numbers, and the one from the file.
static void numbers(PanelModel* model, const char* title, const char* name, int now, std::vector<int> choices) {
    if (!std::ranges::contains(choices, now)) {
        choices.push_back(now);
        std::ranges::sort(choices);
    }
    Picker(title,
        Binding<std::string>([now] { return std::to_string(now); },
            [model, name](std::string value) { model->choose(name, value); }),
        [&] {
            for (const int each : choices)
                Text(std::to_string(each)).tag(std::to_string(each));
        })
        .pickerStyle(PickerStyle::Menu)
        .disabled(model->config().written.contains(name));
}

namespace {

struct ColorRow {
    const char* title;
    std::string Config::*color;
    const char* name;
    Color usual;
    float strength; // of the first choice, as what is shown before it can be transparent
};
constexpr ColorRow tint{"Glass tint", &Config::tint, "tint", Color::Clear, 0.45f},
    highlight{"Selected row", &Config::highlight, "highlight", Color::Primary.withOpacity(0.12), 0.6f};
constexpr ColorRow withoutGlass[] = {
    {"Text of the selected row", &Config::highlightText, "highlightText", Color::Primary, 1},
    {"Background", &Config::background, "background", Color(NSColor::windowBackgroundColor), 1},
    {"Text", &Config::text, "text", Color::Primary, 1},
    {"Secondary text", &Config::secondaryText, "secondaryText", Color::Secondary, 1},
    {"Border", &Config::border, "border", Color::Clear, 1}};

// A color with its picker and the way back.
void colorRow(PanelModel* model, const ColorRow* row) {
    LabeledContent(row->title, [&] {
        HStack({.spacing = 8}, [&] {
            if (model->chosen(row->name) && !(model->config().*row->color).empty())
                Button("Reset", [model, row] { model->choose(row->name, std::nullopt); });
            ColorPicker(row->title,
                Binding<Color>([model, row] { return colorOf(model->config().*row->color).value_or(row->usual); },
                    [model, row](Color color) {
                        // Escape puts back what was there.
                        if (color == row->usual)
                            return model->chooseSoon(row->name, std::nullopt);
                        if ((model->config().*row->color).empty())
                            color.opacity = std::max(color.opacity, row->strength);
                        model->chooseSoon(row->name, textOf(color));
                    }))
                .labelsHidden();
        });
    }).disabled(model->config().written.contains(row->name));
}

} // namespace

void SettingsWindow::look() {
    PanelModel* model = props.model;
    const Config& config = model->config();
    Section("Look", [&] {
        Picker("Appearance",
            choice(model, "appearance", [](const Config& now) -> std::string { return nameOf(now.appearance); }),
            [] {
                Text("Automatic").tag(std::string("auto"));
                Text("Light").tag(std::string("light"));
                Text("Dark").tag(std::string("dark"));
            })
            .pickerStyle(PickerStyle::Segmented)
            .disabled(config.written.contains("appearance"));
        Toggle(Binding<bool>([on = config.glass != GlassSetting::none] { return on; },
                   [model](bool on) { model->choose("glass", on ? "static" : "none"); }),
            [] {
                Text("Glass");
                Text("Shows the screen behind the panel, as it was on opening.");
            })
            .disabled(config.written.contains("glass"));
        Picker("Font", choice(model, "font", [](const Config& now) { return now.font; }),
            [&] {
                Text("System").tag(std::string());
                for (const std::string& family : fontFamilies())
                    Text(family).tag(family);
                // Fonts are found by some other names too.
                if (!config.font.empty() && !std::ranges::contains(fontFamilies(), config.font))
                    Text(config.font).tag(config.font);
            })
            .pickerStyle(PickerStyle::Menu)
            .disabled(config.written.contains("font"));
    });
    Section("Colors", [&] {
        if (config.glass != GlassSetting::none)
            colorRow(model, &tint);
        colorRow(model, &highlight);
        if (config.glass != GlassSetting::none)
            Text("Without glass the background, the text and the border have colors too.").foregroundStyle(ShapeStyle::Secondary);
        else
            for (const ColorRow& row : withoutGlass)
                colorRow(model, &row);
    });
    Section("Size", [&] {
        Picker("Rows", choice(model, "density", [](const Config& now) -> std::string { return nameOf(now.density); }),
            [] {
                Text("Compact").tag(std::string("compact"));
                Text("Normal").tag(std::string("normal"));
                Text("Large").tag(std::string("large"));
            })
            .pickerStyle(PickerStyle::Segmented)
            .disabled(config.written.contains("density"));
        numbers(model, "Width", "width", config.width, {560, 620, 680, 740, 800, 900, 1000});
        numbers(model, "Corners", "radius", config.radius, {0, 6, 10, 14, 18, 24});
    });
    Section("Results", [&] {
        Picker("Rows at most",
            choice(model, "results", [](const Config& now) { return std::to_string(now.results); }),
            [] {
                for (int rows = 4; rows <= 14; ++rows)
                    Text(std::to_string(rows)).tag(std::to_string(rows));
            })
            .pickerStyle(PickerStyle::Menu)
            .disabled(config.written.contains("results"));
        Toggle(Binding<bool>([on = config.preview] { return on; },
                   [model](bool on) { model->choose("preview", on ? "true" : "false"); }),
            [&] {
                Text("Preview");
                const std::string key = model->keyOf("preview");
                Text("Beside the results from the start." + (key.empty() ? "" : " " + key + " shows and hides it."));
            })
            .disabled(config.written.contains("preview"));
    });
}

// What a use does, with all its keys and a way to add one.
void SettingsWindow::keys(
    const std::string& place, const std::string& use, const std::string& title, const std::string& about) {
    LabeledContent(
        [&] {
            HStack({.spacing = 6}, [&] {
                const Session& session = props.model->session();
                for (const Session::Key& key : place == "key:" ? session.panelKeys() : session.globalKeys()) {
                    if (key.use == use)
                        keyButton({place, key.shortcut, use}, shownShortcut(key.shortcut));
                }
                keyButton({place, "", use}, "+");
            });
        },
        [&] {
            Text(title);
            if (!about.empty())
                Text(about);
        });
}

void SettingsWindow::shortcuts() {
    PanelModel* model = props.model;
    const Session& session = model->session();
    const auto all = [&](const std::string& place, const std::vector<Session::Key>& given, const auto& shown) {
        std::vector<std::string> done;
        for (const Session::Key& key : given) {
            if (!shown(key.use) || std::ranges::contains(done, key.use))
                continue;
            done.push_back(key.use);
            keys(place, key.use, session.titleOf(key.use), key.extension.empty() ? "" : "Extension " + key.extension);
        }
    };
    const auto ofRow = [](const std::string& use) { return use.starts_with("action "); };
    Section("Everywhere in Windows", [&] {
        LabeledContent([&] { keyButton({.place = "hotkey"}, shownShortcut(model->config().hotkey)); },
            [&] {
                Text("Open Glint");
                if (!model->shortcutProblem().empty())
                    Text(model->shortcutProblem());
            });
        all("hotkey:", session.globalKeys(), [](const std::string&) { return true; });
        Text(!replaced.get().empty() ? replaced.get()
                                     : "Click a key and press another one. Backspace takes it away.")
            .foregroundStyle(ShapeStyle::Secondary);
    });
    Section("New", [&] {
        LabeledContent([&] { TextField("Lock, or c ", newUse).frame({.width = 260}); },
            [&] {
                Text("What it does");
                Text(newUse.get().empty() ? "The name of anything Glint finds, or what to type into it."
                     : session.knows(newUse.get()) ? "Does it without opening Glint."
                                                   : "Types this into Glint.");
            });
        Picker("Works", newEverywhere, [] {
            Text("Everywhere").tag(true);
            Text("In Glint").tag(false);
        }).pickerStyle(PickerStyle::Segmented);
        LabeledContent("Key", [&] {
            HStack([&] {
                keyButton({newEverywhere.get() ? "hotkey:" : "key:", "",
                              (session.knows(newUse.get()) ? "run " : "query ") + newUse.get()},
                    "Choose…");
            }).disabled(newUse.get().empty());
        });
    });
    Section("In Glint", [&] {
        for (const PanelCommand& command : panelCommands)
            keys("key:", std::string(command.name), std::string(command.title), "");
        all("key:", session.panelKeys(), [&](const std::string& use) {
            return !ofRow(use) && !std::ranges::contains(panelCommands, std::string_view(use), &PanelCommand::name);
        });
    });
    Section("For the selected row", [&] { all("key:", session.panelKeys(), ofRow); });
    if (std::ranges::any_of(session.choices(),
            [](const auto& choice) { return choice.first.starts_with("key:") || choice.first.starts_with("hotkey:"); }))
        Section("All", [&] {
            LabeledContent("Forget all changes here", [&] { Button("Use the Usual Keys", [model] { model->useUsualKeys(); }); });
        });
}

void SettingsWindow::aliases() {
    PanelModel* model = props.model;
    Section("New", [&] {
        LabeledContent("Alias", [&] { TextField("vs", alias).frame({.width = 300}); });
        LabeledContent("For", [&] { TextField("Program, address or file", target).frame({.width = 300}); });
        LabeledContent("", [&] {
            Button("Add", [this, model] {
                model->choose("alias:" + alias.get(), target.get());
                alias = "";
                target = "";
            }).disabled(alias.get().empty() || target.get().empty());
        });
    });
    Section("Aliases", [&] {
        const std::vector<Alias>& all = model->config().aliases;
        if (all.empty())
            Text("None yet. One is found while it is being typed.").foregroundStyle(ShapeStyle::Secondary);
        for (const Alias& each : all) {
            LabeledContent(
                [&] {
                    // Those of config.lua are changed there.
                    if (model->chosen("alias:" + each.text))
                        Button("Remove", [model, name = "alias:" + each.text] { model->choose(name, std::nullopt); });
                    else
                        Text("config.lua").foregroundStyle(ShapeStyle::Secondary);
                },
                [&] {
                    Text(each.text);
                    Text(each.target);
                });
        }
    });
    Section("Flow Launcher", [&] {
        LabeledContent([&] { Button("Import", [this, model] { imported = model->importFlow(); }); },
            [&] {
                Text("Take over its settings");
                Text(imported.get().empty() ? "Shortcuts, the font and programs kept on top." : imported.get());
            });
    });
}

void SettingsWindow::extensions() {
    PanelModel* model = props.model;
    const std::vector<Session::ExtensionInfo>& all = model->extensions();
    const std::string words = lower(wanted.get());
    const auto shown = [&](const Session::ExtensionInfo& extension, bool own) {
        return extension.own == own && (words.empty() || lower(extension.name + " " + extension.keywords + " " + extension.about).contains(words));
    };
    const auto toggles = [&](bool own) {
        struct Found {
            std::string id;
            size_t index;
        };
        std::vector<Found> found;
        for (size_t i = 0; i < all.size(); ++i) {
            if (shown(all[i], own))
                found.push_back({all[i].name, i});
        }
        ForEach(found, [&](const Found& each) {
            const size_t index = each.index;
            const Session::ExtensionInfo& extension = all[index];
            Toggle(Binding<bool>([model, index] { return model->extensionOn(index); },
                       [model, index](bool on) { model->turnExtension(index, on); }),
                [&] {
                    Text(extension.keywords.empty() ? extension.name : extension.name + " (" + extension.keywords + ")");
                    if (!extension.about.empty())
                        Text(extension.about);
                })
                .disabled(model->config().written.contains("extension:" + extension.name));
        });
    };
    const auto any = [&](bool own) { return std::ranges::any_of(all, [&](const auto& each) { return shown(each, own); }); };
    if (words.empty() || any(true)) {
        Section("Your own", [&] {
            toggles(true);
            if (!words.empty())
                return;
            LabeledContent(
                [&] {
                    Button("Open Folder", [model] {
                        const std::filesystem::path folder = model->folders().data / L"extensions";
                        std::error_code error;
                        std::filesystem::create_directories(folder, error);
                        openItem(toUtf8(folder.wstring()), OpenMode::normal);
                    });
                },
                [] {
                    Text("A folder with an init.lua");
                    Text("One with the name of an extension below replaces it. \"ext new name\" in Glint begins one.");
                });
        });
    }
    if (any(false))
        Section("Extensions", [&] { toggles(false); });
    else if (!words.empty() && !any(true))
        Section("Extensions", [] { Text("None has these words.").foregroundStyle(ShapeStyle::Secondary); });
}

void SettingsWindow::body() {
    PanelModel* model = props.model;
    NavigationSplitView(
        [&] {
            List(page, [] {
                Label("General", {.systemImage = "gearshape"}).tag(Page::general);
                Label("Appearance", {.systemImage = "paintbrush"}).tag(Page::look);
                Label("Shortcuts", {.systemImage = "keyboard"}).tag(Page::shortcuts);
                Label("Aliases", {.systemImage = "tag"}).tag(Page::aliases);
                Label("Extensions", {.systemImage = "puzzlepiece.extension"}).tag(Page::extensions);
            }).navigationSplitViewColumnWidth(200);
        },
        [&] {
            Form([&] {
                switch (page.get()) {
                case Page::general: general(); break;
                case Page::look: look(); break;
                case Page::shortcuts: shortcuts(); break;
                case Page::aliases: aliases(); break;
                case Page::extensions: extensions(); break;
                }
            })
                .formStyle(FormStyle::Grouped);
        })
        .navigationTitle(page.get() == Page::general     ? "General"
                         : page.get() == Page::look      ? "Appearance"
                         : page.get() == Page::shortcuts ? "Shortcuts"
                         : page.get() == Page::aliases   ? "Aliases"
                                                         : "Extensions")
        // As in System Settings: so few pages need no button that hides them.
        .toolbar({.removing = ToolbarDefaultItemKind::SidebarToggle})
        .toolbar([this] {
            if (page.get() == Page::extensions)
                ToolbarItem(ToolbarItemPlacement::PrimaryAction, [this] {
                    HStack({.spacing = 6}, [this] {
                        Image({.systemName = "magnifyingglass"}).foregroundStyle(ShapeStyle::Secondary);
                        TextField("Search", wanted).textFieldStyle(TextFieldStyle::Plain);
                        if (!wanted.get().empty())
                            Button([this] { wanted = ""; }, [] {
                                Image({.systemName = "xmark.circle.fill"}).foregroundStyle(ShapeStyle::Secondary);
                            }).buttonStyle(PrimitiveButtonStyle::Plain);
                    })
                        .padding(Edge::Set::Horizontal, 12)
                        .frame({.width = 220, .height = 36})
                        .glassEffect(Glass::Regular, Capsule{});
                });
        })
        .frame({.minWidth = 595, .minHeight = 440})
        .preferredColorScheme(model->appearance())
        .onChange(page.get(), [this](Page, Page) { stopRecording(); })
        .onChange(appearsActive.get(), [this](bool, bool) { stopRecording(); })
        .fileImporter(choosingFolder, {UTType::Folder}, [this, model](const aui::Result<URL>& result) {
            const URL* const folder = result.success();
            if (!folder)
                return;
            const std::filesystem::path before = model->folders().data;
            const auto problem = model->useData(toWide(folder->path()));
            folderProblem = problem ? *problem
                                    : "In use now. The old one is left as it was: " +
                                          toUtf8(std::filesystem::path(before).make_preferred().wstring());
        });
}

} // namespace launcher
