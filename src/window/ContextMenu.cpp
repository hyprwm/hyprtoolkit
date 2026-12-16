#include "ContextMenu.hpp"

#include "OptionList.hpp"

#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/element/Element.hpp>
#include <hyprtoolkit/window/Window.hpp>

#include "../core/BackendContext.hpp"
#include "../core/InternalBackend.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

constexpr float             MIN_WIDTH = 160.F;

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

SP<CContextMenuItemBuilder> CContextMenuItemBuilder::onActivated(contextMenuActivatedFn&& x) {
    m_data->onActivated = std::move(x);
    return m_self.lock();
}

SP<CContextMenuItem> CContextMenuItemBuilder::commence() {
    if (m_data->name.empty()) {
        g_logger->log(HT_LOG_ERROR, "CContextMenuItemBuilder: an item needs a name");
        return nullptr;
    }

    return CContextMenuItem::create(*m_data);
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
        options.emplace_back(SOption{.name = item->m_data->name, .icon = item->m_data->icon, .separator = item->m_data->separator, .checked = item->m_data->checked});
    }

    m_impl->list = makeUnique<COptionList>(SOptionListData{
        .options     = std::move(options),
        .minWidth    = MIN_WIDTH,
        .onActivated = [this, items = m_impl->data.items](size_t index) { activate(items.at(index)); },
    });
}

void CContextMenu::open(const SP<IWindow>& parent, const Vector2D& pos) {
    close();

    if (!parent || m_impl->data.items.empty())
        return;

    buildContent();

    m_impl->popup = CWindowBuilder::begin()->type(HT_WINDOW_POPUP)->parent(parent)->pos(pos)->preferredSize(m_impl->list->size())->commence();

    if (!m_impl->popup) {
        m_impl->list.reset();
        return;
    }

    m_impl->listeners.popupClosed = m_impl->popup->m_events.popupClosed.listen([this] {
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
    g_backend->addIdle([self = m_impl->self, item, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}] {
        // whoever dropped the menu is likely gone too
        if (!lifetime || !self)
            return;

        self->close();

        if (item->m_data->checked.has_value())
            item->m_data->checked = !*item->m_data->checked;

        if (item->m_data->onActivated)
            item->m_data->onActivated(item);
    });
}
