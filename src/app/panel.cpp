#include "app/panel.h"

#include "app/colors.h"
#include "app/keys.h"
#include "aui_syntax.h"
#include "core/shown_path.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <ranges>
#include <string>

using namespace aui;

namespace launcher {
namespace {

// The owner's font, or the system's.
Font face(const PanelModel* model, float size, Font::Weight weight = Font::Weight::Regular) {
    const std::string& family = model->font();
    return family.empty() ? Font::system(size, weight) : Font::custom(family, size).weight(weight);
}

// Such as a number, not an emoji or special character.
bool isPlain(const std::string& symbol) {
    return std::ranges::all_of(symbol, [](char c) { return static_cast<unsigned char>(c) < 128; });
}

// An item's picture, or a symbol where it has none.
void picture(const NSImage& image, const std::string& symbol, float size, ShapeStyle style) {
    if (image) {
        Image(image).resizable().frame({.width = size, .height = size});
    } else if (!symbol.empty() && std::ranges::none_of(symbol, [](char c) { return c >= 'a' && c <= 'z'; })) {
        // Any other characters, such as an emoji or a number.
        // An emoji is a third wider than its font's size, and must not end in dots. That is mostly empty room.
        const float part = isPlain(symbol) ? 0.72f : 0.84f;
        Text(symbol).font(Font::system(size * part)).lineLimit(1).fixedSize().frame({.width = size, .height = size});
    } else {
        Image({.systemName = symbol.empty() ? Str("puzzlepiece.extension") : Str(symbol)})
            .font(Font::system(size * 0.56f, Font::Weight::Medium))
            .foregroundStyle(style)
            .frame({.width = size, .height = size});
    }
}

// AUI's have keywords and texts in nearly the same red.
SyntaxTheme codeColors() {
    SyntaxTheme theme = SyntaxTheme::automatic();
    theme[SyntaxToken::String] = Color::Orange;
    theme[SyntaxToken::Function] = Color::Cyan;
    return theme;
}

// Colors for Lua, none for other text.
struct Code {
    bool lua;
    std::uint32_t operator()(Str line, std::uint32_t state, SyntaxLineWriter& out) const {
        return lua ? SyntaxGrammar::lua()(line, state, out) : 0;
    }
    bool operator==(const Code&) const = default;
};

// Of the selected row.
Color highlight(const Look& look) { return colorOf(look.highlight).value_or(Color::Primary.withOpacity(0.12f)); }

ShapeStyle text(const Look& look) { return colorOf(look.text).value_or(Color::Primary); }
ShapeStyle secondary(const Look& look) { return colorOf(look.secondaryText).value_or(Color::Secondary); }

// A text in one line. A path that is too long loses whole folders from its middle: the first one that fits the room is shown.
void oneLine(const std::string& text, Font font, ShapeStyle style, TextTruncationMode otherwise, bool pathAfter = false) {
    const std::vector<std::string> shorter = shorterPaths(text, pathAfter);
    if (shorter.empty()) {
        Text(text).font(font).foregroundStyle(style).lineLimit(1).truncationMode(otherwise);
        return;
    }
    ViewThatFits(Axis::Horizontal, [&] {
        Text(text);
        for (const std::string& each : shorter)
            Text(each);
    })
        .font(font)
        .foregroundStyle(style)
        .lineLimit(1)
        .truncationMode(TextTruncationMode::Middle);
}

// A picture as part of a row: whole, and never larger than it is.
struct PictureInRow {
    struct Props {
        PanelModel* model;
        std::string file;
        int width, height; // in pixels
        float mostWidth;
        bool operator==(const Props&) const = default;
    } props;
    Environment<&EnvironmentValues::displayScale> displayScale;

    void body() {
        const float scale = std::max(static_cast<float>(displayScale.get()), 1.0f);
        const auto width = static_cast<float>(props.width), height = static_cast<float>(props.height);
        const float part = std::min({1.0f, props.mostWidth * scale / width, Look::pictureHeight * scale / height});
        // Whole pixels, so that one in its own size is as sharp as it is.
        const float shownWidth = std::max(std::round(width * part), 1.0f), shownHeight = std::max(std::round(height * part), 1.0f);
        const CGSize size{shownWidth / scale, shownHeight / scale};
        const RoundedRectangle shape{std::min(6.0f, static_cast<float>(std::min(size.width, size.height)) / 4)};
        const NSImage image = props.model->pictureInRow(props.file, static_cast<int>(std::max(shownWidth, shownHeight)));
        ZStack([&] {
            shape.fill(Color::Primary.withOpacity(image ? 0.0f : 0.06f));
            if (image)
                Image(image).resizable().clipShape(shape);
            shape.strokeBorder(Color::Primary.withOpacity(0.12f), 1);
        }).frame({.width = size.width, .height = size.height});
    }
};

constexpr const char* rowSpace = "rows";

struct RowView {
    struct Props {
        PanelModel* model;
        Look look;
        size_t index;
        std::optional<uint64_t> page; // only in a list with content
        ExtensionContent content;
        NSImage image;
        std::string title, subtitle, symbol, color, tag, accessory;
        double progress = -1;
        bool marked = false, pinned = false, running = false, more = false;
        bool chevron = false; // the room for it, so that nothing moves when another row is selected
        bool plain = false; // without the room for a picture
        bool selected = false; // only told where it changes something
        bool operator==(const Props&) const = default;
    } props;

    std::optional<Color> own() const { return props.selected ? colorOf(props.look.highlightText) : std::nullopt; }
    ShapeStyle secondary() const {
        const auto color = own();
        return color ? ShapeStyle(color->withOpacity(0.7)) : launcher::secondary(props.look);
    }
    ShapeStyle usualStyle() const {
        const auto color = own();
        return color ? ShapeStyle(*color) : text(props.look);
    }

