#include "app/settings_window.h"

#include "BuildInfo.h"
#include "app/colors.h"
#include "app/keys.h"
#include "app/log_page.h"
#include "app/panel.h"
#include "core/hotkey.h"
#include "platform/windows_actions.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"

#include <algorithm>
#include <cmath>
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

namespace {

struct NumberRow {
    const char* title;
    const char* name;
    int Config::*value;
    int from, to, step; // without steps: every whole number, and no marks
    const char* none = nullptr; // what 0 is called
    const char* unit = "";
};
constexpr NumberRow width{"Width", "width", &Config::width, 480, 1000, 40}, corners{"Corners", "radius", &Config::radius, 0, 24, 2},
    results{"Rows at most", "results", &Config::results, 4, 14, 1},
    blur{"Background blur", "blur", &Config::blur, 0, 100, 5, "Off"},
    position{"Distance from the top", "position", &Config::position, 5, 50, 0, nullptr, "%"};

// A number on a slider that stops at every step. One from the file can lie between them.
void numberRow(PanelModel* model, const NumberRow* row) {
    const int now = model->config().*row->value;
    LabeledContent(row->title, [&] {
        HStack({.spacing = 10}, [&] {
            const Binding<double> value([model, row] { return static_cast<double>(model->config().*row->value); },
                [model, row](double moved) {
                    if (const int whole = static_cast<int>(std::lround(moved)); whole != model->config().*row->value)
                        model->chooseSoon(row->name, std::to_string(whole));
                });
            const ClosedRange<double> range{static_cast<double>(row->from), static_cast<double>(row->to)};
            if (row->step)
                Slider(value, range, row->step).frame({.width = 240});
            else
                Slider(value, range, [](bool) {}).frame({.width = 240});
            Text(row->none && !now ? std::string(row->none) : std::to_string(now) + row->unit)
                .monospacedDigit()
                .foregroundStyle(ShapeStyle::Secondary)
                .frame({.width = 34, .alignment = Alignment::Trailing});
        });
    }).disabled(model->config().written.contains(row->name));
}

} // namespace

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
        numberRow(model, &position);
        Toggle("Open at login", Binding<bool>([] { return startsWithWindows(); },
                                    [model](bool starts) {
                                        setStartsWithWindows(starts);
                                        model->redraw();
                                    }));
    });
    Section("Data", [&] {
        LabeledContent(
            [&] {
                HStack({.spacing = 8}, [&] {
                    Button("Open", [model] { openItem(toUtf8(std::filesystem::path(model->folders().data).make_preferred().wstring()), OpenMode::normal); });
                    Button("Choose…", [this] { choosingFolder = true; });
                });
            },
            [&] {
                Text("Folder");
                Text(toUtf8(std::filesystem::path(model->folders().data).make_preferred().wstring()));
                if (!folderProblem.get().empty())
                    Text(folderProblem.get());
            });
        LabeledContent(
            [&] {
                HStack({.spacing = 8}, [&] {
                    Button("Examples", [model] {
                        openInEditor(model->config().editor, {toUtf8((model->folders().extensions / L"config.example.lua").wstring())});
                    });
                    Button("Open", [model] {
                        openInEditor(model->config().editor, {toUtf8(model->folders().data.wstring()),
                                                                 toUtf8((model->folders().data / L"config.lua").wstring())});
                    });
                });
            },
            [] {
                Text("config.lua");
                Text("Yours to write, as Lua. What it says counts before this window.");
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
    Section("About", [&] {
        LabeledContent([model] {
            HStack({.spacing = 8}, [&] {
                if (model->updateReady().empty())
                    Button("What's New", [model] { model->showWhatsNew(); });
                Button("Copy", [] { copyText("Glint " GLINT_BUILD_TEXT); });
            });
        },
            [] {
                Text("Version " GLINT_VERSION_TEXT);
                Text("Glint " GLINT_COMMIT ", AppleUIKit " GLINT_AUI_COMMIT);
            });
        if (!model->getsUpdates()) {
            LabeledContent("Updates", [] { Text("Only for a copy that was installed").foregroundStyle(ShapeStyle::Secondary); });
            return;
        }
        Toggle(Binding<bool>([on = config.updates] { return on; },
                   [model](bool on) { model->choose("updates", on ? "true" : "false"); }),
            [] {
                Text("Get updates");
                Text("Looks once a day at most, when the panel opens. You choose when to restart.");
            })
            .disabled(config.written.contains("updates"));
        LabeledContent(
            [&] {
                if (model->updateReady().empty())
                    Button("Check Now", [model] { model->lookForUpdate(PanelModel::Asked::inSettings); }).disabled(model->updating.get());
                else
                    HStack({.spacing = 8}, [&] {
                        Button("What's New", [model] { model->showWhatsNew(); });
                        Button("Restart to Update", [model] { model->installUpdate(); });
                    });
            },
            [&] {
                Text(model->updateReady().empty() ? "Newer version" : "Glint " + model->updateReady() + " is ready");
                if (!model->updateSaid.get().empty())
                    Text(model->updateSaid.get());
            });
    });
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

// Every font in its own letters. Choosing leaves the list open, as the sample above shows it at once.
void SettingsWindow::fonts() {
    PanelModel* model = props.model;
    struct Family {
        std::string name;
    };
    const std::string words = lower(wantedFont.get());
    std::vector<Family> found;
    if (words.empty())
        found.push_back({""});
    for (const std::string& family : fontFamilies()) {
        if (lower(family).contains(words))
            found.push_back({family});
    }
    VStack({.spacing = 0}, [&] {
        HStack({.spacing = 6}, [&] {
            Image({.systemName = "magnifyingglass"}).foregroundStyle(ShapeStyle::Secondary);
            TextField("Search", wantedFont).textFieldStyle(TextFieldStyle::Plain).focused(findingFont);
        })
            .padding(12);
        Divider();
        ScrollViewReader([&](ScrollViewProxy scroll) {
            List(choice(model, "font", [](const Config& now) { return now.font; }), [&] {
                ForEach(found, &Family::name, [](const Family& family) {
                    Text(family.name.empty() ? "System" : family.name)
                        .font(family.name.empty() ? Font::system(14) : Font::custom(family.name, 14))
                        .lineLimit(1)
                        .tag(family.name);
                });
            })
                .listStyle(ListStyle::Inset)
                .onAppear([model, scroll] { scroll.scrollTo(model->font(), UnitPoint::Center); });
        });
    })
        .frame({.width = 300, .height = 380})
        .onAppear([this] {
            wantedFont = "";
            findingFont = true;
        });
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
        Toggle("Animations", Binding<bool>([on = config.animations] { return on; },
                                 [model](bool on) { model->choose("animations", on ? "true" : "false"); }))
            .disabled(config.written.contains("animations"));
        if (config.glass == GlassSetting::none)
            numberRow(model, &blur);
        LabeledContent("Font", [&] {
            Button([this] { choosingFont = !choosingFont.get(); },
                [&] {
                    HStack({.spacing = 6}, [&] {
                        Text(config.font.empty() ? "System" : config.font)
                            .font(config.font.empty() ? Font::system(13) : Font::custom(config.font, 13))
                            .lineLimit(1);
                        Image({.systemName = "chevron.right"}).font(Font::system(10, Font::Weight::Semibold));
                    });
                })
                .popover(choosingFont, {.arrowEdges = Edge::Trailing, .excludePresenter = true}, [this] { fonts(); });
        }).disabled(config.written.contains("font"));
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
        numberRow(model, &width);
        numberRow(model, &corners);
    });
    Section("Results", [&] {
        numberRow(model, &results);
    });
    const std::string key = model->keyOf("preview");
    Section("Preview", [&] {
        Picker("Opens", choice(model, "preview", [](const Config& now) -> std::string { return nameOf(now.preview); }),
            [&] {
                Text(key.empty() ? "Never" : "Only with " + key).tag(std::string("key"));
                Text("Automatically").tag(std::string("auto"));
                Text("Always").tag(std::string("always"));
            })
            .pickerStyle(PickerStyle::Segmented)
            .disabled(config.written.contains("preview"));
        if (config.preview == PreviewSetting::automatic) {
            const auto kind = [&](const char* name, bool on, const char* title, const char* about) {
                Toggle(Binding<bool>([on] { return on; }, [model, name](bool now) { model->choose(name, now ? "true" : "false"); }),
                    [&] {
                        Text(title);
                        Text(about);
                    })
                    .disabled(config.written.contains(name));
            };
            kind("previewFiles", config.previewFiles, "Lists of Files", "Such as Find File, downloads and folders.");
            kind("previewText", config.previewText, "Lists with Text or Pictures", "Such as the clipboard, snippets and documentation.");
        }
        if (!key.empty())
            Text(key + " opens and closes it at any time. The next opening is as set here again.").foregroundStyle(ShapeStyle::Secondary);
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

namespace {

// Of an extension: a setting, or a word that calls it, by their places in the model's list.
struct Reference {
    PanelModel* model;
    uint32_t extension, index;
    Binding<std::string> text() const {
        return Binding<std::string>([at = *this] { return at.model->optionText(at.extension, at.index); },
            [at = *this](std::string text) { at.model->setOption(at.extension, at.index, std::move(text)); });
    }
    Binding<std::string> word() const {
        return Binding<std::string>([at = *this] { return at.model->keyword(at.extension, at.index); },
            [at = *this](std::string text) { at.model->setKeyword(at.extension, at.index, std::move(text)); });
    }
    template <class T> Binding<T> value() const {
        return Binding<T>(
            [at = *this] {
                const OptionValue value = at.model->optionValue(at.extension, at.index);
                const T* const given = std::get_if<T>(&value);
                return given ? *given : T();
            },
            [at = *this](T value) { at.model->setOption(at.extension, at.index, value); });
    }
};

// What belongs to an extension stands below its name.
constexpr float inset = 22;

// A choice in a menu is known by its place, as values can be numbers or texts.
Binding<int> choiceOf(Reference at) {
    return Binding<int>(
        [at] {
            const auto& choices = at.model->extensions()[at.extension].options[at.index].choices;
            const auto found = std::ranges::find(
                choices, at.model->optionValue(at.extension, at.index), &std::pair<OptionValue, std::string>::first);
            return static_cast<int>(found - choices.begin());
        },
        [at](int choice) {
            const auto& choices = at.model->extensions()[at.extension].options[at.index].choices;
            if (choice >= 0 && static_cast<size_t>(choice) < choices.size())
                at.model->setOption(at.extension, at.index, choices[static_cast<size_t>(choice)].first);
        });
}

} // namespace

void SettingsWindow::option(size_t extension, size_t index) {
    PanelModel* model = props.model;
    const Session::ExtensionInfo& info = model->extensions()[extension];
    const ExtensionOption& option = info.options[index];
    const Reference at{model, static_cast<uint32_t>(extension), static_cast<uint32_t>(index)};
    const auto label = [&] {
        Text(option.title);
        if (!option.about.empty())
            Text(option.about);
    };
    const bool written = model->config().written.contains("option:" + info.name + ":" + option.name);
    using Kind = ExtensionOption::Kind;
    if (option.kind == Kind::toggle) {
        Toggle(at.value<bool>(), label).padding(Edge::Set::Leading, inset).disabled(written);
        return;
    }
    LabeledContent(
        [&] {
            HStack({.spacing = 8}, [&] {
                switch (option.kind) {
                case Kind::number:
                    Text(model->optionText(extension, index)).monospacedDigit().foregroundStyle(ShapeStyle::Secondary);
                    if (option.least && option.most)
                        Slider(at.value<double>(), {*option.least, *option.most}, [](bool) {}).frame({.width = 180});
                    else
                        Stepper(option.title, at.value<double>(),
                            ClosedRange<double>{option.least.value_or(-1e9), option.most.value_or(1e9)}, option.step)
                            .labelsHidden();
                    break;
                case Kind::choice:
                    Picker(option.title, choiceOf(at), [&] {
                        for (int i = 0; const auto& [value, title] : option.choices)
                            Text(title).tag(i++);
                        // One of config.lua or of another version.
                        if (!std::ranges::contains(option.choices, model->optionValue(extension, index),
                                &std::pair<OptionValue, std::string>::first))
                            Text(model->optionText(extension, index)).tag(static_cast<int>(option.choices.size()));
                    })
                        .pickerStyle(PickerStyle::Menu)
                        .labelsHidden();
                    break;
                case Kind::color:
                    ColorPicker(option.title,
                        Binding<Color>([at] { return colorOf(at.model->optionText(at.extension, at.index)).value_or(Color::Accent); },
                            [at](Color color) { at.model->setOption(at.extension, at.index, textOf(color)); }))
                        .labelsHidden();
                    break;
                case Kind::button:
                    Button(option.label.empty() ? option.title : option.label, [at] {
                        const auto& all = at.model->extensions();
                        if (at.extension < all.size() && at.index < all[at.extension].options.size())
                            at.model->press(all[at.extension].options[at.index]);
                    });
                    break;
                default:
                    TextField(option.kind == Kind::list ? "One; another" : "", at.text()).frame({.width = 220});
                    if (option.kind == Kind::folder || option.kind == Kind::file)
                        Button("Choose…", [this, extension, index, file = option.kind == Kind::file] {
                            choosingFor = Place{extension, index};
                            (file ? choosingFile : choosingPlace) = true;
                        });
                    break;
                }
            });
        },
        label)
        .padding(Edge::Set::Leading, inset)
        .disabled(written)
        .transition(Transition::opacity);
}

void SettingsWindow::extension(size_t index, ScrollViewProxy scroll) {
    PanelModel* model = props.model;
    const Session::ExtensionInfo& info = model->extensions()[index];
    const bool settings = info.keywords.size() > 1 || (info.on && !info.options.empty());
    const bool open = settings && expanded.get() == info.name;
    const bool words = !model->config().written.contains("option:" + info.name + ":keywords");
    const auto word = [&](size_t which) {
        TextField(info.keywords[which].was, Reference{model, static_cast<uint32_t>(index), static_cast<uint32_t>(which)}.word())
            .frame({.width = 76})
            .disabled(!info.on || !words);
    };
    HStack({.alignment = VerticalAlignment::Center, .spacing = 10}, [&] {
        // Not a button, as the description can have links.
        HStack({.alignment = VerticalAlignment::Center, .spacing = 10}, [&] {
            Image({.systemName = "chevron.right"})
                .font(Font::system(11, Font::Weight::Semibold))
                .foregroundStyle(ShapeStyle::Secondary)
                .rotationEffect(Angle::degrees(open ? 90 : 0))
                .frame({.width = 12})
                .opacity(settings ? 1 : 0);
            VStack({.alignment = HorizontalAlignment::Leading, .spacing = 2}, [&] {
                Text(info.name)
                    .foregroundStyle(led.get() == info.name ? ShapeStyle(Color::Blue) : ShapeStyle::Primary)
                    .fontWeight(led.get() == info.name ? Font::Weight::Semibold : Font::Weight::Regular);
                if (!info.about.empty())
                    Text(AttributedString::markdownLinks(info.about)).font(Font::Subheadline).foregroundStyle(ShapeStyle::Secondary).lineLimit(3);
            }).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
        })
            .contentShape(Rectangle{})
            .onClick([this, name = info.name, open, settings] {
                withAnimation(props.model->motion(0.25f), [&] {
                    led = "";
                    if (settings)
                        expanded = open ? std::string() : name;
                });
            });
        // With several they are below.
        if (info.keywords.size() == 1)
            word(0);
        const auto edit = [model, name = info.name] {
            // With the data folder open, the editor finds the .luarc.json there.
            openInEditor(model->config().editor, {toUtf8(model->folders().data.wstring()),
                                                     toUtf8((model->session().folderOf(name) / L"init.lua").wstring())});
        };
        const auto say = [this, name = info.name](std::optional<std::string> problem) {
            extensionProblem = problem ? Problem{name, *problem} : Problem{};
        };
        if (!info.own) {
            Button("Modify", [this, model, edit, say, scroll, name = info.name] {
                withAnimation(model->motion(0.35f), [&] {
                    say(model->modifyExtension(name));
                    // The copy is at the top, among the owner's own.
                    scroll.scrollTo(name, UnitPoint::Center);
                });
                if (extensionProblem.get().text.empty())
                    edit();
            });
        } else {
            if (info.bundled)
                Button("Revert", [model, say, name = info.name] {
                    withAnimation(model->motion(0.35f), [&] { say(model->revertExtension(name)); });
                });
            Button("Edit", edit);
        }
        Toggle(info.name, Binding<bool>([model, index] { return model->extensionOn(index); },
                              [model, index](bool on) { model->turnExtension(index, on); }))
            .labelsHidden()
            .toggleStyle(ToggleStyle::Switch)
            .disabled(model->config().written.contains("extension:" + info.name));
    });
    for (const Session::Keyword& each : info.keywords) {
        if (!each.other.empty())
            Text(std::format("\"{}\" also calls {}.", each.now, each.other)).foregroundStyle(ShapeStyle::Secondary).padding(Edge::Set::Leading, inset);
    }
    if (const Problem& problem = extensionProblem.get(); problem.extension == info.name)
        Text(problem.text).foregroundStyle(ShapeStyle::Secondary).padding(Edge::Set::Leading, inset);
    if (!open)
        return;
    if (info.on)
        for (size_t i = 0; i < info.options.size(); ++i)
            option(index, i);
    if (info.keywords.size() > 1) {
        for (size_t i = 0; i < info.keywords.size(); ++i)
            LabeledContent([&] { word(i); }, [&] { Text("Word \"" + info.keywords[i].was + "\""); })
                .padding(Edge::Set::Leading, inset)
                .transition(Transition::opacity);
    }
}
void SettingsWindow::extensions(ScrollViewProxy scroll) {
    PanelModel* model = props.model;
    const std::vector<Session::ExtensionInfo>& all = model->extensions();
    const std::string words = lower(wanted.get());
    const auto shown = [&](const Session::ExtensionInfo& extension, bool own) {
        std::string text = extension.name + " " + extension.about;
        for (const Session::Keyword& keyword : extension.keywords)
            text += " " + keyword.was + " " + keyword.now;
        return extension.own == own && (words.empty() || lower(text).contains(words));
    };
    const auto list = [&](bool own) {
        struct Found {
            std::string id;
            size_t index;
        };
        std::vector<Found> found;
        for (size_t i = 0; i < all.size(); ++i) {
            if (shown(all[i], own))
                found.push_back({all[i].name, i});
        }
        ForEach(found, [&](const Found& each) { extension(each.index, scroll); });
    };
    const auto any = [&](bool own) { return std::ranges::any_of(all, [&](const auto& each) { return shown(each, own); }); };
    const std::vector<Activity>& activities = model->session().activities();
    if (const auto running = std::ranges::find(activities, Activity::State::running, &Activity::state);
        model->session().startsLater() && running != activities.end())
        Section([&] {
            Text(std::format("Changes count once \"{}\" has ended.", running->title)).foregroundStyle(ShapeStyle::Secondary);
        });
    if (words.empty() || any(true)) {
        Section("Your own", [&] {
            list(true);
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
                    Text("\"ext new name\" in Glint begins one.");
                });
        });
    }
    if (any(false))
        Section("Extensions", [&] { list(false); });
    else if (!words.empty() && !any(true))
        Section("Extensions", [] { Text("None has these words.").foregroundStyle(ShapeStyle::Secondary); });
}

void SettingsWindow::body() {
    PanelModel* model = props.model;
    const auto choosePlace = [this, model](const aui::Result<URL>& result) {
        if (const URL* const chosen = result.success())
            model->setOption(choosingFor.get().extension, choosingFor.get().option, std::string(chosen->path()));
    };
    NavigationSplitView(
        [&] {
            List(page, [] {
                Label("General", {.systemImage = "gearshape"}).tag(Page::general);
                Label("Appearance", {.systemImage = "paintbrush"}).tag(Page::look);
                Label("Shortcuts", {.systemImage = "keyboard"}).tag(Page::shortcuts);
                Label("Aliases", {.systemImage = "tag"}).tag(Page::aliases);
                Label("Extensions", {.systemImage = "puzzlepiece.extension"}).tag(Page::extensions);
                Label("Log", {.systemImage = "text.alignleft"}).tag(Page::log);
            }).navigationSplitViewColumnWidth(200);
        },
        [&] {
            if (page.get() == Page::log) {
                View<LogPage>({.model = model});
                return;
            }
            VStack({.spacing = 0}, [&] {
                // It stays while the settings below it scroll.
                if (page.get() == Page::look)
                    View<PanelSample>({.model = model});
                ScrollViewReader([&](ScrollViewProxy scroll) {
                    const auto shown = [this](ViewRef&& form) {
                        if (page.get() == Page::extensions)
                            std::move(form).searchable(wanted);
                    };
                    shown(Form([&] {
                        switch (page.get()) {
                        case Page::general: general(); break;
                        case Page::look: look(); break;
                        case Page::shortcuts: shortcuts(); break;
                        case Page::aliases: aliases(); break;
                        case Page::extensions: extensions(scroll); break;
                        case Page::log: break;
                        }
                    })
                        .formStyle(FormStyle::Grouped)
                        .onChange(model->askedExtension.get(), {.initial = true}, [this, model, scroll] {
                            const std::string name = model->askedExtension.get();
                            if (name.empty())
                                return;
                            model->askedExtension = std::string();
                            page = Page::extensions;
                            wanted = "";
                            expanded = name;
                            led = name;
                            // Once the page is there.
                            DispatchQueue::main.async([scroll, name] { scroll.scrollTo(name, UnitPoint::Center); });
                        }));
                });
            });
        })
        .navigationTitle(page.get() == Page::general     ? "General"
                         : page.get() == Page::look      ? "Appearance"
                         : page.get() == Page::shortcuts ? "Shortcuts"
                         : page.get() == Page::aliases   ? "Aliases"
                         : page.get() == Page::log       ? "Log"
                                                         : "Extensions")
        // As in System Settings: so few pages need no button that hides them.
        .toolbar({.removing = ToolbarDefaultItemKind::SidebarToggle})
        .frame({.minWidth = 595, .minHeight = 440})
        // Descriptions come with extensions, and any other address could start a program.
        .environment(&EnvironmentValues::openURL, OpenURLAction([](const URL& url) {
            return url.scheme() == Str("https") ? OpenURLAction::Result::SystemAction : OpenURLAction::Result::Discarded;
        }))
        .preferredColorScheme(model->appearance())
        .environment(&EnvironmentValues::accessibilityReduceMotion, !model->config().animations)
        .onChange(page.get(), [this](Page, Page now) {
            stopRecording();
            if (now != Page::extensions)
                led = "";
        })
        // The page that shows it takes it from there.
        .onChange(model->askedExtension.get(), {.initial = true}, [this, model] {
            if (!model->askedExtension.get().empty())
                page = Page::extensions;
        })
        .onChange(appearsActive.get(), [this](bool, bool) { stopRecording(); })
        .fileImporter(choosingPlace, {UTType::Folder}, choosePlace)
        .fileImporter(choosingFile, {UTType::Item}, choosePlace)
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
