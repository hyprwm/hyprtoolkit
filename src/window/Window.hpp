#pragma once

#include <hyprtoolkit/window/Window.hpp>
#include <ext-session-lock-v1.hpp>
#include <hyprutils/math/Box.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    struct SWindowCreationData {
        eWindowType                              type = HT_WINDOW_TOPLEVEL;
        std::optional<Hyprutils::Math::Vector2D> preferredSize;
        std::optional<Hyprutils::Math::Vector2D> minSize;
        std::optional<Hyprutils::Math::Vector2D> maxSize;
        bool                                     resizable             = false;
        bool                                     autosize              = false;
        bool                                     inhibitShortcuts      = false;
        bool                                     serverSideDecorations = true;
        std::string                              title                 = "Hyprtoolkit App";
        std::string                              class_                = "hyprtoolkit-app";
        uint32_t                                 prefferedOutputId     = 0;

        // popups
        Hyprutils::Math::Vector2D pos;
        SP<IWindow>               parent;

        // instead of pos: open below this box, or above if there's no room below
        std::optional<Hyprutils::Math::CBox> anchorBox;

        // layers
        uint32_t                  layer         = 0;
        uint32_t                  anchor        = 0;
        int32_t                   exclusiveZone = 0;
        uint32_t                  exclusiveEdge = 0;
        Hyprutils::Math::Vector2D marginTopLeft, marginBottomRight;
        uint32_t                  kbInteractive = 0;
    };
};