    void body() {
        if (props.content.empty())
            usual();
        else
            content();
    }

    void interactive(ViewRef&& row) {
        auto&& ready = std::move(row)
            .contentShape(Rectangle{})
            .onHover([this](bool inside) {
                if (inside)
                    props.model->point(props.index);
            })
            .onClick([this](const ClickEvent& click) { props.model->click(props.index, click.modifiers); });
        if (props.page)
            std::move(ready).onGeometryChange(
                [selected = props.selected](const GeometryProxy& proxy) {
                    return std::pair(proxy.frame(CoordinateSpace::named(rowSpace)), selected);
                },
                [this](const std::pair<CGRect, bool>& now) {
                    props.model->measuredRow(*props.page,
                        {props.index, static_cast<float>(now.first.origin.y), static_cast<float>(now.first.size.height)}, now.second);
                });
    }

    // What the row is about, large, and the rest small beside it.
    void content() {
        const Look& look = props.look;
        const bool picture = !props.content.image.empty(), files = !props.content.files.empty();
        const bool path = !files && !picture && !shorterPaths(props.content.text).empty();
        interactive(HStack({.alignment = files || path ? VerticalAlignment::Center : picture ? VerticalAlignment::Top : VerticalAlignment::FirstTextBaseline, .spacing = 12},
            [&] {
                if (files)
                    this->files();
                else if (picture)
                    View<PictureInRow>(PictureInRow::Props{props.model, props.content.image, props.content.width,
                        props.content.height, look.pictureWidth()});
                else if (path)
                    oneLine(props.content.text, face(props.model, look.titleSize), usualStyle(), TextTruncationMode::Tail);
                else
                    Text(props.content.text).font(face(props.model, look.titleSize)).lineLimit(props.content.lines);
                Spacer(0);
                VStack({.alignment = HorizontalAlignment::Trailing, .spacing = 3}, [&] {
                    HStack({.alignment = VerticalAlignment::Center, .spacing = 5}, [&] {
                        if (props.pinned)
                            Image({.systemName = "pin.fill"}).font(Font::system(10));
                        if (!props.accessory.empty())
                            Text(props.accessory).font(face(props.model, 12)).monospacedDigit().lineLimit(1);
                    });
                    if (!files && !props.subtitle.empty())
                        Text(props.subtitle).font(face(props.model, 11)).monospacedDigit().lineLimit(1);
                })
                    .foregroundStyle(secondary())
                    .fixedSize();
                if (props.chevron)
                    chevron();
            })
            .foregroundStyle(usualStyle())
            .padding(Edge::Set::Horizontal, 12)
            .padding(Edge::Set::Vertical, look.contentPadding())
            .frame({.maxWidth = infinity}));
    }

    // Its icon and names, and what is gone of it.
    void files() {
        const Look& look = props.look;
        const std::vector<std::string>& paths = props.content.files;
        const RowFiles::Seen& seen = props.model->filesInRow(paths);
        const bool gone = seen.missing == paths.size();
        // From the name, so that the room is right before the picture is there.
        const float size = look.iconSize + (paths.size() == 1 && RowFiles::isPicture(paths.front()) ? 12.0f : 0.0f);
        if (seen.picture)
            Image(seen.image).resizable().scaledToFill().frame({.width = size, .height = size}).clipShape(RoundedRectangle{6});
        else
            ZStack([&] {
                if (seen.image || gone)
                    picture(seen.image, gone ? "questionmark.circle" : "", look.iconSize, secondary());
            }).frame({.width = size, .height = size});
        std::string below = props.subtitle;
        if (seen.missing)
            below = (gone ? "Not found" : std::format("{} of {} not found", seen.missing, paths.size())) +
                    (below.empty() ? "" : " \u00B7 " + below);
        VStack({.alignment = HorizontalAlignment::Leading, .spacing = 2}, [&] {
            Text(props.title)
                .font(face(props.model, look.titleSize, Font::Weight::Medium))
                .foregroundStyle(gone ? secondary() : usualStyle())
                .lineLimit(paths.size() == 1 ? 1 : 2);
            if (!below.empty())
                oneLine(below, face(props.model, 11), secondary(), TextTruncationMode::Middle, true);
        });
    }

    void chevron() const {
        Image({.systemName = "chevron.right"})
            .font(Font::system(11, Font::Weight::Semibold))
            .foregroundStyle(secondary())
            .opacity(props.more ? 1 : 0);
    }

    void usual() {
        const Look& look = props.look;
        interactive(HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
            [&] {
                if (const auto color = colorOf(props.color))
                    RoundedRectangle{look.iconSize / 4}
                        .fill(*color)
                        .frame({.width = look.iconSize - 4, .height = look.iconSize - 4})
                        .padding(2);
                else if (!props.tag.empty())
                    tag();
                else if (!props.plain)
                    picture(props.image, props.symbol, look.iconSize, secondary());
                const auto texts = [&] {
                    HStack({.alignment = VerticalAlignment::Center, .spacing = 6}, [&] {
                        oneLine(props.title, face(props.model, look.titleSize, Font::Weight::Medium), usualStyle(), TextTruncationMode::Tail);
                        // As below an open program in the Dock.
                        if (props.running)
                            Circle{}.fill(secondary()).frame({.width = 4, .height = 4});
                        if (look.inOneLine && !props.subtitle.empty())
                            subtitle();
                    });
                    if (!look.inOneLine && !props.subtitle.empty())
                        subtitle();
                };
                const auto line = [&] {
                    VStack({.alignment = HorizontalAlignment::Leading, .spacing = 1}, texts)
                        .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                    if (!props.accessory.empty())
                        Text(props.accessory)
                            .font(face(props.model, 12))
                            .monospacedDigit()
                            .foregroundStyle(secondary())
                            .lineLimit(1);
                    if (props.marked)
                        Image({.systemName = "checkmark.circle.fill"}).foregroundStyle(Color::Accent);
                    if (props.pinned)
                        Image({.systemName = "pin.fill"}).font(Font::system(11)).foregroundStyle(secondary());
                };
                if (props.progress < 0)
                    line();
                else
                    // Below all of it, so that no text changes how long the bar is.
                    VStack({.alignment = HorizontalAlignment::Leading, .spacing = 2}, [&] {
                        HStack({.alignment = VerticalAlignment::Center, .spacing = 12}, line);
                        ProgressView(props.progress).controlSize(ControlSize::Mini);
                    });
                if (props.chevron)
                    chevron();
            })
            .foregroundStyle(usualStyle())
            .padding(Edge::Set::Horizontal, 10)
            .frame({.maxWidth = infinity})
            .frame({.height = look.rowHeight}));
    }

