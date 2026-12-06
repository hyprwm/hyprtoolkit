#include "Combobox.hpp"

#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>

#include "../../core/InternalBackend.hpp"
#include "../../core/BackendContext.hpp"
#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/AnimationManager.hpp"
#include "../../window/Window.hpp"
#include "../../window/OptionList.hpp"
#include "../Element.hpp"

#include "../../Macros.hpp"

using namespace Hyprtoolkit;
using namespace Hyprgraphics;

SP<CComboboxElement> CComboboxElement::create(const SComboboxData& data) {
    auto p          = SP<CComboboxElement>(new CComboboxElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    p->init();
    return p;
}

constexpr float INNER_MARG  = 4.F;
constexpr float HANDLE_SIZE = 12.F;

CComboboxElement::CComboboxElement(const SComboboxData& data) : IElement(), m_impl(makeUnique<SComboboxImpl>()) {
    m_impl->data = data;
}

void CComboboxElement::init() {
    if (m_impl->data.items.empty())
        m_impl->data.currentItem = 0;
    else
        m_impl->data.currentItem = std::min(m_impl->data.currentItem, m_impl->data.items.size() - 1);

    m_impl->layout = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(INNER_MARG)->commence();

    m_impl->layout->setMargin(INNER_MARG);

    m_impl->label = CTextBuilder::begin()
                        ->text(m_impl->data.items.empty() ? "" : std::string{m_impl->data.items.at(m_impl->data.currentItem)})
                        ->markup(m_impl->data.markup)
                        ->color([] { return g_palette->m_colors.text; })
                        ->callback([this] {
                            if (impl->window)
                                impl->window->scheduleReposition(impl->self);
                        })
                        ->commence();

    m_impl->label->setGrow(true);

    m_impl->background = CRectangleBuilder::begin()
                             ->color([] { return g_palette->m_colors.base; })
                             ->rounding(g_palette->m_vars.smallRounding)
                             ->borderColor([] { return g_palette->m_colors.alternateBase; })
                             ->borderThickness(1)
                             ->size(CDynamicSize{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                             ->commence();

    m_impl->background->impl->clipChildren = true;

    m_impl->handle = CDropdownHandleElement::create(SDropdownHandleData{
        .size  = {CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {HANDLE_SIZE, HANDLE_SIZE}},
        .color = [] { return g_palette->m_colors.text; },
    });

    m_impl->layout->addChild(m_impl->label);
    m_impl->layout->addChild(m_impl->handle);

    addChild(m_impl->background);
    addChild(m_impl->layout);

    impl->m_externalEvents.mouseEnter.listenStatic([this](const Vector2D& pos) {
        m_impl->primedForUp = false;
        m_impl->background
            ->rebuild() //
            ->borderColor([] { return g_palette->m_colors.alternateBase.brighten(0.5F); })
            ->commence();
    });
    impl->m_externalEvents.mouseLeave.listenStatic([this]() {
        m_impl->primedForUp = false;
        m_impl->background
            ->rebuild() //
            ->borderColor([] { return g_palette->m_colors.alternateBase; })
            ->commence();
    });

    m_impl->listeners.clicked = impl->m_externalEvents.mouseButton.listen([this](Input::eMouseButton button, bool down) {
        if (button != Input::MOUSE_BUTTON_LEFT)
            return;

        if (down) {
            m_impl->primedForUp = true;
            return;
        }

        if (!m_impl->primedForUp)
            return;

        openDropdown();
    });
}

void CComboboxElement::openDropdown() {
    if (m_impl->dropdown.popup || m_impl->data.items.empty() || !impl->window)
        return;

    std::vector<SOption> options;
    options.reserve(m_impl->data.items.size());

    for (const auto& item : m_impl->data.items) {
        options.emplace_back(SOption{.name = item});
    }

    m_impl->dropdown.list = makeUnique<COptionList>(SOptionListData{
        .options  = std::move(options),
        .markup   = m_impl->data.markup,
        .minWidth = sc<float>(impl->position.w),
        .onActivated =
            [this, self = m_impl->self, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}](size_t i) {
                // not from the popup's own input, closing it destroys what's handling it
                g_backend->addIdle([this, self, lifetime, i] {
                    if (!self || !lifetime)
                        return;

                    closeDropdown();
                    setSelection(i);

                    if (m_impl->data.onChanged)
                        m_impl->data.onChanged(m_impl->self.lock(), i);
                });
            },
    });

    m_impl->dropdown.popup = impl->window->openPopup(SWindowCreationData{
        .preferredSize = m_impl->dropdown.list->size(),
        .anchorBox     = impl->position,
    });

    if (!m_impl->dropdown.popup) {
        m_impl->dropdown = {};
        return;
    }

    m_impl->listeners.popupClosed = m_impl->dropdown.popup->m_events.popupClosed.listen([this, self = m_impl->self] {
        if (!self)
            return;

        m_impl->dropdown = {};
    });

    m_impl->dropdown.popup->m_rootElement->addChild(m_impl->dropdown.list->element());
    m_impl->dropdown.popup->open();

    impl->grouped = true;
}

void CComboboxElement::closeDropdown() {
    if (!m_impl->dropdown.popup)
        return;

    m_impl->dropdown.popup->close();
}

void CComboboxElement::setSelection(size_t idx) {
    setCurrent(idx);
}

size_t CComboboxElement::current() {
    return m_impl->data.currentItem;
}

void CComboboxElement::setCurrent(size_t current) {
    if (m_impl->data.items.empty()) {
        m_impl->data.currentItem = 0;
        updateLabel("");
        return;
    }

    m_impl->data.currentItem = std::min(current, m_impl->data.items.size() - 1);
    updateLabel(m_impl->data.items.at(m_impl->data.currentItem));
}

void CComboboxElement::updateLabel(const std::string& str) {
    m_impl->label->rebuild()->text(std::string{str})->markup(m_impl->data.markup)->commence();
}

void CComboboxElement::replaceData(const SComboboxData& data) {
    const bool ITEMS_CHANGED = m_impl->data.items != data.items;
    if (ITEMS_CHANGED && m_impl->dropdown.popup) {
        closeDropdown();
        m_impl->dropdown = {};
    }

    m_impl->data = data;

    setCurrent(data.currentItem);

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CComboboxElement::paint() {
    ;
}

SP<CComboboxBuilder> CComboboxElement::rebuild() {
    auto p       = SP<CComboboxBuilder>(new CComboboxBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SComboboxData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CComboboxElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

Hyprutils::Math::Vector2D CComboboxElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CComboboxElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);
}

std::optional<Vector2D> CComboboxElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, false);
}

std::optional<Vector2D> CComboboxElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, true);
}

bool CComboboxElement::acceptsMouseInput() {
    return true;
}

ePointerShape CComboboxElement::pointerShape() {
    return HT_POINTER_ARROW;
}

bool CComboboxElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
