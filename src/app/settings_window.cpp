#include "app/settings_window.h"

#include "app/keys.h"
#include "platform/windows_actions.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"

#include <algorithm>
#include <filesystem>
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

constexpr std::pair<const char*, std::string_view> highlights[] = {{"Gray", ""}, {"Blue", "#0a84ff"},
    {"Purple", "#bf5af2"}, {"Pink", "#ff375f"}, {"Orange", "#ff9f0a"}, {"Green", "#30d158"}};
constexpr std::pair<const char*, std::string_view> tints[] = {{"None", ""}, {"Blue", "#2860d0"}, {"Purple", "#7040c0"},
    {"Pink", "#c04080"}, {"Red", "#b03030"}, {"Orange", "#c07020"}, {"Green", "#308050"}, {"Black", "#000000"}};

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
    if (!recording.get())
        return false;
    const std::string shortcut = shortcutOf(press);
    if (press.key == KeyEquivalent::Escape || parseHotkey(shortcut)) {
        if (press.key != KeyEquivalent::Escape)
            props.model->choose("hotkey", shortcut);
        stopRecording();
    }
    return true;
}

void SettingsWindow::stopRecording() {
    if (!recording.get())
        return;
    recording = false;
    props.model->listen(true);
}

void SettingsWindow::general() {
    PanelModel* model = props.model;
    const Config& config = model->config();
    Section("Opening", [&] {
        LabeledContent(
            [&] {
                Button(recording.get() ? std::string("Press the keys…") : shownShortcut(config.hotkey),
                    [this, model] {
                        recording = !recording.get();
                        recorder = recording.get();
                        // The shortcut itself would open the panel.
                        model->listen(!recording.get());
                    })
                    .focusable()
                    .focused(recorder)
                    .onKeyPress(KeyPress::Phases::Down, [this](const KeyPress& press) {
                        return record(press) ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
                    });
            },
            [&] {
                Text("Shortcut");
                if (!model->shortcutProblem().empty())
                    Text(model->shortcutProblem());
            })
            .disabled(config.written.contains("hotkey"));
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
        Picker("Tint", choice(model, "tint", [](const Config& now) { return now.tint; }),
            [&] {
                for (const auto& [name, color] : tints)
                    Text(name).tag(std::string(color));
                if (!std::ranges::contains(
                        tints, std::string_view(config.tint), &std::pair<const char*, std::string_view>::second))
                    Text(config.tint).tag(config.tint);
            })
            .pickerStyle(PickerStyle::Menu)
            .disabled(config.written.contains("tint") || config.glass == GlassSetting::none);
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
        Picker("Selected row", choice(model, "highlight", [](const Config& now) { return now.highlight; }),
            [&] {
                for (const auto& [name, color] : highlights)
                    Text(name).tag(std::string(color));
                if (!std::ranges::contains(highlights, std::string_view(config.highlight),
                        &std::pair<const char*, std::string_view>::second))
                    Text(config.highlight).tag(config.highlight);
            })
            .pickerStyle(PickerStyle::Menu)
            .disabled(config.written.contains("highlight"));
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
            [] {
                Text("Preview");
                Text("Beside the results from the start. F1 shows and hides it.");
            })
            .disabled(config.written.contains("preview"));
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
                Label("Aliases", {.systemImage = "tag"}).tag(Page::aliases);
                Label("Extensions", {.systemImage = "puzzlepiece.extension"}).tag(Page::extensions);
            }).navigationSplitViewColumnWidth(200);
        },
        [&] {
            Form([&] {
                switch (page.get()) {
                case Page::general: general(); break;
                case Page::look: look(); break;
                case Page::aliases: aliases(); break;
                case Page::extensions: extensions(); break;
                }
            })
                .formStyle(FormStyle::Grouped);
        })
        .navigationTitle(page.get() == Page::general   ? "General"
                         : page.get() == Page::look    ? "Appearance"
                         : page.get() == Page::aliases ? "Aliases"
                                                       : "Extensions")
        // As in System Settings: four pages need no button that hides them.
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