    // As wide for one letter as for four, so that the titles begin at the same place.
    void tag() const {
        const Look& look = props.look;
        Text(props.tag)
            .font(face(props.model, look.titleSize - 2, Font::Weight::Semibold))
            .foregroundStyle(usualStyle())
            .lineLimit(1)
            .frame({.width = look.titleSize * 2.9f, .height = look.titleSize * 1.5f})
            .background(own().value_or(Color::Primary).withOpacity(0.1), RoundedRectangle{look.titleSize * 0.45f});
    }

    void subtitle() const {
        oneLine(props.subtitle, face(props.model, 11), secondary(), TextTruncationMode::Middle, true);
    }
};

// What the panel is made of: the glass, or a color with a border.
struct Surface {
    struct Border {
        std::optional<Color> color;
        float radius;
        bool operator==(const Border&) const = default;
        void operator()() const {
            if (color)
                RoundedRectangle{radius}.strokeBorder(*color, 1);
        }
    };
    ShapeStyle ink, background;
    std::optional<Material> material; // below the background color
    Glass glass;
    Border border;
    bool operator==(const Surface& other) const {
        const auto same = [](const std::optional<Material>& a, const std::optional<Material>& b) {
            return a.has_value() == b.has_value() && (!a || a->radius == b->radius);
        };
        return ink == other.ink && background == other.background && same(material, other.material) &&
               glass.variant == other.glass.variant && glass.tintColor == other.glass.tintColor && border == other.border;
    }

    explicit Surface(const Config& config)
        : ink(text(Look(config))), background(Color::Clear), glass(Glass::Identity), border{{}, Look(config).panelRadius()} {
        if (config.glass == GlassSetting::none) {
            const std::optional<Color> color = colorOf(config.background);
            background = color.value_or(ShapeStyle::Background.color);
            if (config.blur) {
                material = Material::UltraThin.blurRadius(static_cast<float>(config.blur));
                // A color that lets nothing through would hide it.
                background = !color ? Color::Clear : color->opacity < 1 ? *color : color->withOpacity(0.5);
            }
            border.color = colorOf(config.border);
        } else {
            const std::optional<Color> tint = colorOf(config.tint);
            glass = tint ? Glass::Regular.tint(*tint) : Glass::Regular;
        }
    }

    // Of the pills: it grows and glows where it is pressed. The panel itself does not.
    Surface pressable() const {
        Surface other = *this;
        other.glass = glass.interactive();
        return other;
    }

    // Of the field and rows, and of each pill.
    template <class Shape> ViewRef&& behind(ViewRef&& view, Shape shape) const {
        return material ? std::move(view).background(background, shape).background(*material, shape).glassEffect(glass, shape)
                        : std::move(view).background(background, shape).glassEffect(glass, shape);
    }
};

// Work that goes on or has just ended, above the panel. A click opens the pill, over the panel, to say all of it.
struct TaskView {
    struct Props {
        PanelModel* model;
        uint64_t id;
        Activity::State state;
        std::string title, text, details;
        bool file, copy;
        double progress;
        bool open;
        Surface surface;
        bool operator==(const Props&) const = default;
    } props;

    void head() {
        const bool running = props.state == Activity::State::running;
        HStack({.alignment = VerticalAlignment::Center, .spacing = 8}, [&] {
            HStack({.alignment = VerticalAlignment::Center, .spacing = 8}, [&] {
                if (!running)
                    Image({.systemName = props.state == Activity::State::failed ? "exclamationmark.triangle.fill" : "checkmark.circle.fill"})
                        .foregroundStyle(ShapeStyle::Secondary);
                else if (props.progress < 0)
                    ProgressView().controlSize(ControlSize::Small);
                Text(props.title).font(face(props.model, props.open ? 13 : 12, Font::Weight::Medium)).lineLimit(1);
                if (running && props.progress >= 0 && !props.open)
                    ProgressView(props.progress).controlSize(ControlSize::Small).frame({.width = 72});
                const std::string percent = running && props.progress >= 0 ? std::format("{:.0f} %", props.progress * 100) : "";
                if (const std::string& said = percent.empty() ? props.text : percent; !said.empty() && !props.open)
                    Text(said)
                        .font(face(props.model, 12))
                        .monospacedDigit()
                        .foregroundStyle(ShapeStyle::Secondary)
                        .lineLimit(1)
                        .layoutPriority(1);
                if (props.open)
                    Spacer();
            })
                .contentShape(Rectangle{})
                .onClick([this] { props.model->togglePill(props.id); });
            Image({.systemName = "xmark.circle.fill"})
                .foregroundStyle(ShapeStyle::Secondary)
                .contentShape(Rectangle{})
                .onClick([this] { props.model->dropPill(props.id); });
        })
            .frame({.height = Look::taskHeight});
    }

