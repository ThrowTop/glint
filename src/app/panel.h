#pragma once

#include "app/panel_model.h"

namespace launcher {

// The field and, below it on the same glass, the rows of the top page. The pages
// lie side by side and slide.
struct Panel {
    struct Props {
        PanelModel* model;
        bool operator==(const Props&) const = default;
    } props;
    aui::State<std::optional<aui::TextSelection>> cursor;
    aui::FocusState<bool> focused;
    aui::Environment<&aui::EnvironmentValues::appearsActive> appearsActive;

    void body();

private:
    void field();
    void tasks();
    bool key(const aui::KeyPress& press);
    void list(const Session::Page& page, bool top, float height);
    void tiles(const Session::Page& page, bool top, float height);
    float heightOf(const Session::Page& page) const;
    void lists(float height);
    void preview(const Shown& shown, float height);
    bool cursorAtEnd() const;
    bool cursorAtStart() const;
};

} // namespace launcher
