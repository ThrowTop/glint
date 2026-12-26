#include "app/panel.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <optional>
#include <string>

using namespace aui;

namespace launcher {
namespace {

constexpr float panelRadius = layout::rowRadius + layout::padding;

// The owner's font, or the system's.
Font face(const PanelModel* model, float size, Font::Weight weight = Font::Weight::Regular) {
    const std::string& family = model->font();
    return family.empty() ? Font::system(size, weight) : Font::custom(family, size).weight(weight);
}

// An item's picture, or a symbol where it has none.
void picture(const NSImage& image, const std::string& symbol, float size) {
    if (image) {
        Image(image).resizable().frame({.width = size, .height = size});
    } else if (!symbol.empty() && static_cast<unsigned char>(symbol[0]) >= 0x80) {
        // Any other character, such as an emoji.
        Text(symbol).font(Font::system(size * 0.75f)).frame({.width = size, .height = size});
    } else {
        Image({.systemName = symbol.empty() ? Str("puzzlepiece.extension") : Str(symbol)})
            .font(Font::system(size * 0.56f, Font::Weight::Medium))
            .foregroundStyle(ShapeStyle::Secondary)
            .frame({.width = size, .height = size});
    }
}

std::optional<Color> colorOf(const std::string& text) {
    unsigned value = 0;
    if (text.size() != 7 || text[0] != '#' || std::from_chars(&text[1], &text[7], value, 16).ptr != &text[7])
        return std::nullopt;
    return Color(static_cast<float>(value >> 16) / 255, static_cast<float>(value >> 8 & 255) / 255,
        static_cast<float>(value & 255) / 255);
}

// "ctrl+shift+c" as the owner reads it.
std::string shown(const std::string& shortcut) {
    std::string text = shortcut;
    bool first = true;
    for (char& c : text) {
        if (first && c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
        first = c == '+';
    }
    return text;
}

// The same words for a key that has been pressed; empty for one that no action can have.
std::string pressed(const KeyPress& press) {
    std::string text;
    if (press.modifiers.contains(EventModifiers::Control))
        text += "ctrl+";
    if (press.modifiers.contains(EventModifiers::Option))
        text += "alt+";
    const char32_t key = press.key.character;
    const bool function = key >= NSF1FunctionKey && key < NSF1FunctionKey + 24;
    if (text.empty() && !function)
        return "";
    if (press.modifiers.contains(EventModifiers::Shift))
        text += "shift+";
    if (function)
        return std::format("{}f{}", text, static_cast<int>(key - NSF1FunctionKey) + 1);
    if (press.key == KeyEquivalent::Return)
        return text + "enter";
    if (press.key == KeyEquivalent::DeleteForward)
        return text + "delete";
    if (key >= 'A' && key <= 'Z')
        return text + static_cast<char>(key - 'A' + 'a');
    return key > ' ' && key < 0x7F ? text + static_cast<char>(key) : "";
}

struct RowView {
    struct Props {
        PanelModel* model;
        size_t index;
        NSImage image;
        std::string title, subtitle, symbol, color, accessory;
        double progress = -1;
        bool pinned = false, running = false, more = false;
        bool operator==(const Props&) const = default;
    } props;

    void body() {
        HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
            [&] {
                if (const auto color = colorOf(props.color))
                    RoundedRectangle{8}.fill(*color).frame({.width = 28, .height = 28}).padding(2);
                else
                    picture(props.image, props.symbol, 32);
                VStack({.alignment = HorizontalAlignment::Leading, .spacing = 1}, [&] {
                    HStack({.alignment = VerticalAlignment::Center, .spacing = 6}, [&] {
                        Text(props.title).font(face(props.model, 14, Font::Weight::Medium)).lineLimit(1);
                        // As below an open program in the Dock.
                        if (props.running)
                            Circle{}.fill(ShapeStyle::Secondary).frame({.width = 4, .height = 4});
                    });
                    if (!props.subtitle.empty())
                        Text(props.subtitle)
                            .font(face(props.model, 11))
                            .foregroundStyle(ShapeStyle::Secondary)
                            .lineLimit(1)
                            .truncationMode(TextTruncationMode::Middle);
                    if (props.progress >= 0)
                        ProgressView(props.progress).controlSize(ControlSize::Mini);
                }).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                if (!props.accessory.empty())
                    Text(props.accessory)
                        .font(face(props.model, 12))
                        .monospacedDigit()
                        .foregroundStyle(ShapeStyle::Secondary)
                        .lineLimit(1);
                if (props.pinned)
                    Image({.systemName = "pin.fill"}).font(Font::system(11)).foregroundStyle(ShapeStyle::Secondary);
                if (props.more)
                    Image({.systemName = "chevron.right"})
                        .font(Font::system(11, Font::Weight::Semibold))
                        .foregroundStyle(ShapeStyle::Secondary);
            })
            .padding(Edge::Set::Horizontal, 10)
            .frame({.maxWidth = infinity})
            .frame({.height = layout::rowHeight})
            .contentShape(Rectangle{})
            .onHover([this](bool inside) {
                if (inside)
                    props.model->point(props.index);
            })
            .onClick([this] { props.model->activate(props.index); });
    }
};

} // namespace

bool Panel::cursorAtEnd() const {
    const std::optional<TextSelection> at = cursor.get();
    return !at || (at->isInsertion() && at->indices.lowerBound >= props.model->query.get().size());
}

bool Panel::cursorAtStart() const {
    const std::optional<TextSelection> at = cursor.get();
    return props.model->query.get().empty() || (at && at->isInsertion() && at->indices.lowerBound == 0);
}

void Panel::field() {
    PanelModel* model = props.model;
    const Session::Page& page = model->pages().back();
    HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
        [&] {
            // The row a page was opened from takes the magnifying glass's place.
            ZStack([&] {
                if (model->busy.get())
                    ProgressView().controlSize(ControlSize::Small).transition(Transition::opacity);
                else if (page.origin)
                    ZStack([&] {
                        picture(model->icon(*page.origin), page.origin->symbol, 26);
                    }).transition(Transition::scale(0.6f).combined(Transition::opacity));
                else
                    Image({.systemName = "magnifyingglass"})
                        .font(Font::system(20, Font::Weight::Medium))
                        .foregroundStyle(ShapeStyle::Secondary)
                        .transition(Transition::scale(0.6f).combined(Transition::opacity));
            }).frame({.width = 26, .height = 26});
            TextField(page.title.empty() ? "Search" : page.title.c_str(),
                Binding<std::string>([model] { return model->query.get(); },
                    [model](std::string text) {
                        if (text != model->query.get())
                            model->setQuery(std::move(text));
                    }),
                cursor)
                .textFieldStyle(TextFieldStyle::Plain)
                .font(face(props.model, 22))
                .focused(focused)
                .onAppear([this] { focused = true; })
                .onChange(model->written.get(),
                    [this, model](int, int) { cursor = TextSelection(model->query.get().size()); })
                .onKeyPress(KeyPress::Phases::Down | KeyPress::Phases::Repeat, [this](const KeyPress& press) {
                    return key(press) ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
                });
        })
        .padding(Edge::Set::Horizontal, 12)
        .frame({.height = layout::fieldHeight});
}

