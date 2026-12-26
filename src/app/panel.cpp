#include "app/panel.h"

#include <algorithm>
#include <string>

using namespace aui;

namespace launcher {
namespace {

constexpr float panelRadius = layout::rowRadius + layout::padding;

// An item's picture, or a symbol where it has none.
void picture(const NSImage& image, const std::string& symbol, float size) {
    if (image) {
        Image(image).resizable().frame({.width = size, .height = size});
    } else {
        Image({.systemName = symbol.empty() ? Str("puzzlepiece.extension") : Str(symbol)})
            .font(Font::system(size * 0.56f, Font::Weight::Medium))
            .foregroundStyle(ShapeStyle::Secondary)
            .frame({.width = size, .height = size});
    }
}

struct RowView {
    struct Props {
        PanelModel* model;
        size_t index;
        NSImage image;
        std::string title, subtitle, symbol;
        bool selected, pinned, more;
        bool operator==(const Props&) const = default;
    } props;

    void body() {
        HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
            [&] {
                picture(props.image, props.symbol, 32);
                VStack({.alignment = HorizontalAlignment::Leading, .spacing = 1}, [&] {
                    Text(props.title).font(Font::system(14, Font::Weight::Medium)).lineLimit(1);
                    if (!props.subtitle.empty())
                        Text(props.subtitle)
                            .font(Font::system(11))
                            .foregroundStyle(ShapeStyle::Secondary)
                            .lineLimit(1)
                            .truncationMode(TextTruncationMode::Middle);
                }).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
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
            .background(
                props.selected ? Color::Primary.withOpacity(0.1) : Color::Clear, RoundedRectangle{layout::rowRadius})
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

void Panel::field(const Row* listed) {
    PanelModel* model = props.model;
    HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
        [&] {
            // The item whose actions are listed takes the magnifying glass's place.
            if (listed)
                picture(model->icon(*listed), listed->symbol, 26);
            else
                Image({.systemName = "magnifyingglass"})
                    .font(Font::system(20, Font::Weight::Medium))
                    .foregroundStyle(ShapeStyle::Secondary)
                    .frame({.width = 26, .height = 26});
            TextField("Search",
                Binding<std::string>([model] { return model->query.get(); },
                    [model](std::string text) {
                        if (text != model->query.get())
                            model->setQuery(std::move(text));
                    }),
                cursor)
                .textFieldStyle(TextFieldStyle::Plain)
                .font(Font::system(22))
                .focused(focused)
                .onAppear([this] { focused = true; })
                .onMoveCommand([this, model](MoveCommandDirection direction) {
                    switch (direction) {
                    case MoveCommandDirection::Up: model->move(-1); return KeyPress::Result::Handled;
                    case MoveCommandDirection::Down: model->move(1); return KeyPress::Result::Handled;
                    case MoveCommandDirection::Left:
                        return model->hideActions() ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
                    case MoveCommandDirection::Right:
                        return cursorAtEnd() && model->showActions() ? KeyPress::Result::Handled
                                                                     : KeyPress::Result::Ignored;
                    }
                    return KeyPress::Result::Ignored;
                })
                .onExitCommand([model] {
                    if (!model->hideActions())
                        model->hide();
                })
                .onKeyPress(KeyEquivalent::Return, [model] {
                    model->activate(model->selected.get());
                    return KeyPress::Result::Handled;
                });
        })
        .padding(Edge::Set::Horizontal, 12)
        .frame({.height = layout::fieldHeight});
}

void Panel::list(const Row* listed, float height) {
    PanelModel* model = props.model;
    const size_t selected = model->selected.get();
    // By place, not by item: with every letter the rows are other ones, at once and without moving.
    std::vector<RowView::Props> shown;
    if (listed) {
        for (const RowAction& action : listed->actions)
            shown.push_back({.model = model, .index = shown.size(), .title = action.title, .symbol = action.symbol});
    } else {
        for (const Row& row : model->rows())
            shown.push_back({.model = model,
                .index = shown.size(),
                .image = model->icon(row),
                .title = row.title,
                .subtitle = row.subtitle,
                .symbol = row.symbol,
                .pinned = row.pinned,
                .more = shown.size() == selected && row.actions.size() > 1});
    }
    if (selected < shown.size())
        shown[selected].selected = true;
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            VStack({.spacing = layout::rowSpacing}, [&] {
                ForEach(shown, &RowView::Props::index,
                    [](const RowView::Props& row) { View<RowView>(RowView::Props(row)); });
            }).padding(Edge::Set::Bottom, layout::padding);
        })
            .frame({.height = height})
            .onChange(selected, [proxy](size_t, size_t now) { proxy.scrollTo(now); });
    });
}

void Panel::body() {
    PanelModel* model = props.model;
    const Row* listed = model->listed();
    const std::string notice = model->notice();
    const size_t count = std::min(listed ? listed->actions.size() : model->rows().size(), model->visibleRows());
    const float height = layout::listHeight(count);
    const bool glass = model->glass() != GlassSetting::none;
    VStack({.spacing = 0},
        [&] {
            field(listed);
            if (count)
                list(listed, height);
            if (!notice.empty()) {
                HStack({.alignment = VerticalAlignment::Center, .spacing = 8},
                    [&] {
                        Image({.systemName = "exclamationmark.triangle.fill"}).foregroundStyle(ShapeStyle::Secondary);
                        Text(notice).lineLimit(1).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                    })
                    .font(Font::system(12))
                    .foregroundStyle(ShapeStyle::Secondary)
                    .padding(Edge::Set::Horizontal, 14)
                    .frame({.height = layout::noticeHeight});
            }
        })
        .padding(Edge::Set::Horizontal, layout::padding)
        .frame({.width = layout::width})
        .background(glass ? ShapeStyle(Color::Clear) : ShapeStyle::Background, RoundedRectangle{panelRadius})
        .glassEffect(glass ? Glass::Regular : Glass::Identity, RoundedRectangle{panelRadius})
        .animation(Animation::snappy(0.2f), height)
        .scaleEffect(model->settled.get() ? 1.0f : 0.97f, UnitPoint::Top)
        .padding(layout::margin)
        .frame({.maxWidth = infinity, .maxHeight = infinity, .alignment = Alignment::Top})
        .onChange(appearsActive.get(), [model](bool, bool active) {
            if (!active)
                model->hide();
        });
}

} // namespace launcher
