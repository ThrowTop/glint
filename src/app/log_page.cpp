#include "app/log_page.h"
#include "BuildInfo.h"

#include "core/store.h"
#include "lua/state.h"
#include "platform/windows_actions.h"

#include <algorithm>
#include <format>
#include <string>
#include <vector>

using namespace aui;

namespace launcher {

void LogPage::body() {
    PanelModel* model = props.model;
    (void)model->logged.get();
    const std::string file = toUtf8Text(log::path());
    VStack({.alignment = HorizontalAlignment::Leading, .spacing = 10},
        [&] {
            HStack({.spacing = 8}, [&] {
                Picker("Show", least,
                    [] {
                        Text("Debug").tag(log::Level::debug);
                        Text("Info").tag(log::Level::info);
                        Text("Warnings").tag(log::Level::warning);
                        Text("Errors").tag(log::Level::error);
                    })
                    .pickerStyle(PickerStyle::Segmented)
                    .labelsHidden()
                    .fixedSize();
                Spacer();
                Button("Copy Problems", [this] {
                    const std::string problems = log::problems();
                    copyText(std::format(
                        "Glint {}\n{}", GLINT_BUILD_TEXT, problems.empty() ? "No warnings or errors.\n" : problems));
                    said = "The warnings and errors are copied.";
                });
                Menu("Log File",
                    [&] {
                        Button("Open", [file] { openItem(file, OpenMode::normal); });
                        Button("Show in Folder", [file] { showInFolder(file); });
                        Button("Copy File", [this, file] {
                            said = copyFiles({file}) ? "The file is copied, to paste into a chat or mail."
                                                     : "It could not be copied.";
                        });
                    })
                    .fixedSize()
                    .disabled(file.empty());
            });
            std::vector<log::Line> lines = log::lines();
            std::erase_if(lines, [this](const log::Line& line) { return line.level < least.get(); });
            if (lines.empty())
                Text("Nothing yet. Errors come here, and what extensions print.")
                    .foregroundStyle(ShapeStyle::Secondary)
                    .frame({.maxWidth = infinity, .maxHeight = infinity});
            else
                // As high as the room there is, so that a few lines begin at the top.
                GeometryReader([lines = std::move(lines)](GeometryProxy room) {
                    ScrollView([&] {
                        LazyVStack({.alignment = HorizontalAlignment::Leading, .spacing = 3},
                            [&] {
                                ForEach(lines, &log::Line::id, [&](const log::Line& line) {
                                    Text(line.text)
                                        .font(Font::Caption.monospaced())
                                        .foregroundStyle(line.level == log::Level::error     ? ShapeStyle(Color::Red)
                                                         : line.level == log::Level::warning ? ShapeStyle(Color::Orange)
                                                         : line.level == log::Level::debug   ? ShapeStyle::Secondary
                                                                                             : ShapeStyle::Primary)
                                        .textSelection(TextSelectability::Enabled)
                                        .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                                });
                            })
                            .textSelectionSpansViews()
                            .padding(10)
                            .frame({.minHeight = room.size.height, .alignment = Alignment::TopLeading});
                    })
                        .defaultScrollAnchor(UnitPoint::Bottom)
                        // Drawing it would otherwise write into it.
                        .excludedFromScrollTrace();
                })
                    .frame({.maxWidth = infinity, .maxHeight = infinity});
            Text(said.get().empty() ? file : said.get())
                .font(Font::Caption)
                .foregroundStyle(ShapeStyle::Secondary)
                .lineLimit(1);
        })
        .padding(20)
        .frame({.maxWidth = infinity, .maxHeight = infinity})
        .onAppear([model] { model->watchLog(true); })
        .onDisappear([model] { model->watchLog(false); });
}

} // namespace launcher
