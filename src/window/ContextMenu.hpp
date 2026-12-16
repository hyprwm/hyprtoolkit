#pragma once

#include <hyprtoolkit/core/Timer.hpp>
#include <hyprtoolkit/element/Checkbox.hpp>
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
        std::optional<bool>               checked;
        eCheckboxStyle                    checkStyle = HT_CHECKBOX_STYLE_CHECKMARK;

        std::vector<SP<CContextMenuItem>> submenu;

        // made into a submenu of checkable items on commence()
        std::vector<std::string> options;
        size_t                   selected = 0;
        contextMenuSelectedFn    onSelected;

        // set: any number can be picked, these at first
        std::optional<std::vector<size_t>> multiSelected;

        // activating doesn't close the menu
        bool keepsMenuOpen = false;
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

        // submenus are menus too, opened on our popup
        WP<CContextMenu>      parent;
        SP<CContextMenu>      submenu;
        std::optional<size_t> submenuIndex; // while it's open

        // hovering opens or closes a submenu after a bit, so it survives the pointer cutting a corner on the way to it
        ASP<CTimer> submenuTimer;

        struct {
            CHyprSignalListener popupClosed;
            CHyprSignalListener submenuClosed;
        } listeners;
    };
}
