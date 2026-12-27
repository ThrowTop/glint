#include "app/panel.h"

#include "app/keys.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <optional>
#include <string>

using namespace aui;

namespace launcher {
namespace {

// The owner's font, or the system's.
Font face(const PanelModel* model, float size, Font::Weight weight = Font::Weight::Regular) {
    const std::string& family = model->font();
    return family.empty() ? Font::system(size, weight) : Font::custom(family, size).weight(weight);
}

// An item's picture, or a symbol where it has none.
void picture(const NSImage& image, const std::string& symbol, float size) {
    if (image) {
        Image(image).resizable().frame({.width = size, .height = size});
    } else if (!symbol.empty() && std::ranges::none_of(symbol, [](char c) { return c >= 'a' && c <= 'z'; })) {
        // Any other characters, such as an emoji or a number.
        Text(symbol).font(Font::system(size * 0.75f)).lineLimit(1).frame({.width = size, .height = size});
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

// Of the selected row.
Color highlight(const PanelModel* model) {
    const std::optional<Color> own = colorOf(model->config().highlight);
    return own ? own->withOpacity(0.6f) : Color::Primary.withOpacity(0.12f);
}

struct RowView {
    struct Props {
        PanelModel* model;
        Look look;
        size_t index;
        NSImage image;
        std::string title, subtitle, symbol, color, accessory;
        double progress = -1;
        bool marked = false, pinned = false, running = false, more = false;
        bool operator==(const Props&) const = default;
    } props;

    void body() {
        const Look& look = props.look;
        HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
            [&] {
                if (const auto color = colorOf(props.color))
                    RoundedRectangle{look.iconSize / 4}
                        .fill(*color)
                        .frame({.width = look.iconSize - 4, .height = look.iconSize - 4})
                        .padding(2);
                else
                    picture(props.image, props.symbol, look.iconSize);
                VStack({.alignment = HorizontalAlignment::Leading, .spacing = 1}, [&] {
                    HStack({.alignment = VerticalAlignment::Center, .spacing = 6}, [&] {
                        Text(props.title).font(face(props.model, look.titleSize, Font::Weight::Medium)).lineLimit(1);
                        // As below an open program in the Dock.
                        if (props.running)
                            Circle{}.fill(ShapeStyle::Secondary).frame({.width = 4, .height = 4});
                        if (look.inOneLine && !props.subtitle.empty())
                            subtitle();
                    });
                    if (!look.inOneLine && !props.subtitle.empty())
                        subtitle();
                    if (props.progress >= 0)
                        ProgressView(props.progress).controlSize(ControlSize::Mini);
                }).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                if (!props.accessory.empty())
                    Text(props.accessory)
                        .font(face(props.model, 12))
                        .monospacedDigit()
                        .foregroundStyle(ShapeStyle::Secondary)
                        .lineLimit(1);
                if (props.marked)
                    Image({.systemName = "checkmark.circle.fill"}).foregroundStyle(Color::Accent);
                if (props.pinned)
                    Image({.systemName = "pin.fill"}).font(Font::system(11)).foregroundStyle(ShapeStyle::Secondary);
                if (props.more)
                    Image({.systemName = "chevron.right"})
                        .font(Font::system(11, Font::Weight::Semibold))
                        .foregroundStyle(ShapeStyle::Secondary);
            })
            .padding(Edge::Set::Horizontal, 10)
            .frame({.maxWidth = infinity})
            .frame({.height = look.rowHeight})
            .contentShape(Rectangle{})
            .onHover([this](bool inside) {
                if (inside)
                    props.model->point(props.index);
            })
            .onClick([this] { props.model->activate(props.index); });
    }

    void subtitle() const {
        Text(props.subtitle)
            .font(face(props.model, 11))
            .foregroundStyle(ShapeStyle::Secondary)
            .lineLimit(1)
            .truncationMode(TextTruncationMode::Middle);
    }
};

struct TileView {
    struct Props {
        PanelModel* model;
        Look look;
        size_t index, columns;
        NSImage image;
        std::string title, symbol, color;
        bool operator==(const Props&) const = default;
    } props;

    void body() {
        const Look& look = props.look;
        const float width = look.tileWidth(props.columns), height = look.tileHeight(props.columns);
        const bool named = props.columns <= 6;
        VStack({.spacing = 0},
            [&] {
                ZStack([&] {
                    if (const auto color = colorOf(props.color))
                        RoundedRectangle{look.rowRadius - 4}.fill(*color);
                    else if (props.image && named)
                        Image(props.image)
                            .resizable()
                            .scaledToFill()
                            .frame({.width = width - 8, .height = height - Look::tileCaption - 8})
                            .clipShape(RoundedRectangle{look.rowRadius - 4});
                    else
                        picture(props.image, props.symbol, std::min(width, height) * 0.68f);
                }).frame({.width = width - 8, .height = height - 8 - (named ? Look::tileCaption : 0)});
                if (named)
                    Text(props.title)
                        .font(face(props.model, 11))
                        .foregroundStyle(ShapeStyle::Secondary)
                        .lineLimit(1)
                        .frame({.height = Look::tileCaption});
            })
            .padding(4)
            .frame({.width = width, .height = height})
            .contentShape(Rectangle{})
            .onHover([this](bool inside) {
                if (inside)
                    props.model->point(props.index);
            })
            .onClick([this] { props.model->activate(props.index); });
    }
};

struct TileLine {
    size_t index;
    std::vector<TileView::Props> tiles;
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
                    [this, model](int, int) {
                        const size_t size = model->query.get().size();
                        cursor = std::exchange(model->selectsAll, false) ? TextSelection(TextSelection::Range{0, size})
                                                                         : TextSelection(size);
                    })
                .onKeyPress(KeyPress::Phases::Down | KeyPress::Phases::Repeat, [this](const KeyPress& press) {
                    return key(press) ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
                });
            // Small tiles have no names of their own.
            if (model->columns() > 6)
                Text(model->rows()[model->selected.get()].title)
                    .font(face(props.model, 13))
                    .foregroundStyle(ShapeStyle::Secondary)
                    .lineLimit(1);
        })
        .padding(Edge::Set::Horizontal, 12)
        .frame({.height = Look::fieldHeight});
}

