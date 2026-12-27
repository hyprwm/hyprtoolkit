#include "Checkbox.hpp"

#include <hyprtoolkit/palette/Palette.hpp>

#include "../../core/InternalBackend.hpp"
#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/AnimationManager.hpp"
#include "../Element.hpp"

#include <algorithm>

using namespace Hyprtoolkit;
using namespace Hyprgraphics;

constexpr float BOX_SIZE  = 14.F;
constexpr float LABEL_GAP = 8.F;

// a checkbox with too much rounding looks like a radio
static int boxRounding(eCheckboxStyle style) {
    if (style == HT_CHECKBOX_STYLE_RADIO)
        return 7;

    return std::min(g_palette->m_vars.smallRounding, 3);
}

static SP<IElement> createForeground(SCheckboxImpl* impl) {
    auto fgColor = [impl] {
        auto c = g_palette->m_colors.accent;
        c.a    = impl->data.toggled ? 1.F : 0.F;
        return c;
    };

    SP<IElement> foreground;
    if (impl->data.style == HT_CHECKBOX_STYLE_RADIO)
        foreground = CRectangleBuilder::begin()
                         ->color(fgColor)
                         ->rounding(4)
                         ->size(CDynamicSize{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {4.F / 7.F, 4.F / 7.F}})
                         ->commence();
    else
        foreground = CCheckmarkElement::create(SCheckmarkData{
            .size  = {CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}},
            .color = fgColor,
        });

    foreground->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    foreground->setPositionFlag(IElement::HT_POSITION_FLAG_CENTER, true);
    return foreground;
}

SP<CCheckboxElement> CCheckboxElement::create(const SCheckboxData& data) {
    auto p          = SP<CCheckboxElement>(new CCheckboxElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    // the constructor adds children, before there was a self
    p->impl->adoptChildren();
    p->updateLabel();
    return p;
}

CCheckboxElement::CCheckboxElement(const SCheckboxData& data) : IElement(), m_impl(makeUnique<SCheckboxImpl>()) {
    m_impl->data          = data;
    impl->sizedByAbsolute = true;

    m_impl->background = CRectangleBuilder::begin()
                             ->color([] { return g_palette->m_colors.base; })
                             ->rounding(boxRounding(data.style))
                             ->borderColor([] { return g_palette->m_colors.alternateBase; })
                             ->borderThickness(1)
                             ->size(CDynamicSize{CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {BOX_SIZE, BOX_SIZE}})
                             ->commence();

    m_impl->background->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->background->setPositionFlag(HT_POSITION_FLAG_CENTER, true);

    m_impl->foreground = createForeground(m_impl.get());

    m_impl->background->addChild(m_impl->foreground);

    addChild(m_impl->background);

    impl->m_externalEvents.mouseEnter.listenStatic([this](const Vector2D& pos) {
        m_impl->background
            ->rebuild() //
            ->color([] { return g_palette->m_colors.base.brighten(0.11F); })
            ->borderColor([] { return g_palette->m_colors.alternateBase.brighten(0.5F); })
            ->commence();
        m_impl->primedForUp = false;
    });

    impl->m_externalEvents.mouseLeave.listenStatic([this]() {
        m_impl->background
            ->rebuild() //
            ->color([] { return g_palette->m_colors.base; })
            ->borderColor([] { return g_palette->m_colors.alternateBase; })
            ->commence();
        m_impl->primedForUp = false;
    });

    impl->m_externalEvents.mouseButton.listenStatic([this](const Input::eMouseButton button, bool down) {
        if (down) {
            m_impl->primedForUp = true;
            return;
        }

        if (!m_impl->primedForUp)
            return;

        if (button == Input::MOUSE_BUTTON_LEFT) {
            // a radio is turned off by selecting another, never by clicking itself
            if (m_impl->data.style == HT_CHECKBOX_STYLE_RADIO && m_impl->data.toggled)
                return;

            m_impl->data.toggled = !m_impl->data.toggled;

            // callbacks can drop the last ref to us
            const auto SELF = m_impl->self.lock();

            if (m_impl->data.onToggled)
                m_impl->data.onToggled(SELF, m_impl->data.toggled);
            if (m_impl->onToggledInternal)
                m_impl->onToggledInternal(SELF, m_impl->data.toggled);

            m_impl->foreground->recheckColor();
        }
    });

    impl->grouped = true;
}

void CCheckboxElement::paint() {
    ;
}

void CCheckboxElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

SP<CCheckboxBuilder> CCheckboxElement::rebuild() {
    auto p       = SP<CCheckboxBuilder>(new CCheckboxBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SCheckboxData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CCheckboxElement::replaceData(const SCheckboxData& data) {
    const bool STYLE_CHANGED = m_impl->data.style != data.style;
    m_impl->data             = data;

    if (STYLE_CHANGED) {
        m_impl->background->removeChild(m_impl->foreground);
        m_impl->background->rebuild()->rounding(boxRounding(data.style))->commence();
        m_impl->foreground = createForeground(m_impl.get());
        m_impl->background->addChild(m_impl->foreground);
    } else
        m_impl->foreground->recheckColor();

    updateLabel();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CCheckboxElement::updateLabel() {
    if (m_impl->data.label.empty()) {
        if (!m_impl->layout)
            return;

        removeChild(m_impl->layout);
        m_impl->layout->removeChild(m_impl->background);
        m_impl->layout.reset();
        m_impl->label.reset();

        addChild(m_impl->background);
        return;
    }

    if (m_impl->label) {
        m_impl->label->rebuild()->text(std::string{m_impl->data.label})->markup(m_impl->data.markup)->commence();
        return;
    }

    // clicks on the label belong to the checkbox
    m_impl->label =
        CTextBuilder::begin()->text(std::string{m_impl->data.label})->markup(m_impl->data.markup)->color([] { return g_palette->m_colors.text; })->interactable(false)->commence();

    m_impl->layout = CRowLayoutBuilder::begin()->gap(LABEL_GAP)->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    m_impl->layout->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->layout->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);

    removeChild(m_impl->background);
    m_impl->layout->addChild(m_impl->background);
    m_impl->layout->addChild(m_impl->label);

    addChild(m_impl->layout);
}

bool CCheckboxElement::state() {
    return m_impl->data.toggled;
}

void CCheckboxElement::setState(bool state) {
    if (m_impl->data.toggled == state)
        return;

    m_impl->data.toggled = state;

    m_impl->foreground->recheckColor();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

Hyprutils::Math::Vector2D CCheckboxElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CCheckboxElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);
}

std::optional<Vector2D> CCheckboxElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    auto min = impl->getPreferredSizeGeneric(m_impl->data.size, parent, false);

    // the label can be ellipsized, the box can't
    if (m_impl->label && m_impl->data.size.calculate(parent, false).x == -1)
        min.x = std::min(min.x, sc<double>(BOX_SIZE + LABEL_GAP + (impl->margin * 2)));

    return min;
}

std::optional<Vector2D> CCheckboxElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, true);
}

bool CCheckboxElement::acceptsMouseInput() {
    return m_impl->data.interactable;
}

ePointerShape CCheckboxElement::pointerShape() {
    return HT_POINTER_POINTER;
}

bool CCheckboxElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
