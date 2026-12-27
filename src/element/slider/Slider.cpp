#include "Slider.hpp"

#include <hyprtoolkit/palette/Palette.hpp>
#include <cmath>

#include "../../core/InternalBackend.hpp"
#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/AnimationManager.hpp"
#include "../Element.hpp"

using namespace Hyprtoolkit;
using namespace Hyprgraphics;

SP<CSliderElement> CSliderElement::create(const SSliderData& data) {
    auto p          = SP<CSliderElement>(new CSliderElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    // the constructor adds children, before there was a self
    p->impl->adoptChildren();
    return p;
}

CSliderElement::CSliderElement(const SSliderData& data) : IElement(), m_impl(makeUnique<SSliderImpl>()) {
    m_impl->data          = data;
    impl->sizedByAbsolute = true;
    m_impl->normalizeValue();

    m_impl->layout = CRowLayoutBuilder::begin()->gap(3)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();

    m_impl->layout->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->layout->setPositionFlag(HT_POSITION_FLAG_CENTER, true);

    m_impl->textContainer = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_PERCENT, {m_impl->maxLabelSize(), 1.F}})->commence();

    m_impl->valueText = CTextBuilder::begin() //
                            ->text(m_impl->valueAsText())
                            ->color([] { return g_palette->m_colors.text; })
                            ->callback([this] {
                                if (impl->window)
                                    impl->window->scheduleReposition(impl->self);
                            })
                            ->commence();

    m_impl->valueText->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->valueText->setPositionFlag(HT_POSITION_FLAG_CENTER, true);
    m_impl->textContainer->addChild(m_impl->valueText);

    m_impl->background = CRectangleBuilder::begin()
                             ->color([] { return g_palette->m_colors.base; })
                             ->rounding(g_palette->m_vars.smallRounding)
                             ->borderColor([] { return g_palette->m_colors.alternateBase; })
                             ->borderThickness(1)
                             ->size(CDynamicSize{CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                             ->commence();

    m_impl->background->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->background->setPositionFlag(HT_POSITION_FLAG_CENTER, true);
    m_impl->background->setGrow(true);

    m_impl->foreground = CRectangleBuilder::begin()
                             ->color([] { return g_palette->m_colors.accent; })
                             ->rounding(g_palette->m_vars.smallRounding)
                             ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {m_impl->percentage(), 1.F}})
                             ->commence();

    m_impl->background->addChild(m_impl->foreground);

    m_impl->layout->addChild(m_impl->background);
    if (m_impl->data.showLabel)
        m_impl->layout->addChild(m_impl->textContainer);

    addChild(m_impl->layout);

    impl->m_externalEvents.mouseEnter.listenStatic([this](const Vector2D& pos) {
        m_impl->dragging     = false;
        m_impl->lastPosLocal = pos;

        m_impl->background->rebuild()->borderColor([] { return g_palette->m_colors.alternateBase.brighten(0.5F); })->commence();
    });
    impl->m_externalEvents.mouseMove.listenStatic([this](const Vector2D& pos) {
        m_impl->lastPosLocal = pos;
        if (m_impl->dragging)
            m_impl->updateValue();
    });
    impl->m_externalEvents.mouseLeave.listenStatic([this]() {
        m_impl->background->rebuild()->borderColor([] { return g_palette->m_colors.alternateBase; })->commence();
        m_impl->endDrag();
    });

    impl->m_externalEvents.mouseButton.listenStatic([this](const Input::eMouseButton button, bool down) {
        if (button != Input::MOUSE_BUTTON_LEFT)
            return;

        if (!down) {
            m_impl->endDrag();
            return;
        }

        m_impl->dragging = true;
        m_impl->updateValue();
    });

    impl->grouped = true;
}

void SSliderImpl::setPercentage(float percentage) {
    percentage   = std::clamp(percentage, 0.F, 1.F);
    data.current = data.max <= data.min ? data.min : data.min + (data.max - data.min) * percentage;
    refreshValue();
}

void SSliderImpl::refreshValue() {
    foreground->rebuild()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {percentage(), 1.F}})->commence();

    textContainer->rebuild()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_PERCENT, {maxLabelSize(), 1.F}})->commence();

    valueText->rebuild()->text(valueAsText())->commence();
}

void SSliderImpl::normalizeValue() {
    if (data.max <= data.min) {
        data.current = data.min;
        return;
    }

    data.current = std::clamp(data.current, data.min, data.max);
}

float SSliderImpl::percentage() const {
    if (data.max <= data.min)
        return 0.F;

    return std::clamp((data.current - data.min) / (data.max - data.min), 0.F, 1.F);
}

void SSliderImpl::updateValue() {
    if (background->impl->position.w <= 0.F)
        return;

    const float POINTER_X  = self->impl->position.x + lastPosLocal.x;
    const float PERCENTAGE = std::clamp(sc<float>((POINTER_X - background->impl->position.x) / background->impl->position.w), 0.F, 1.F);

    setPercentage(PERCENTAGE);

    if (data.onChanged)
        data.onChanged(self.lock(), data.current);
}

void SSliderImpl::endDrag() {
    if (!dragging)
        return;

    dragging = false;

    if (!data.onReleased)
        return;

    // a copy, the callback can rebuild us
    const auto ONRELEASED = data.onReleased;
    ONRELEASED(self.lock(), data.current);
}

void CSliderElement::paint() {
    ;
}

bool CSliderElement::sliding() {
    return m_impl->dragging;
}

float CSliderElement::value() {
    return m_impl->data.current;
}

void CSliderElement::setValue(float value) {
    if (value == m_impl->data.current)
        return;

    m_impl->data.current = value;
    m_impl->normalizeValue();
    m_impl->refreshValue();
}

void CSliderElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

SP<CSliderBuilder> CSliderElement::rebuild() {
    auto p       = SP<CSliderBuilder>(new CSliderBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SSliderData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CSliderElement::replaceData(const SSliderData& data) {
    const float PREVIOUS_VALUE = m_impl->data.current;

    m_impl->data = data;
    m_impl->normalizeValue();
    m_impl->refreshValue();

    if (m_impl->data.current != PREVIOUS_VALUE) {
        if (data.onChanged)
            data.onChanged(m_impl->self.lock(), m_impl->data.current);
    }

    if (m_impl->data.showLabel)
        m_impl->layout->addChild(m_impl->textContainer);
    else
        m_impl->layout->removeChild(m_impl->textContainer);

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

float SSliderImpl::maxLabelSize() {
    // approximate width: count digits of the widest endpoint, add room for
    // a sign / fractional suffix. still a heuristic (no pango pass), but at
    // least correct for the common cases. avoids log10(<=0) UB.
    const float absMax   = std::max(std::fabs(data.min), std::fabs(data.max));
    size_t      maxChars = absMax > 1.F ? sc<size_t>(std::floor(std::log10(absMax))) + 1 : 1;

    if (data.min < 0.F)
        maxChars += 1; // minus sign

    if (!data.snapInt)
        maxChars += 2; // ".X" suffix from std::format("{:.1f}", ...)

    return maxChars * 10.F;
}

std::string SSliderImpl::valueAsText() {
    if (data.snapInt)
        return std::format("{}", sc<int>(std::round(data.current)));

    return std::format("{:.1f}", data.current);
}

Hyprutils::Math::Vector2D CSliderElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CSliderElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);
}

std::optional<Vector2D> CSliderElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, false);
}

std::optional<Vector2D> CSliderElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, true);
}

bool CSliderElement::acceptsMouseInput() {
    return true;
}

ePointerShape CSliderElement::pointerShape() {
    return HT_POINTER_POINTER;
}

bool CSliderElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
