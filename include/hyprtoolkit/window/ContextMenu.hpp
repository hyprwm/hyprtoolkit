#pragma once

#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/UniquePtr.hpp>
#include <hyprutils/signal/Signal.hpp>

#include <functional>
#include <string>
#include <vector>

#include "../core/CoreMacros.hpp"

namespace Hyprtoolkit {

    class IWindow;
    class ISystemIconDescription;
    class CContextMenu;
    class CContextMenuItem;
    struct SContextMenuItemData;
    struct SContextMenuData;
    struct SContextMenuImpl;
    struct SWindowCreationData;

    using contextMenuActivatedFn = std::function<void(Hyprutils::Memory::CSharedPointer<CContextMenuItem>)>;
    using contextMenuSelectedFn  = std::function<void(Hyprutils::Memory::CSharedPointer<CContextMenuItem>, size_t)>;

    class CContextMenuItemBuilder {
      public:
        ~CContextMenuItemBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> begin();

        // required
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> name(std::string&&);
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> icon(const Hyprutils::Memory::CSharedPointer<ISystemIconDescription>&);

        // a check on the left, flipped on activation, before onActivated
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> checkable(bool checked);

        // opens these to the side, on hover or a click, instead of activating
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> submenu(std::vector<Hyprutils::Memory::CSharedPointer<CContextMenuItem>>&&);

        // a submenu to pick one of these from, with a check at the picked one. Replaces submenu()
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> options(std::vector<std::string>&&, size_t selected);

        // like options(), but any number can be picked, each with a checkbox. Toggling one keeps the menu open
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> multiOptions(std::vector<std::string>&&, std::vector<size_t>&& selected);

        // once the menu is closed
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> onActivated(contextMenuActivatedFn&&);

        // once the menu is closed, with the index of the picked option. For multiOptions(), right away, with the toggled one
        Hyprutils::Memory::CSharedPointer<CContextMenuItemBuilder> onSelected(contextMenuSelectedFn&&);

        // null without a name
        Hyprutils::Memory::CSharedPointer<CContextMenuItem> commence();

      private:
        Hyprutils::Memory::CWeakPointer<CContextMenuItemBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SContextMenuItemData>  m_data;

        CContextMenuItemBuilder() = default;
    };

    class CContextMenuItem {
      public:
        ~CContextMenuItem();

        // a line between groups of items
        static Hyprutils::Memory::CSharedPointer<CContextMenuItem> separator();

        // false if not checkable
        bool checked() const;

        // the picked option of options(), 0 without them
        size_t selected() const;

        // all of the picked options
        std::vector<size_t> selectedOptions() const;

        HT_HIDDEN : CContextMenuItem(const SContextMenuItemData& data);
        static Hyprutils::Memory::CSharedPointer<CContextMenuItem> create(const SContextMenuItemData& data);

        void                                                       select(size_t index);

        Hyprutils::Memory::CWeakPointer<CContextMenuItem>          m_self;
        Hyprutils::Memory::CUniquePointer<SContextMenuItemData>    m_data;
    };

    class CContextMenuBuilder {
      public:
        ~CContextMenuBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CContextMenuBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CContextMenuBuilder>        items(std::vector<Hyprutils::Memory::CSharedPointer<CContextMenuItem>>&&);

        Hyprutils::Memory::CSharedPointer<CContextMenu>               commence();

      private:
        Hyprutils::Memory::CWeakPointer<CContextMenuBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SContextMenuData>  m_data;
        Hyprutils::Memory::CWeakPointer<CContextMenu>        m_menu;

        CContextMenuBuilder() = default;

        friend class CContextMenu;
    };

    // a popup with a list of things to do, e.g. on a right click
    class CContextMenu {
      public:
        ~CContextMenu();

        // closes it if it's open
        Hyprutils::Memory::CSharedPointer<CContextMenuBuilder> rebuild();

        // at pos in parent, logical. Call it from an input handler, the popup grabs input with its serial.
        // Replaces one that's open. Does nothing on embedded surfaces
        void open(const Hyprutils::Memory::CSharedPointer<IWindow>& parent, const Hyprutils::Math::Vector2D& pos);
        void close();
        bool isOpen() const;

        struct {
            // by anything: an item, a click outside, close()
            Hyprutils::Signal::CSignalT<> closed;
        } m_events;

        HT_HIDDEN : CContextMenu(const SContextMenuData& data);
        static Hyprutils::Memory::CSharedPointer<CContextMenu> create(const SContextMenuData& data);

        void                                                   replaceData(const SContextMenuData& data);
        void                                                   buildContent();
        void                                                   openPopup(const Hyprutils::Memory::CSharedPointer<IWindow>& parent, SWindowCreationData data);
        void                                                   activate(const Hyprutils::Memory::CSharedPointer<CContextMenuItem>& item);
        void                                                   showChecked(const Hyprutils::Memory::CSharedPointer<CContextMenuItem>& item);
        void                                                   hover(size_t index);
        void                                                   openSubmenu(size_t index);
        void                                                   closeSubmenu();
        void                                                   cancelPendingSubmenu();
        Hyprutils::Memory::CSharedPointer<CContextMenu>        root();

        Hyprutils::Memory::CUniquePointer<SContextMenuImpl>    m_impl;
    };
};