bool Panel::key(const KeyPress& press) {
    PanelModel* model = props.model;
    const auto held = [&](EventModifiers modifiers) { return press.modifiers.contains(modifiers); };
    if (const std::string shortcut = pressed(press); !shortcut.empty()) {
        if (model->press(shortcut))
            return true;
        const char32_t digit = press.key.character;
        if (press.modifiers == EventModifiers::Control && digit >= '1' && digit <= '9') {
            model->activate(digit - '1');
            return true;
        }
        if (press.modifiers == EventModifiers::Control && digit == 'y') {
            model->togglePreview();
            return true;
        }
        // As in a shell and in Vim, without leaving the letters.
        if (press.modifiers == EventModifiers::Control && (digit == 'j' || digit == 'n')) {
            model->move(1);
            return true;
        }
        if (press.modifiers == EventModifiers::Control && (digit == 'k' || digit == 'p')) {
            model->move(-1);
            return true;
        }
        if (shortcut == "f1") {
            model->togglePreview();
            return true;
        }
        return false;
    }
    const auto page = static_cast<int>(model->visibleRows());
    if (press.key == KeyEquivalent::UpArrow)
        model->move(-1);
    else if (press.key == KeyEquivalent::DownArrow)
        model->move(1);
    else if (press.key == KeyEquivalent::PageUp)
        model->move(-page);
    else if (press.key == KeyEquivalent::PageDown)
        model->move(page);
    else if (press.key == KeyEquivalent::Return)
        model->activate(model->selected.get());
    else if (press.key == KeyEquivalent::Escape)
        return model->back() || (model->hide(), true);
    else if (press.key == KeyEquivalent::Tab)
        return model->complete(), true;
    else if (press.key == KeyEquivalent::RightArrow)
        return !held(EventModifiers::Shift) && cursorAtEnd() && model->showActions();
    else if (press.key == KeyEquivalent::LeftArrow)
        return !held(EventModifiers::Shift) && cursorAtStart() && model->back();
    else if (press.key == KeyEquivalent::Delete)
        return model->query.get().empty() && model->back();
    else
        return false;
    return true;
}

