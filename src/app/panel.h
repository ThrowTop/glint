#pragma once

#include "app/panel_model.h"

namespace launcher {

// The field and, below it on the same glass, the rows or the actions of one.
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
    void field(const Row* listed);
    void list(const Row* listed, float height);
    bool cursorAtEnd() const;
};

} // namespace launcher