bool Panel::key(const KeyPress& press) {
    PanelModel* model = props.model;
    const auto held = [&](EventModifiers modifiers) { return press.modifiers.contains(modifiers); };
    if (const std::string shortcut = shortcutOf(press); !shortcut.empty()) {
        const auto& own = model->config().keys;
        if (const auto found = own.find(shortcut); found != own.end())
            return model->command(found->second);
        if (model->press(shortcut))
            return true;
        const char32_t digit = press.key.character;
        if (press.modifiers == EventModifiers::Control && digit >= '1' && digit <= '9')
            return model->command(std::format("open {}", static_cast<int>(digit - '0')));
        // J, K, N and P as in a shell and in Vim, without leaving the letters.
        constexpr std::pair<std::string_view, std::string_view> usual[] = {{"ctrl+,", "settings"},
            {"ctrl+y", "preview"}, {"f1", "preview"}, {"ctrl+j", "down"}, {"ctrl+n", "down"}, {"ctrl+k", "up"},
            {"ctrl+p", "up"}, {"ctrl+space", "mark"}};
        for (const auto& [name, command] : usual) {
            if (name == shortcut)
                return model->command(command);
        }
        return false;
    }
    const auto page = static_cast<int>(model->visibleRows());
    if (press.key == KeyEquivalent::UpArrow)
        return (!model->selected.get() && model->recall()) || (model->moveLines(-1), true);
    else if (press.key == KeyEquivalent::DownArrow)
        model->moveLines(1);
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
        return !held(EventModifiers::Shift) && cursorAtEnd() &&
               (model->columns() ? (model->move(1), true) : model->showActions());
    else if (press.key == KeyEquivalent::LeftArrow)
        // Among tiles it moves the selection as long as there is one before.
        return !held(EventModifiers::Shift) &&
               (model->columns() && cursorAtEnd() && model->selected.get() ? (model->move(-1), true)
                                                                           : cursorAtStart() && model->back());
    else if (press.key == KeyEquivalent::Delete)
        return model->query.get().empty() && model->back();
    else
        return false;
    return true;
}

// The selected row stops above the panel's round corners; what is scrolled passes below.
constexpr auto edgeRoom = [] { Rectangle{}.fill(Color::Clear).frame({.height = Look::padding}); };