    void all() {
        VStack({.alignment = HorizontalAlignment::Leading, .spacing = 8}, [&] {
            if (props.state == Activity::State::running && props.progress >= 0)
                ProgressView(props.progress);
            // At the end the details say it.
            if (!props.text.empty() && (props.details.empty() || props.state != Activity::State::done))
                Text(props.text).font(face(props.model, 12)).foregroundStyle(ShapeStyle::Secondary).lineLimit(4);
            size_t shown = 0;
            for (const auto part : std::views::split(std::string_view(props.details), '\n')) {
                const std::string_view line(part.begin(), part.end());
                if (line.empty() || ++shown > 8)
                    continue;
                const size_t tab = line.find('\t');
                if (tab == std::string_view::npos) {
                    Text(std::string(line)).font(face(props.model, 12)).lineLimit(3);
                    continue;
                }
                HStack({.alignment = VerticalAlignment::FirstTextBaseline, .spacing = 8}, [&] {
                    Text(std::string(line.substr(0, tab))).font(face(props.model, 12)).foregroundStyle(ShapeStyle::Secondary);
                    Spacer();
                    Text(std::string(line.substr(tab + 1))).font(face(props.model, 17, Font::Weight::Semibold)).monospacedDigit().lineLimit(1);
                });
            }
            HStack({.spacing = 8}, [&] {
                Spacer();
                if (props.copy || !props.details.empty())
                    Button("Copy", [this] { props.model->copyOf(props.id); });
                if (props.file) {
                    Button("Show in Folder", [this] { props.model->openFileOf(props.id, true); });
                    Button("Open", [this] { props.model->openFileOf(props.id, false); });
                }
                if (props.state == Activity::State::running)
                    Button("Stop", [this] { props.model->stopTask(props.id); });
            });
        })
            .padding(Edge::Set::Bottom, 12)
            .transition(Transition::opacity);
    }

    void body() {
        props.surface.behind(VStack({.alignment = HorizontalAlignment::Leading, .spacing = 0}, [&] {
            head();
            if (props.open)
                all();
        })
            .padding(Edge::Set::Horizontal, props.open ? 16 : 12)
            .frame({.width = props.open ? Look::openTaskWidth : FixedFrame{}.width})
            .clipShape(RoundedRectangle{Look::taskHeight / 2}), RoundedRectangle{Look::taskHeight / 2});
    }
};

// A symbol on the glass that it lies on: a faint circle below the pointer, and it grows a little while it is pressed.
struct QuietButton {
    PanelModel* model;

    void makeBody(const ButtonStyleConfiguration& configuration) const {
        const bool pressed = configuration.isPressed, hovered = configuration.isHovered();
        configuration.label()
            .frame({.width = 26, .height = 26})
            .contentShape(Rectangle{})
            .background(Color::Primary.withOpacity(pressed ? 0.2 : hovered ? 0.1 : 0), RoundedRectangle{13})
            .scaleEffect(pressed ? 1.12f : 1.0f)
            .animation(model->motion(0.2f), std::pair(pressed, hovered));
    }
};

// What an extension shows above the panel, such as what plays.
struct PillView {
    struct Props {
        PanelModel* model;
        size_t number;
        NSImage picture;
        std::string symbol, title, subtitle, accessory;
        double progress;
        struct Button {
            size_t action;
            std::string symbol;
            bool operator==(const Button&) const = default;
        };
        std::vector<Button> buttons;
        bool click; // there is something for it
        Surface surface;
        bool operator==(const Props&) const = default;
    } props;
    State<CGPoint> pointer;
    State<bool> hovered = false;

    void button(size_t action, const std::string& symbol) {
        Button([this, action] { props.model->pressPill(props.number, action); }, [&] {
            Image({.systemName = symbol})
                .font(Font::system(12))
                .contentTransition(ContentTransition::symbolEffect(SymbolEffect::Replace));
        }).buttonStyle(QuietButton{props.model});
    }

    // Light on the glass that follows the pointer.
    void glow() {
        constexpr float radius = 70;
        ZStack({.alignment = Alignment::TopLeading}, [&] {
            Circle{}
                .fill(RadialGradient({{Color::White.withOpacity(0.26), 0}, {Color::White.withOpacity(0.09), 0.45f}, {Color::White.withOpacity(0), 1}},
                    UnitPoint::Center, 0, radius))
                .frame({.width = 2 * radius, .height = 2 * radius})
                .offset(pointer.get().x - radius, pointer.get().y - radius)
                .opacity(hovered.get() ? 1 : 0)
                .animation(props.model->motion(0.3f), hovered.get());
        })
            .frame({.maxWidth = infinity, .alignment = Alignment::Leading})
            // Otherwise it would be as high as the light, and that beside the pointer.
            .frame({.height = Look::taskHeight, .alignment = Alignment::Top})
            .allowsHitTesting(false);
    }

