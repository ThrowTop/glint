#pragma once

#include "app/panel_model.h"
#include "core/log.h"

namespace launcher {

// The settings window's page with what went wrong and what extensions print.
struct LogPage {
    struct Props {
        PanelModel* model;
        bool operator==(const Props&) const = default;
    } props;
    aui::State<log::Level> least = log::Level::info;
    aui::State<std::string> said; // what a button did

    void body();
};

} // namespace launcher
