#pragma once

#include <hyprtoolkit/window/ContextMenu.hpp>

#include "../helpers/Memory.hpp"
#include "../helpers/Signal.hpp"

#include <optional>

namespace Hyprtoolkit {
    class COptionList;

    struct SContextMenuItemData {
        std::string                name;
        SP<ISystemIconDescription> icon;
        contextMenuActivatedFn     onActivated;
        bool                       separator = false;

        // set: checkable
        std::optional<bool> checked;
    };

    struct SContextMenuData {
        std::vector<SP<CContextMenuItem>> items;
    };

    struct SContextMenuImpl {
        SContextMenuData data;

        WP<CContextMenu> self;

        SP<IWindow>      popup;

        // what's in the popup, built when it opens
        UP<COptionList> list;

        struct {
            CHyprSignalListener popupClosed;
        } listeners;
    };
}