    void body() {
        props.surface.behind(HStack({.alignment = VerticalAlignment::Center, .spacing = 8}, [&] {
            HStack({.alignment = VerticalAlignment::Center, .spacing = 8}, [&] {
                if (props.picture)
                    Image(props.picture).resizable().scaledToFill().frame({.width = 24, .height = 24}).clipShape(RoundedRectangle{7});
                else if (!props.symbol.empty())
                    Image({.systemName = props.symbol}).foregroundStyle(ShapeStyle::Secondary).frame({.width = 24, .height = 24});
                Text(props.title).font(face(props.model, 12, Font::Weight::Medium)).lineLimit(1).layoutPriority(1);
                if (!props.subtitle.empty())
                    Text(props.subtitle).font(face(props.model, 12)).foregroundStyle(ShapeStyle::Secondary).lineLimit(1);
                if (props.progress >= 0)
                    ProgressView(props.progress).controlSize(ControlSize::Small).frame({.width = 56});
                if (!props.accessory.empty())
                    Text(props.accessory).font(face(props.model, 12)).monospacedDigit().foregroundStyle(ShapeStyle::Secondary).lineLimit(1).layoutPriority(2);
            })
                .contentShape(Rectangle{})
                .onClick([this] {
                    if (props.click)
                        props.model->pressPill(props.number, 0);
                });
            if (!props.buttons.empty())
                HStack({.alignment = VerticalAlignment::Center, .spacing = 2}, [&] {
                    ForEach(props.buttons, &Props::Button::action, [this](const Props::Button& each) { button(each.action, each.symbol); });
                });
        })
            // The picture's corners follow the pill's.
            .padding(Edge::Set::Leading, props.picture || !props.symbol.empty() ? 5 : 12)
            .padding(Edge::Set::Trailing, props.buttons.empty() ? 12 : 6)
            .frame({.height = Look::taskHeight})
            .background([&] { glow(); })
            .clipShape(RoundedRectangle{Look::taskHeight / 2})
            .onContinuousHover([this](const HoverPhase& phase) {
                hovered = phase.kind == HoverPhase::Kind::Active;
                if (hovered.get())
                    pointer = phase.location;
            }), RoundedRectangle{Look::taskHeight / 2});
    }
};

struct TileView {
    struct Props {
        PanelModel* model;
        Look look;
        size_t index, columns;
        NSImage image;
        std::string title, symbol, color, accessory;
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
                        // A character has empty room around it already.
                        picture(props.image, props.symbol, std::min(width, height) * (props.image || isPlain(props.symbol) ? 0.68f : 0.86f),
                            secondary(look));
                })
                    .frame({.width = width - 8, .height = height - 8 - (named ? Look::tileCaption : 0)})
                    .overlay(Alignment::BottomTrailing, [&] {
                        if (named && !props.accessory.empty())
                            Text(props.accessory)
                                .font(face(props.model, 10, Font::Weight::Medium))
                                .foregroundStyle(Color::White)
                                .lineLimit(1)
                                .padding(Edge::Set::Horizontal, 6)
                                .padding(Edge::Set::Vertical, 2)
                                .background(Color::Black.withOpacity(0.65), Capsule{})
                                .padding(5);
                    });
                if (named)
                    Text(props.title)
                        .font(face(props.model, 11))
                        .foregroundStyle(secondary(look))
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
            .onClick([this](const ClickEvent& click) { props.model->click(props.index, click.modifiers); });
    }
};

} // namespace

bool Panel::cursorAtEnd() const {
    const std::optional<TextSelection> at = cursor.get();
    return !at || (at->isInsertion() && at->indices.lowerBound >= props.model->query.get().size());
}

// Also when the end of the text is selected, as after an action that can be done again.
bool Panel::reachesEnd() const {
    const std::optional<TextSelection> at = cursor.get();
    return !at || at->indices.upperBound >= props.model->query.get().size();
}

bool Panel::cursorAtStart() const {
    const std::optional<TextSelection> at = cursor.get();
    return props.model->query.get().empty() || (at && at->isInsertion() && at->indices.lowerBound == 0);
}

