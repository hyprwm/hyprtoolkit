#pragma once

#include <hyprtoolkit/window/ContextMenu.hpp>

#include "../helpers/Memory.hpp"
#include "../helpers/Signal.hpp"

namespace Hyprtoolkit {
    class IElement;
    class CRectangleElement;

    struct SContextMenuItemData {
        std::string                name;
        SP<ISystemIconDescription> icon;
        contextMenuActivatedFn     onActivated;
        bool                       separator = false;
    };

    struct SContextMenuData {
        std::vector<SP<CContextMenuItem>> items;
    };

    struct SContextMenuRow {
        WP<CContextMenuItem>  item;
        SP<CRectangleElement> background;

        bool                  hovered = false;

        // releases only count after a press on the same row
        bool pressed = false;
    };

    struct SContextMenuImpl {
        SContextMenuData data;

        WP<CContextMenu> self;

        SP<IWindow>      popup;

        // what's in the popup, built when it opens
        SP<IElement>                     content;
        std::vector<SP<SContextMenuRow>> rows;

        struct {
            CHyprSignalListener popupClosed;
        } listeners;
    };
}