void Panel::list(const Session::Page& page, bool top, float height) {
    PanelModel* model = props.model;
    const Look look = model->look();
    size_t selected = top ? model->selected.get() : model->pages()[size_t(&page - model->pages().data()) + 1].left;
    // The rows of a page below can have become fewer.
    selected = page.rows.empty() ? 0 : std::min(selected, page.rows.size() - 1);
    // By place, not by item: with every letter the rows are other ones, at once and without moving.
    std::vector<RowView::Props> rows;
    const bool actions = page.kind == Session::Page::Kind::actions;
    for (const Row& row : page.rows) {
        rows.push_back({.model = model,
            .look = look,
            .index = rows.size(),
            .image = model->icon(row),
            .title = row.title,
            .subtitle = row.subtitle,
            .symbol = row.symbol,
            .color = row.color,
            .accessory = actions && !row.actions.empty() ? shownShortcut(row.actions.front().shortcut) : row.accessory,
            .progress = row.progress,
            .marked = model->marked(row),
            .pinned = row.pinned,
            .running = row.running,
            .more = rows.size() == selected && (row.actions.size() > 1 || row.asks)});
    }
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            ZStack({.alignment = Alignment::Top}, [&] {
                // One highlight that glides, below the rows.
                if (!rows.empty())
                    RoundedRectangle{look.rowRadius}
                        .fill(highlight(model))
                        .frame({.height = look.rowHeight})
                        .offset(0, static_cast<float>(selected) * (look.rowHeight + Look::rowSpacing))
                        .animation(Animation::snappy(0.14f), selected);
                LazyVStack({.spacing = Look::rowSpacing}, [&] {
                    ForEach(rows, &RowView::Props::index,
                        [](const RowView::Props& row) { View<RowView>(RowView::Props(row)); });
                });
            });
        })
            .safeAreaInset(VerticalEdge::Bottom, {.spacing = 0}, edgeRoom)
            .frame({.height = height})
            .onChange(selected, [proxy](size_t, size_t now) { proxy.scrollTo(now); })
            // The pages below lie to the left, and the top one comes from the right and goes there.
            .offset(top ? 0 : -(look.inside()))
            .opacity(top ? 1 : 0)
            .transition(Transition::move(Edge::Set::Trailing).combined(Transition::opacity));
    });
}

void Panel::tiles(const Session::Page& page, bool top, float height) {
    PanelModel* model = props.model;
    const Look look = model->look();
    const size_t columns = Session::columnsOf(page);
    size_t selected = top ? model->selected.get() : model->pages()[size_t(&page - model->pages().data()) + 1].left;
    selected = std::min(selected, page.rows.size() - 1);
    std::vector<TileLine> lines;
    for (size_t i = 0; i < page.rows.size(); ++i) {
        const Row& row = page.rows[i];
        if (i % columns == 0)
            lines.push_back({.index = lines.size()});
        lines.back().tiles.push_back({.model = model,
            .look = look,
            .index = i,
            .columns = columns,
            .image = model->tile(row),
            .title = row.title,
            .symbol = row.symbol,
            .color = row.color});
    }
    const float width = look.tileWidth(columns), tall = look.tileHeight(columns);
    const size_t line = selected / columns;
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            ZStack({.alignment = Alignment::TopLeading}, [&] {
                RoundedRectangle{look.rowRadius}
                    .fill(highlight(model))
                    .frame({.width = width, .height = tall})
                    .offset(static_cast<float>(selected % columns) * (width + Look::tileSpacing),
                        static_cast<float>(line) * (tall + Look::tileSpacing))
                    .animation(Animation::snappy(0.14f), selected);
                LazyVStack({.alignment = HorizontalAlignment::Leading, .spacing = Look::tileSpacing}, [&] {
                    ForEach(lines, &TileLine::index, [](const TileLine& line) {
                        HStack({.spacing = Look::tileSpacing}, [&] {
                            ForEach(line.tiles, &TileView::Props::index,
                                [](const TileView::Props& tile) { View<TileView>(TileView::Props(tile)); });
                        });
                    });
                });
            })
                .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
        })
            .safeAreaInset(VerticalEdge::Bottom, {.spacing = 0}, edgeRoom)
            .frame({.height = height})
            .onChange(line, [proxy](size_t, size_t now) { proxy.scrollTo(now); })
            .offset(top ? 0 : -(look.inside()))
            .opacity(top ? 1 : 0)
            .transition(Transition::move(Edge::Set::Trailing).combined(Transition::opacity));
    });
}