void Panel::field() {
    PanelModel* model = props.model;
    const Look look = model->look();
    const Session::Page& page = model->pages().back();
    HStack({.alignment = VerticalAlignment::Center, .spacing = 12},
        [&] {
            // The row a page was opened from takes the magnifying glass's place.
            ZStack([&] {
                if (model->busy.get())
                    ProgressView().controlSize(ControlSize::Small).transition(Transition::opacity);
                else if (page.origin)
                    ZStack([&] {
                        picture(model->icon(*page.origin), page.origin->symbol, 26, secondary(look));
                    }).transition(Transition::scale(0.6f).combined(Transition::opacity));
                else
                    Image({.systemName = "magnifyingglass"})
                        .font(Font::system(20, Font::Weight::Medium))
                        .foregroundStyle(secondary(look))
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
                .foregroundStyle(text(look))
                .font(face(props.model, 22))
                .focused(focused)
                .onAppear([this] { focused = true; })
                .onChange(model->asked.get(), [this](int, int) { focused = true; })
                .onChange(model->written.get(),
                    [this, model](int, int) {
                        const size_t size = model->query.get().size();
                        const size_t from = std::exchange(model->selectsFrom, std::nullopt).value_or(size);
                        cursor = from < size ? TextSelection(TextSelection::Range{from, size}) : TextSelection(size);
                    })
                .onKeyPress(KeyPress::Phases::Down | KeyPress::Phases::Repeat, [this](const KeyPress& press) {
                    return key(press) ? KeyPress::Result::Handled : KeyPress::Result::Ignored;
                });
            // Small tiles have no names of their own.
            if (model->columns() > 6)
                Text(model->rows()[model->selected.get()].title)
                    .font(face(props.model, 13))
                    .foregroundStyle(secondary(look))
                    .lineLimit(1);
            if (const ExtensionRow* const offered = model->offers()) {
                Text("Tab")
                    .font(face(props.model, 11, Font::Weight::Medium))
                    .foregroundStyle(secondary(look));
                const Binding<int> chosen(
                    [model] {
                        const ExtensionRow* const now = model->offers();
                        return now ? static_cast<int>(now->chosen) : 0;
                    },
                    [model](int choice) { model->offer(static_cast<size_t>(choice)); });
                Picker("", chosen, [&] {
                    for (int i = 0; const ExtensionAction& choice : offered->choices)
                        Text(choice.title).tag(i++);
                })
                    .pickerStyle(PickerStyle::Tabs)
                    .labelsHidden()
                    .fixedSize();
            }
        })
        .padding(Edge::Set::Horizontal, 12)
        .frame({.height = Look::fieldHeight});
}

bool Panel::key(const KeyPress& press) {
    PanelModel* model = props.model;
    std::string shortcut = shortcutOf(press);
    if (shortcut.empty())
        return false;
    const bool tiles = model->columns() && reachesEnd();
    const auto& own = model->config().keys;
    constexpr std::string_view shift = "shift+";
    if (tiles && !own.contains(shortcut)) {
        // Shift may be held to keep pasting; the arrows still move the grid, as up and down do.
        std::string_view direction = shortcut;
        if (direction.starts_with(shift))
            direction.remove_prefix(shift.size());
        if (direction == "right")
            return model->move(1), true;
        // As long as there is one before.
        if (direction == "left" && model->selected.get())
            return model->move(-1), true;
    }
    // These belong to the text as long as the cursor can go there.
    if ((shortcut == "right" && !cursorAtEnd()) || (shortcut == "left" && !cursorAtStart()) ||
        (shortcut == "backspace" && !model->query.get().empty()))
        return false;
    // Once for each press, however long it is held.
    if (press.phase == KeyPress::Phases::Repeat && model->doesAgain(shortcut))
        return true;
    if (model->press(shortcut))
        return true;
    // With Shift too, except for what selects text.
    if (own.contains(shortcut) || !shortcut.starts_with(shift))
        return false;
    shortcut.erase(0, shift.size());
    for (const std::string_view name : {"enter", "escape", "tab", "up", "down", "pageup", "pagedown"}) {
        if (shortcut == name)
            return model->press(shortcut);
    }
    return false;
}

namespace {

// A row of a page and where it stands, for a list that builds only some of them.
struct Place {
    size_t index;
    const Row* row;
};

std::vector<Place> placesOf(const Session::Page& page) {
    std::vector<Place> places;
    places.reserve(page.rows.size());
    for (const Row& row : page.rows)
        places.push_back({places.size(), &row});
    return places;
}

} // namespace

// The selected row stops above the panel's round corners; what is scrolled passes below.
constexpr auto edgeRoom = [] { Rectangle{}.fill(Color::Clear).frame({.height = Look::padding}); };

void Panel::list(const Session::Page& page, bool top, float height) {
    PanelModel* model = props.model;
    const Look look = model->look();
    size_t selected = top ? model->selected.get() : model->pages()[size_t(&page - model->pages().data()) + 1].left;
    // The rows of a page below can have become fewer.
    selected = page.rows.empty() ? 0 : std::min(selected, page.rows.size() - 1);
    // By place, not by item: with every letter the rows are other ones, at once and without moving.
    const std::vector<Place> rows = placesOf(page);
    const bool actions = page.kind == Session::Page::Kind::actions;
    const auto more = [](const Row& row) { return row.actions.size() > 1 || row.asks; };
    const bool chevron = std::ranges::any_of(page.rows, more);
    // Then rows have different heights, and tell them.
    const bool content = PanelModel::showsContent(page);
    // Only for the rows near those in sight, whose icons are read then: there can be hundreds.
    const auto show = [&](const Place& place) {
        const Row& row = *place.row;
        const bool isSelected = place.index == selected;
        View<RowView>(RowView::Props{.model = model,
            .look = look,
            .index = place.index,
            .page = content ? std::optional(page.id) : std::nullopt,
            .content = row.extension.content,
            .image = row.extension.content.empty() ? model->icon(row) : NSImage(),
            .title = row.title,
            .subtitle = row.subtitle,
            .symbol = row.symbol,
            .color = row.color,
            .tag = row.tag,
            .accessory = actions && !row.actions.empty() ? shownShortcut(row.actions.front().shortcut) : row.accessory,
            .progress = row.progress,
            .marked = model->marked(row),
            .pinned = row.pinned,
            .running = row.running,
            .more = isSelected && more(row),
            .chevron = chevron,
            .plain = row.plain,
            .selected = (content || !look.highlightText.empty()) && isSelected});
    };
    PanelModel::Band band{selected, static_cast<float>(selected) * (look.rowHeight + Look::rowSpacing), look.rowHeight};
    if (content) {
        if (const PanelModel::Band known = model->band(page.id); known.height > 0)
            band = known;
    }
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            ZStack({.alignment = Alignment::Top}, [&] {
                // One highlight that glides, below the rows.
                if (!rows.empty())
                    RoundedRectangle{look.rowRadius}
                        .fill(highlight(look))
                        .frame({.height = band.height})
                        .offset(0, band.top)
                        .animation(props.model->motion(0.14f), band.row);
                LazyVStack({.spacing = Look::rowSpacing}, [&] { ForEach(rows, &Place::index, show); })
                    .onGeometryChange(
                        [id = content ? std::optional(page.id) : std::nullopt](const GeometryProxy& proxy) {
                            return std::pair(id, static_cast<float>(proxy.size.height));
                        },
                        [model](const std::pair<std::optional<uint64_t>, float>& now) {
                            if (now.first)
                                model->measuredList(*now.first, now.second);
                        });
            }).coordinateSpace(CoordinateSpace::named(rowSpace));
        })
            .safeAreaInset(VerticalEdge::Bottom, {.spacing = 0}, edgeRoom)
            .frame({.height = height})
            // Not for the pointer: the rows would move away below it.
            .onChange(selected, [proxy, model](size_t, size_t now) {
                if (!model->pointed())
                    proxy.scrollTo(now);
            })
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
    const std::vector<Place> places = placesOf(page);
    const auto show = [&](const Place& place) {
        const Row& row = *place.row;
        View<TileView>(TileView::Props{.model = model,
            .look = look,
            .index = place.index,
            .columns = columns,
            .image = model->tile(row),
            .title = row.title,
            .symbol = row.symbol,
            .color = row.color,
            .accessory = row.accessory});
    };
    const float width = look.tileWidth(columns), tall = look.tileHeight(columns);
    const std::vector<GridItem> grid(columns, GridItem{.size = GridItem::Size::fixed(width), .spacing = Look::tileSpacing});
    ScrollViewReader([&](ScrollViewProxy proxy) {
        ScrollView([&] {
            ZStack({.alignment = Alignment::TopLeading}, [&] {
                RoundedRectangle{look.rowRadius}
                    .fill(highlight(look))
                    .frame({.width = width, .height = tall})
                    .offset(static_cast<float>(selected % columns) * (width + Look::tileSpacing),
                        static_cast<float>(selected / columns) * (tall + Look::tileSpacing))
                    .animation(props.model->motion(0.14f), selected);
                LazyVGrid(grid, {.alignment = HorizontalAlignment::Leading, .spacing = Look::tileSpacing}, [&] { ForEach(places, &Place::index, show); });
            })
                .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
        })
            .safeAreaInset(VerticalEdge::Bottom, {.spacing = 0}, edgeRoom)
            .frame({.height = height})
            .onChange(selected, [proxy, model](size_t, size_t now) {
                if (!model->pointed())
                    proxy.scrollTo(now);
            })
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
    if (PanelModel::showsContent(page)) {
        if (const std::optional<float> known = props.model->contentHeight(page.id))
            return std::min(most, *known + Look::padding);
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
                        picture(shown.image, shown.symbol, 96, secondary(look));
                    else
                        Image(shown.image).resizable().scaledToFit().clipShape(RoundedRectangle{8});
                }).frame({.maxWidth = infinity, .maxHeight = infinity});
            } else {
                ScrollView([&] {
                    Text(shown.text)
                        .font(shown.code ? Font::system(11, Font::Weight::Regular, Font::Design::Monospaced)
                                         : face(props.model, 13))
                        .textDecoration(SyntaxHighlighting(Code{shown.lua}).theme(codeColors()))
                        .padding(10)
                        .frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                })
                    .background(shown.lua ? Color(NSColor::windowBackgroundColor).withOpacity(0.6) : Color::Primary.withOpacity(0.05),
                        RoundedRectangle{look.rowRadius})
                    .clipShape(RoundedRectangle{look.rowRadius})
                    .frame({.maxWidth = infinity, .maxHeight = infinity});
            }
            VStack({.spacing = 3}, [&] {
                Text(shown.title).font(face(props.model, 13, Font::Weight::Semibold)).lineLimit(1);
                if (shown.facts.empty() && !shown.subtitle.empty())
                    Text(shown.subtitle)
                        .font(face(props.model, 11))
                        .foregroundStyle(secondary(look))
                        .lineLimit(2);
                for (const auto& [name, value] : shown.facts) {
                    HStack({.alignment = VerticalAlignment::Top, .spacing = 8}, [&] {
                        Text(name).foregroundStyle(secondary(look)).lineLimit(1).fixedSize();
                        Text(value)
                            .lineLimit(shown.given ? 4 : 1)
                            .multilineTextAlignment(TextAlignment::Trailing)
                            .frame({.maxWidth = infinity, .alignment = Alignment::Trailing});
                    }).font(face(props.model, 11));
                }
            });
        })
        .padding(Edge::Set::Horizontal, look.rowRadius)
        .padding(Edge::Set::Bottom, look.rowRadius)
        .frame({.width = Look::previewWidth, .height = height});
}

