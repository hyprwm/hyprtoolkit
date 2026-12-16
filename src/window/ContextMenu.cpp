#include "ContextMenu.hpp"

#include "OptionList.hpp"
#include "ToolkitWindow.hpp"
#include "Window.hpp"

#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/element/Element.hpp>
#include <hyprtoolkit/window/Window.hpp>

#include "../core/BackendContext.hpp"
#include "../core/InternalBackend.hpp"

#include <algorithm>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

constexpr float             MIN_WIDTH     = 160.F;
constexpr auto              SUBMENU_DELAY = std::chrono::milliseconds(200);

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::begin() {
    auto p    = SP<CContextMenuItemBuilder>(new CContextMenuItemBuilder());
    p->m_data = makeUnique<SContextMenuItemData>();
    p->m_self = p;
    return p;
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::name(std::string&& x) {
    m_data->name = std::move(x);
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::icon(const SP<ISystemIconDescription>& x) {
    m_data->icon = x;
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::checkable(bool x) {
    m_data->checked = x;
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::submenu(std::vector<SP<CContextMenuItem>>&& x) {
    // commence() of an item without a name gives a null
    std::erase_if(x, [](const auto& item) { return !item; });
    m_data->submenu = std::move(x);
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::options(std::vector<std::string>&& x, size_t selected) {
    m_data->options  = std::move(x);
    m_data->selected = selected;
    m_data->multiSelected.reset();
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::multiOptions(std::vector<std::string>&& x, std::vector<size_t>&& selected) {
    m_data->options       = std::move(x);
    m_data->multiSelected = std::move(selected);
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::onActivated(contextMenuActivatedFn&& x) {
    m_data->onActivated = std::move(x);
    return m_self.lock();
}

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::onSelected(contextMenuSelectedFn&& x) {
    m_data->onSelected = std::move(x);
    return m_self.lock();
}

SP<CContextMenuItem> CContextMenuItemBuilder::commence() {
    if (m_data->name.empty()) {
        g_logger->log(HT_LOG_ERROR, "CContextMenuItemBuilder: an item needs a name");
        return nullptr;
    }

    const auto ITEM = CContextMenuItem::create(*m_data);

    if (m_data->options.empty())
        return ITEM;

    const bool MULTI = m_data->multiSelected.has_value();

    ITEM->m_data->selected = std::min(m_data->selected, m_data->options.size() - 1);
    ITEM->m_data->submenu.clear();

    for (size_t i = 0; i < m_data->options.size(); ++i) {
        ITEM->m_data->submenu.emplace_back(CContextMenuItem::create(SContextMenuItemData{
            .name = m_data->options.at(i),
            .onActivated =
                [parent = WP<CContextMenuItem>{ITEM}, i](SP<CContextMenuItem>) {
                    if (parent)
                        parent->select(i);
                },
            .checked       = MULTI ? std::ranges::contains(*m_data->multiSelected, i) : i == ITEM->m_data->selected,
            .checkStyle    = MULTI ? HT_CHECKBOX_STYLE_CHECKMARK : HT_CHECKBOX_STYLE_RADIO,
            .keepsMenuOpen = MULTI,
        }));
    }

    return ITEM;
}

CContextMenuItem::CContextMenuItem(const SContextMenuItemData& data) : m_data(makeUnique<SContextMenuItemData>(data)) {
    ;
}

CContextMenuItem::~CContextMenuItem() = default;

SP<CContextMenuItem> CContextMenuItem::create(const SContextMenuItemData& data) {
    auto p    = SP<CContextMenuItem>(new CContextMenuItem(data));
    p->m_self = p;
    return p;
}

SP<CContextMenuItem> CContextMenuItem::separator() {
    return create(SContextMenuItemData{.separator = true});
}

bool CContextMenuItem::checked() const {
    return m_data->checked.value_or(false);
}

size_t CContextMenuItem::selected() const {
    return m_data->selected;
}

std::vector<size_t> CContextMenuItem::selectedOptions() const {
    std::vector<size_t> picked;

    for (size_t i = 0; i < m_data->submenu.size(); ++i) {
        if (m_data->submenu.at(i)->checked())
            picked.emplace_back(i);
    }

    return picked;
}

void CContextMenuItem::select(size_t index) {
    // activating the option flipped its check. With only one to pick, it stays checked and the rest don't
    if (!m_data->multiSelected) {
        m_data->selected = index;

        for (size_t i = 0; i < m_data->submenu.size(); ++i) {
            m_data->submenu.at(i)->m_data->checked = i == index;
        }
    }

    if (m_data->onSelected)
        m_data->onSelected(m_self.lock(), index);
}

SP<CContextMenuBuilder> CContextMenuBuilder::begin() {
    auto p    = SP<CContextMenuBuilder>(new CContextMenuBuilder());
    p->m_data = makeUnique<SContextMenuData>();
    p->m_self = p;
    return p;
}

SP<CContextMenuBuilder> CContextMenuBuilder::items(std::vector<SP<CContextMenuItem>>&& x) {
    // commence() of an item without a name gives a null
    std::erase_if(x, [](const auto& item) { return !item; });
    m_data->items = std::move(x);
    return m_self.lock();
}

SP<CContextMenu> CContextMenuBuilder::commence() {
    if (m_menu) {
        m_menu->replaceData(*m_data);
        return m_menu.lock();
    }

    return CContextMenu::create(*m_data);
}

CContextMenu::CContextMenu(const SContextMenuData& data) : m_impl(makeUnique<SContextMenuImpl>()) {
    m_impl->data = data;
}

CContextMenu::~CContextMenu() {
    // don't tell anyone, they're the ones dropping us
    m_impl->listeners.popupClosed.reset();

    if (m_impl->popup)
        m_impl->popup->close();
}

SP<CContextMenu> CContextMenu::create(const SContextMenuData& data) {
    auto p          = SP<CContextMenu>(new CContextMenu(data));
    p->m_impl->self = p;
    return p;
}

SP<CContextMenuBuilder> CContextMenu::rebuild() {
    auto p    = SP<CContextMenuBuilder>(new CContextMenuBuilder());
    p->m_self = p;
    p->m_data = makeUnique<SContextMenuData>(m_impl->data);
    p->m_menu = m_impl->self;
    return p;
}

void CContextMenu::replaceData(const SContextMenuData& data) {
    close();
    m_impl->data = data;
}

void CContextMenu::buildContent() {
    std::vector<SOption> options;
    options.reserve(m_impl->data.items.size());

    for (const auto& item : m_impl->data.items) {
        options.emplace_back(SOption{
            .name       = item->m_data->name,
            .icon       = item->m_data->icon,
            .separator  = item->m_data->separator,
            .checked    = item->m_data->checked,
            .checkStyle = item->m_data->checkStyle,
            .submenu    = !item->m_data->submenu.empty(),
        });
    }

    m_impl->list = makeUnique<COptionList>(SOptionListData{
        .options  = std::move(options),
        .minWidth = MIN_WIDTH,
        .onActivated =
            [this](size_t index) {
                const auto& ITEM = m_impl->data.items.at(index);

                if (ITEM->m_data->submenu.empty())
                    activate(ITEM);
                else
                    openSubmenu(index);
            },
        .onHovered = [this](size_t index) { hover(index); },
    });
}

void CContextMenu::open(const SP<IWindow>& parent, const Vector2D& pos) {
    openPopup(parent, SWindowCreationData{.pos = pos});
}

void CContextMenu::openPopup(const SP<IWindow>& parent, SWindowCreationData data) {
    close();

    if (!parent || m_impl->data.items.empty())
        return;

    buildContent();

    data.type          = HT_WINDOW_POPUP;
    data.parent        = parent;
    data.preferredSize = m_impl->list->size();

    m_impl->popup = reinterpretPointerCast<IToolkitWindow>(parent)->openPopup(data);

    if (!m_impl->popup) {
        m_impl->list.reset();
        return;
    }

    m_impl->listeners.popupClosed = m_impl->popup->m_events.popupClosed.listen([this] {
        // a submenu's popup is on ours, so it's closed by now
        cancelPendingSubmenu();
        m_impl->submenu.reset();
        m_impl->submenuIndex.reset();
        m_impl->listeners.submenuClosed.reset();

        m_impl->popup.reset();
        m_impl->list.reset();
        m_impl->listeners.popupClosed.reset();

        m_events.closed.emit();
    });

    m_impl->popup->m_rootElement->addChild(m_impl->list->element());
    m_impl->popup->open();
}

void CContextMenu::close() {
    if (!m_impl->popup)
        return;

    // closing drops our ref
    const auto POPUP = m_impl->popup;
    POPUP->close();
}

bool CContextMenu::isOpen() const {
    return !!m_impl->popup;
}

void CContextMenu::activate(const SP<CContextMenuItem>& item) {
    // not from the popup's own input, closing it destroys what's handling it
    g_backend->addIdle([self = m_impl->self, root = WP<CContextMenu>{root()}, item, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}] {
        // whoever dropped the menu is likely gone too
        if (!lifetime || !root)
            return;

        // with its submenus
        if (!item->m_data->keepsMenuOpen)
            root->close();

        if (item->m_data->checked.has_value()) {
            item->m_data->checked = !*item->m_data->checked;

            if (self)
                self->showChecked(item);
        }

        if (item->m_data->onActivated)
            item->m_data->onActivated(item);
    });
}

void CContextMenu::showChecked(const SP<CContextMenuItem>& item) {
    // only matters while it's open
    if (!m_impl->list)
        return;

    const auto IT = std::ranges::find(m_impl->data.items, item);
    if (IT == m_impl->data.items.end())
        return;

    m_impl->list->setChecked(std::distance(m_impl->data.items.begin(), IT), item->checked());
}

void CContextMenu::hover(size_t index) {
    // the pointer made it into us, so we stay
    if (const auto PARENT = m_impl->parent.lock())
        PARENT->cancelPendingSubmenu();

    cancelPendingSubmenu();

    const bool HAS_SUBMENU = !m_impl->data.items.at(index)->m_data->submenu.empty();

    // nothing would change
    if (m_impl->submenuIndex == index || (!HAS_SUBMENU && !m_impl->submenuIndex))
        return;

    m_impl->submenuTimer = g_backend->addTimer(SUBMENU_DELAY, [self = m_impl->self, index, HAS_SUBMENU] {
        if (!self)
            return;

        self->m_impl->submenuTimer.reset();

        if (HAS_SUBMENU)
            self->openSubmenu(index);
        else
            self->closeSubmenu();
    });
}

void CContextMenu::openSubmenu(size_t index) {
    cancelPendingSubmenu();

    if (m_impl->submenuIndex == index || !m_impl->list)
        return;

    const auto BOX = m_impl->list->optionBox(index);
    if (!BOX)
        return;

    closeSubmenu();

    m_impl->submenu                 = CContextMenu::create(SContextMenuData{.items = m_impl->data.items.at(index)->m_data->submenu});
    m_impl->submenu->m_impl->parent = m_impl->self;

    m_impl->listeners.submenuClosed = m_impl->submenu->m_events.closed.listen([this] {
        m_impl->submenuIndex.reset();

        if (m_impl->list)
            m_impl->list->highlight(std::nullopt);
    });

    m_impl->submenu->openPopup(m_impl->popup, SWindowCreationData{.anchorBox = BOX, .placement = POPUP_PLACEMENT_SIDE});

    if (!m_impl->submenu->isOpen())
        return;

    m_impl->submenuIndex = index;
    m_impl->list->highlight(index);
}

void CContextMenu::closeSubmenu() {
    // its closed event cleans up after it
    if (m_impl->submenu)
        m_impl->submenu->close();
}

void CContextMenu::cancelPendingSubmenu() {
    if (!m_impl->submenuTimer)
        return;

    m_impl->submenuTimer->cancel();
    m_impl->submenuTimer.reset();
}

SP<CContextMenu> CContextMenu::root() {
    auto menu = m_impl->self.lock();

    while (const auto PARENT = menu->m_impl->parent.lock()) {
        menu = PARENT;
    }

    return menu;
}