void Panel::list(const Session::Page& page, bool top, float height) {
    PanelModel* model = props.model;
    const size_t selected =
        top ? model->selected.get() : model->pages()[size_t(&page - model->pages().data()) + 1].left;
    // By place, not by item: with every letter the rows are other ones, at once and without moving.
    std::vector<RowView::Props> rows;
    const bool actions = page.kind == Session::Page::Kind::actions;
    for (const Row& row : page.rows) {
        rows.push_back({.model = model,
            .index = rows.size(),
            .image = model->icon(row),
            .title = row.title,
            .subtitle = row.subtitle,
            .symbol = row.symbol,
            .color = row.color,
            .accessory = actions ? shown(row.actions.front().shortcut) : row.accessory,
            .progress = row.progress,
            .pinned = row.pinned,
            .running = row.running,
            .more = rows.size() == selected && row.actions.size() > 1});
    }
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            ZStack({.alignment = Alignment::Top}, [&] {
                // One highlight that glides, below the rows.
                if (!rows.empty())
                    RoundedRectangle{layout::rowRadius}
                        .fill(Color::Primary.withOpacity(0.1))
                        .frame({.height = layout::rowHeight})
                        .offset(0, static_cast<float>(selected) * (layout::rowHeight + layout::rowSpacing))
                        .animation(Animation::snappy(0.14f), selected);
                VStack({.spacing = layout::rowSpacing}, [&] {
                    ForEach(rows, &RowView::Props::index,
                        [](const RowView::Props& row) { View<RowView>(RowView::Props(row)); });
                });
            }).padding(Edge::Set::Bottom, layout::padding);
        })
            .frame({.height = height})
            .onChange(selected, [proxy](size_t, size_t now) { proxy.scrollTo(now); })
            // The pages below lie to the left, and the top one comes from the right and goes there.
            .offset(top ? 0 : -(layout::width - 2 * layout::padding))
            .opacity(top ? 1 : 0)
            .transition(Transition::move(Edge::Set::Trailing).combined(Transition::opacity));
    });
}

void Panel::lists(float height) {
    PanelModel* model = props.model;
    const std::vector<Session::Page>& pages = model->pages();
    ZStack({.alignment = Alignment::Top},
        [&] {
            ForEach(pages, &Session::Page::id, [&](const Session::Page& page) {
                const bool top = &page == &pages.back();
                list(page, top, layout::listHeight(std::min(page.rows.size(), model->visibleRows())));
            });
        })
        .frame({.width = layout::width - 2 * layout::padding, .height = height, .alignment = Alignment::Top})
        .clipped();
}

