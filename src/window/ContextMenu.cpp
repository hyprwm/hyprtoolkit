#include "ContextMenu.hpp"

#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/system/Icons.hpp>
#include <hyprtoolkit/window/Window.hpp>

#include "../core/BackendContext.hpp"
#include "../core/InternalBackend.hpp"

#include <algorithm>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

constexpr float             ROW_HEIGHT       = 28.F;
constexpr float             ROW_PAD          = 6.F;
constexpr float             ROW_GAP          = 8.F;
constexpr float             ICON_SIZE        = 16.F;
constexpr float             SEPARATOR_HEIGHT = 9.F;
constexpr float             MENU_PAD         = 4.F;
constexpr double            MIN_WIDTH        = 160;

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

static SP<IElement> makeSeparator() {
    const auto CONTAINER = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, SEPARATOR_HEIGHT}})->commence();
    const auto LINE      = CRectangleBuilder::begin()
                               ->color([] { return g_palette->m_colors.alternateBase; })
                               ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, 1.F}})
                               ->commence();

    LINE->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    LINE->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);
    CONTAINER->addChild(LINE);

    return CONTAINER;
}

static bool hasIcon(const SP<CContextMenuItem>& item) {
    return item->m_data->icon && item->m_data->icon->exists();
}

static SP<IElement> makeIcon(const SP<CContextMenuItem>& item) {
    const auto SIZE = CDynamicSize{CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {ICON_SIZE, ICON_SIZE}};

    // keeps the names in line with the ones that have an icon
    if (!hasIcon(item))
        return CNullBuilder::begin()->size(CDynamicSize{SIZE})->commence();

    return CImageBuilder::begin()->icon(item->m_data->icon)->size(CDynamicSize{SIZE})->commence();
}

void CContextMenu::buildContent() {
    m_impl->rows.clear();

    const bool HAS_ICONS = std::ranges::any_of(m_impl->data.items, hasIcon);

    const auto BACKGROUND = CRectangleBuilder::begin()
                                ->color([] { return g_palette->m_colors.background; })
                                ->borderColor([] { return g_palette->m_colors.alternateBase; })
                                ->borderThickness(1)
                                ->rounding(g_palette->m_vars.bigRounding)
                                ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                                ->commence();

    const auto LAYOUT = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();
    LAYOUT->setMargin(MENU_PAD);
    BACKGROUND->addChild(LAYOUT);

    for (const auto& item : m_impl->data.items) {
        if (item->m_data->separator) {
            LAYOUT->addChild(makeSeparator());
            continue;
        }

        auto row  = makeShared<SContextMenuRow>();
        row->item = item;

        row->background = CRectangleBuilder::begin()
                              ->color([row = WP<SContextMenuRow>{row}] {
                                  const auto BASE = g_palette->m_colors.base;
                                  return row && row->hovered ? BASE.brighten(0.05F) : CHyprColor{BASE.asRGB(), 0.F};
                              })
                              ->rounding(g_palette->m_vars.smallRounding)
                              ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, ROW_HEIGHT}})
                              ->commence();

        const auto CONTENT = CRowLayoutBuilder::begin()->gap(ROW_GAP)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
        CONTENT->setMargin(ROW_PAD);

        if (HAS_ICONS)
            CONTENT->addChild(makeIcon(item));

        CONTENT->addChild(CTextBuilder::begin()->text(std::string{item->m_data->name})->markup(false)->color([] { return g_palette->m_colors.text; })->commence());

        row->background->addChild(CONTENT);
        row->background->setReceivesMouse(true);

        // the popup can outlive the rows by a bit, while it's closing
        row->background->setMouseEnter([row = WP<SContextMenuRow>{row}](const Vector2D&) {
            if (!row)
                return;

            row->hovered = true;
            row->background->refreshColors();
        });

        row->background->setMouseLeave([row = WP<SContextMenuRow>{row}] {
            if (!row)
                return;

            row->hovered = false;
            row->pressed = false;
            row->background->refreshColors();
        });

        row->background->setMouseButton([this, row = WP<SContextMenuRow>{row}](Input::eMouseButton button, bool down) {
            if (!row || button != Input::MOUSE_BUTTON_LEFT)
                return;

            if (down) {
                row->pressed = true;
                return;
            }

            if (!row->pressed || !row->item)
                return;

            row->pressed = false;
            activate(row->item.lock());
        });

        LAYOUT->addChild(row->background);
        m_impl->rows.emplace_back(std::move(row));
    }

    m_impl->content = BACKGROUND;
}

void CContextMenu::open(const SP<IWindow>& parent, const Vector2D& pos) {
    close();

    if (!parent || m_impl->data.items.empty())
        return;

    buildContent();

    auto size = m_impl->content->measure();
    size.x    = std::max(size.x, MIN_WIDTH);

    m_impl->popup = CWindowBuilder::begin()->type(HT_WINDOW_POPUP)->parent(parent)->pos(pos)->preferredSize(size)->commence();

    if (!m_impl->popup) {
        m_impl->content.reset();
        m_impl->rows.clear();
        return;
    }

    m_impl->listeners.popupClosed = m_impl->popup->m_events.popupClosed.listen([this] {
        m_impl->popup.reset();
        m_impl->content.reset();
        m_impl->rows.clear();
        m_impl->listeners.popupClosed.reset();

        m_events.closed.emit();
    });

    m_impl->popup->m_rootElement->addChild(m_impl->content);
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

        if (item->m_data->onActivated)
            item->m_data->onActivated(item);
    });
}