void Panel::tasks() {
    PanelModel* model = props.model;
    const Surface surface = Surface(model->config()).pressable();
    std::vector<TaskView::Props> shown;
    size_t more = 0;
    const uint64_t open = model->openPill();
    const std::vector<const Activity*> activities = model->pills();
    // Three in all, with one at least for what goes on.
    std::vector<std::pair<size_t, const ExtensionRow*>> given = model->extensionPills();
    given.resize(std::min(given.size(), activities.empty() ? size_t(3) : size_t(2)));
    for (const Activity* activity : activities) {
        if (shown.size() + given.size() == 3) {
            ++more;
            continue;
        }
        shown.push_back({.model = model,
            .id = activity->id,
            .state = activity->state,
            .title = activity->title,
            .text = activity->text,
            .details = activity->details,
            .file = !activity->file.empty(),
            .copy = !activity->copy.empty(),
            .progress = activity->progress,
            .open = activity->id == open,
            .surface = surface});
    }
    const size_t all = shown.size() + given.size();
    std::vector<PillView::Props> pills;
    for (const auto& [number, pill] : given) {
        PillView::Props& props = pills.emplace_back(PillView::Props{.model = model,
            .number = number,
            .picture = model->pillPicture(number, *pill),
            .symbol = pill->symbol,
            .title = pill->title,
            .subtitle = all == 1 ? pill->subtitle : "", // beside others there is no room
            .accessory = pill->accessory,
            .progress = pill->progress,
            .click = !pill->actions.empty() && pill->actions.front().symbol.empty(),
            .surface = surface});
        for (size_t i = props.click ? 1 : 0; i < pill->actions.size() && props.buttons.size() < 4; ++i) {
            if (!pill->actions[i].symbol.empty())
                props.buttons.push_back({i, pill->actions[i].symbol});
        }
    }
    HStack({.alignment = VerticalAlignment::Top, .spacing = 8}, [&] {
        ForEach(pills, &PillView::Props::number, [&](const PillView::Props& pill) {
            View<PillView>(PillView::Props(pill)).frame({.maxWidth = all == 1 ? 420.0f : 260.0f}).transition(Transition::opacity);
        });
        ForEach(shown, &TaskView::Props::id, [](const TaskView::Props& task) {
            View<TaskView>(TaskView::Props(task)).transition(Transition::opacity);
        });
        if (more)
            Text(std::format("{} more", more))
                .font(face(model, 12))
                .foregroundStyle(ShapeStyle::Secondary)
                .frame({.height = Look::taskHeight})
                .contentShape(Rectangle{})
                .onClick([model] { model->showTasks(); });
    })
        .foregroundStyle(text(model->look()))
        .animation(model->motion(0.25f), shown.size())
        .animation(model->motion(0.35f), open)
        .frame({.maxWidth = model->look().width, .alignment = Alignment::Center})
        .frame({.height = Look::taskRoom, .alignment = Alignment::Top})
        // An open one lies over the panel.
        .zIndex(1);
}