float Panel::heightOf(const Session::Page& page) const {
    const Look look = props.model->look();
    const float most = look.listHeight(props.model->visibleRows());
    if (const size_t columns = Session::columnsOf(page)) {
        const auto lines = static_cast<float>((page.rows.size() + columns - 1) / columns);
        return std::min(
            most, lines * (look.tileHeight(columns) + Look::tileSpacing) - Look::tileSpacing + Look::padding);
    }
    return std::min(most, look.listHeight(page.rows.size()));
}

void Panel::lists(float height) {
    PanelModel* model = props.model;
    const Look look = model->look();
    const std::vector<Session::Page>& pages = model->pages();
    ZStack({.alignment = Alignment::Top},
        [&] {
            ForEach(pages, &Session::Page::id, [&](const Session::Page& page) {
                const bool top = &page == &pages.back();
                if (Session::columnsOf(page))
                    tiles(page, top, heightOf(page));
                else
                    list(page, top, heightOf(page));
            });
        })
        .frame({.width = look.inside(), .height = height, .alignment = Alignment::Top})
        .clipped();
}

void Panel::preview(const Shown& shown, float height) {
    const Look look = props.model->look();
    VStack({.spacing = 10},
        [&] {
            if (shown.text.empty() || !shown.icon) {
                ZStack([&] {
                    if (const auto color = colorOf(shown.color))
                        RoundedRectangle{look.rowRadius}.fill(*color);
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
                    .background(Color::Primary.withOpacity(0.05), RoundedRectangle{look.rowRadius})
                    .clipShape(RoundedRectangle{look.rowRadius})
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
        .padding(Edge::Set::Horizontal, look.rowRadius)
        .padding(Edge::Set::Bottom, look.rowRadius)
        .frame({.width = Look::previewWidth, .height = height});
}

void Panel::body() {
    PanelModel* model = props.model;
    const std::vector<Session::Page>& pages = model->pages();
    const std::string notice = model->notice();
    const Look look = model->look();
    const Shown* shown = model->preview();
    const float width = look.width + (shown ? Look::previewWidth : 0);
    const float height = shown ? look.listHeight(model->visibleRows()) : heightOf(pages.back());
    const bool glass = model->glass() != GlassSetting::none;
    const std::optional<Color> tint = colorOf(model->config().tint);
    VStack({.spacing = 0},
        [&] {
            field();
            HStack({.alignment = VerticalAlignment::Top, .spacing = 0},
                [&] {
                    lists(height);
                    if (shown)
                        preview(*shown, height);
                })
                .frame({.width = width - 2 * Look::padding, .height = height, .alignment = Alignment::TopLeading})
                .clipped();
            if (!notice.empty()) {
                HStack({.alignment = VerticalAlignment::Center, .spacing = 8},
                    [&] {
                        Image({.systemName = model->marking() ? "checkmark.circle.fill" : "exclamationmark.triangle.fill"}).foregroundStyle(ShapeStyle::Secondary);
                        Text(notice).lineLimit(1).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                    })
                    .font(face(props.model, 12))
                    .foregroundStyle(ShapeStyle::Secondary)
                    .padding(Edge::Set::Horizontal, 14)
                    .frame({.height = Look::noticeHeight});
            }
        })
        .padding(Edge::Set::Horizontal, Look::padding)
        .frame({.width = width})
        .background(glass ? ShapeStyle(Color::Clear) : ShapeStyle::Background, RoundedRectangle{look.panelRadius()})
        .glassEffect(!glass ? Glass::Identity
                     : tint ? Glass::Regular.tint(tint->withOpacity(0.45f))
                            : Glass::Regular,
            RoundedRectangle{look.panelRadius()})
        .animation(Animation::snappy(0.2f), height)
        .animation(Animation::snappy(0.28f), width)
        .scaleEffect(model->settled.get() ? 1.0f : 0.97f, UnitPoint::Top)
        .padding(Look::margin)
        .frame({.maxWidth = infinity, .maxHeight = infinity, .alignment = Alignment::Top})
        .preferredColorScheme(model->appearance())
        .onChange(appearsActive.get(), [model](bool, bool active) {
            if (!active)
                model->hide();
        });
}

} // namespace launcher