void Panel::preview(const Shown& shown, float height) {
    VStack({.spacing = 10},
        [&] {
            if (shown.text.empty() || !shown.icon) {
                ZStack([&] {
                    if (const auto color = colorOf(shown.color))
                        RoundedRectangle{layout::rowRadius}.fill(*color);
                    else if (shown.icon)
                        picture(shown.image, shown.symbol, 96);
                    else
                        Image(shown.image).resizable().scaledToFit().clipShape(RoundedRectangle{8});
                }).frame({.maxWidth = infinity, .maxHeight = infinity});
            } else {
                ScrollView([&] {
                    Text(shown.text)
                        .font(shown.code ? Font::system(11, Font::Weight::Regular, Font::Design::Monospaced)
                                         : face(props.model, 13))
                        .padding(10)
                        .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                })
                    .background(Color::Primary.withOpacity(0.05), RoundedRectangle{layout::rowRadius})
                    .clipShape(RoundedRectangle{layout::rowRadius})
                    .frame({.maxWidth = infinity, .maxHeight = infinity});
            }
            VStack({.spacing = 3}, [&] {
                Text(shown.title).font(face(props.model, 13, Font::Weight::Semibold)).lineLimit(1);
                if (shown.facts.empty() && !shown.subtitle.empty())
                    Text(shown.subtitle)
                        .font(face(props.model, 11))
                        .foregroundStyle(ShapeStyle::Secondary)
                        .lineLimit(2);
                for (const auto& [name, value] : shown.facts) {
                    HStack({.spacing = 8}, [&] {
                        Text(name).foregroundStyle(ShapeStyle::Secondary);
                        Text(value).lineLimit(1).frame({.maxWidth = infinity, .alignment = Alignment::Trailing});
                    }).font(face(props.model, 11));
                }
            });
        })
        .padding(Edge::Set::Horizontal, layout::rowRadius)
        .padding(Edge::Set::Bottom, layout::rowRadius)
        .frame({.width = layout::previewWidth, .height = height});
}

void Panel::body() {
    PanelModel* model = props.model;
    const std::vector<Session::Page>& pages = model->pages();
    const std::string notice = model->notice();
    const Shown* shown = model->preview();
    const float width = layout::width + (shown ? layout::previewWidth : 0);
    const float height =
        layout::listHeight(shown ? model->visibleRows() : std::min(pages.back().rows.size(), model->visibleRows()));
    const bool glass = model->glass() != GlassSetting::none;
    VStack({.spacing = 0},
        [&] {
            field();
            HStack({.alignment = VerticalAlignment::Top, .spacing = 0},
                [&] {
                    lists(height);
                    if (shown)
                        preview(*shown, height);
                })
                .frame({.width = width - 2 * layout::padding, .height = height, .alignment = Alignment::TopLeading})
                .clipped();
            if (!notice.empty()) {
                HStack({.alignment = VerticalAlignment::Center, .spacing = 8},
                    [&] {
                        Image({.systemName = "exclamationmark.triangle.fill"}).foregroundStyle(ShapeStyle::Secondary);
                        Text(notice).lineLimit(1).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                    })
                    .font(face(props.model, 12))
                    .foregroundStyle(ShapeStyle::Secondary)
                    .padding(Edge::Set::Horizontal, 14)
                    .frame({.height = layout::noticeHeight});
            }
        })
        .padding(Edge::Set::Horizontal, layout::padding)
        .frame({.width = width})
        .background(glass ? ShapeStyle(Color::Clear) : ShapeStyle::Background, RoundedRectangle{panelRadius})
        .glassEffect(glass ? Glass::Regular : Glass::Identity, RoundedRectangle{panelRadius})
        .animation(Animation::snappy(0.2f), height)
        .animation(Animation::snappy(0.28f), width)
        .scaleEffect(model->settled.get() ? 1.0f : 0.97f, UnitPoint::Top)
        .padding(layout::margin)
        .frame({.maxWidth = infinity, .maxHeight = infinity, .alignment = Alignment::Top})
        .preferredColorScheme(model->appearance())
        .onChange(appearsActive.get(), [model](bool, bool active) {
            if (!active)
                model->hide();
        });
}

} // namespace launcher