void Panel::body() {
    PanelModel* model = props.model;
    model->beginPictures();
    const std::vector<Session::Page>& pages = model->pages();
    const std::string info = model->info();
    const std::string notice = info.empty() ? model->notice() : info;
    const Look look = model->look();
    const Shown* shown = model->preview();
    const float width = look.width + (shown ? Look::previewWidth : 0);
    const float height = shown ? look.listHeight(model->visibleRows()) : heightOf(pages.back());
    const Surface surface(model->config());
    const auto panel = [&] {
        surface.behind(VStack({.spacing = 0},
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
                            Image({.systemName = !info.empty() || model->picking() ? "info.circle" : model->marking() ? "checkmark.circle.fill" : "exclamationmark.triangle.fill"}).foregroundStyle(secondary(look));
                            Text(notice).lineLimit(1).frame({.maxWidth = infinity, .alignment = Alignment::Leading});
                        })
                        .font(face(props.model, 12))
                        .foregroundStyle(secondary(look))
                        .padding(Edge::Set::Horizontal, 14)
                        .frame({.height = Look::noticeHeight});
                }
            })
            .padding(Edge::Set::Horizontal, Look::padding)
            .frame({.width = width})
            .foregroundStyle(surface.ink)
            // While the height changes the list reaches into the round corners.
            .clipShape(RoundedRectangle{look.panelRadius()})
            .overlay(surface.border), RoundedRectangle{look.panelRadius()})
            .animation(model->motion(0.2f), height)
            .animation(model->motion(0.28f), width);
    };
    VStack({.spacing = 0}, [&] {
        tasks();
        panel();
    })
        .scaleEffect(model->settled.get() ? 1.0f : 0.97f, UnitPoint::Top)
        .padding(Look::margin)
        .frame({.maxWidth = infinity, .maxHeight = infinity, .alignment = Alignment::Top})
        .preferredColorScheme(model->appearance())
        .environment(&EnvironmentValues::accessibilityReduceMotion, !model->config().animations)
        // Also while it is open typing has no other place to go.
        .defaultFocus(focused)
        .onChange(appearsActive.get(), [model](bool, bool active) {
            if (!active && !model->aside())
                model->hide();
        });
    model->endPictures();
}

void PanelSample::body() {
    PanelModel* model = props.model;
    const Look look(model->config());
    const Surface surface(model->config());
    const RowView::Props rows[] = {{.model = model,
                                       .look = look,
                                       .index = 0,
                                       .title = "Selected Row",
                                       .subtitle = "Its second line",
                                       .symbol = "gearshape",
                                       .accessory = "Aa 123",
                                       .more = true,
                                       .chevron = true,
                                       .selected = !look.highlightText.empty()},
        {.model = model,
            .look = look,
            .index = 1,
            .title = "Another Row",
            .subtitle = "The quick brown fox",
            .symbol = "folder",
            .chevron = true}};
    ZStack([&] {
        surface.behind(VStack({.spacing = 0}, [&] {
            HStack({.alignment = VerticalAlignment::Center, .spacing = 12}, [&] {
                Image({.systemName = "magnifyingglass"})
                    .font(Font::system(20, Font::Weight::Medium))
                    .foregroundStyle(secondary(look))
                    .frame({.width = 26, .height = 26});
                Text("Glint").font(face(model, 22)).lineLimit(1);
            })
                .padding(Edge::Set::Horizontal, 12)
                .frame({.maxWidth = infinity, .alignment = Alignment::Leading})
                .frame({.height = Look::fieldHeight});
            ZStack({.alignment = Alignment::Top}, [&] {
                RoundedRectangle{look.rowRadius}.fill(highlight(look)).frame({.height = look.rowHeight});
                VStack({.spacing = Look::rowSpacing}, [&] {
                    ForEach(rows, &RowView::Props::index, [](const RowView::Props& row) { View<RowView>(RowView::Props(row)); });
                });
            });
        })
            .padding(Edge::Set::Horizontal, Look::padding)
            .padding(Edge::Set::Bottom, Look::padding)
            // Rows, corners and texts have their real size; only the width is a smaller one.
            .frame({.maxWidth = look.width * 0.58f})
            .foregroundStyle(surface.ink)
            .overlay(surface.border), RoundedRectangle{look.panelRadius()});
    })
        .padding(Edge::Set::Horizontal, 16)
        .frame({.maxWidth = infinity})
        .frame({.height = height})
        .background([&] {
            if (const NSImage image = model->wallpaper())
                Image(image).resizable().scaledToFill();
            else
                Rectangle{}.fill(LinearGradient(Color::Indigo, Color::Teal, UnitPoint::TopLeading, UnitPoint::BottomTrailing));
        })
        .clipped()
        .allowsHitTesting(false);
}

} // namespace launcher