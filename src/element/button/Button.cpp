#include "Button.hpp"

#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/system/Icons.hpp>

#include <cmath>

#include "../../core/InternalBackend.hpp"
#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/AnimationManager.hpp"
#include "../Element.hpp"

using namespace Hyprtoolkit;
using namespace Hyprgraphics;

constexpr double BUTTON_PAD = 7;
// of the font size, in points, so the icon is about as big as the text would be
constexpr float   ICON_SCALE = 1.4F;

static CHyprColor buttonColor(const SButtonImpl& impl) {
    if (impl.data.accent)
        return impl.hovered ? g_palette->m_colors.accent.brighten(0.1F) : g_palette->m_colors.accent;
    if (impl.data.noBg)
        return impl.hovered ? g_palette->m_colors.base.brighten(0.05F) : CHyprColor{g_palette->m_colors.base.asRGB(), 0.F};
    return impl.hovered ? g_palette->m_colors.base.brighten(impl.data.noBorder ? 0.3F : 0.11F) : g_palette->m_colors.base;
}

static CHyprColor buttonBorderColor(const SButtonImpl& impl) {
    if (impl.hovered || impl.data.accent)
        return g_palette->m_colors.accent;
    return g_palette->m_colors.alternateBase;
}

SP<CButtonElement> CButtonElement::create(const SButtonData& data) {
    auto p          = SP<CButtonElement>(new CButtonElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;

    // needs self, children added without it have no parent
    p->addChild(p->m_impl->background);
    return p;
}

CButtonElement::CButtonElement(const SButtonData& data) : IElement(), m_impl(makeUnique<SButtonImpl>()) {
    m_impl->data = data;

    m_impl->background = CRectangleBuilder::begin()
                             ->color([impl = m_impl.get()] { return buttonColor(*impl); })
                             ->rounding(g_palette->m_vars.smallRounding)
                             ->borderColor([impl = m_impl.get()] { return buttonBorderColor(*impl); })
                             ->borderThickness(data.noBorder ? 0 : 1)
                             ->size(CDynamicSize{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                             ->commence();
    // its label and icon are absolute in it
    m_impl->background->impl->sizedByAbsolute = true;

    m_impl->label = CTextBuilder::begin()
                        ->text(std::string{data.label})
                        ->markup(data.markup)
                        ->fontSize(CFontSize{data.fontSize})
                        ->fontFamily(std::string{data.fontFamily})
                        ->color([impl = m_impl.get()] {
                            auto c = g_palette->m_colors.text;
                            if (impl->data.accent)
                                c = g_palette->m_colors.accent.asOkLab().l > 0.5 ? g_palette->m_colors.background : g_palette->m_colors.brightText;
                            if (!impl->data.enabled)
                                c.a *= 0.5F;
                            return c;
                        })
                        ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})
                        ->align(m_impl->data.alignText)
                        ->callback([this] {
                            m_impl->labelChanged = true;
                            if (impl->window)
                                impl->window->scheduleReposition(impl->self);
                        })
                        ->noEllipsize(!m_impl->data.ellipsize)
                        ->commence();

    m_impl->label->setPositionMode(HT_POSITION_ABSOLUTE);
    m_impl->label->setPositionFlag(
        m_impl->data.alignText == HT_FONT_ALIGN_CENTER ? HT_POSITION_FLAG_CENTER : (m_impl->data.alignText == HT_FONT_ALIGN_RIGHT ? HT_POSITION_FLAG_RIGHT : HT_POSITION_FLAG_LEFT),
        true);
    m_impl->label->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);

    m_impl->label->setMargin(BUTTON_PAD);
    m_impl->updateContent();

    impl->m_externalEvents.mouseEnter.listenStatic([this](const Vector2D& pos) {
        if (!m_impl->data.enabled)
            return;
        m_impl->hovered = true;
        SP<IElement>{m_impl->background}->recheckColor();
    });

    impl->m_externalEvents.mouseLeave.listenStatic([this]() {
        m_impl->hovered = false;
        SP<IElement>{m_impl->background}->recheckColor();
    });

    impl->m_externalEvents.mouseButton.listenStatic([this](const Input::eMouseButton button, bool down) {
        if (!down || !m_impl->data.enabled)
            return;

        if (button == Input::MOUSE_BUTTON_RIGHT) {
            if (m_impl->data.onRightClick)
                m_impl->data.onRightClick(m_impl->self.lock());
        } else if (button == Input::MOUSE_BUTTON_LEFT) {
            if (m_impl->data.onMainClick)
                m_impl->data.onMainClick(m_impl->self.lock());
        }
    });

    impl->grouped = true;
}

void SButtonImpl::updateContent() {
    if (!data.icon || !data.icon->exists()) {
        if (image)
            background->removeChild(image);

        image.reset();
        background->insertChild(label, 0);
        return;
    }

    background->removeChild(label);

    // the padding is taken from the box
    const double SIZE  = std::round(data.fontSize.ptSize() * ICON_SCALE) + (BUTTON_PAD * 2);
    const float  ALPHA = data.enabled ? 1.F : 0.5F;

    if (image) {
        image->rebuild()->icon(data.icon)->a(ALPHA)->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {SIZE, SIZE}})->commence();
        return;
    }

    image = CImageBuilder::begin()
                ->icon(data.icon)
                ->a(ALPHA)
                ->fitMode(IMAGE_FIT_MODE_CONTAIN)
                ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {SIZE, SIZE}})
                ->commence();
    image->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    image->setPositionFlag(IElement::HT_POSITION_FLAG_CENTER, true);
    image->setMargin(BUTTON_PAD);
    background->addChild(image);
}

void CButtonElement::paint() {
    ;
}

void CButtonElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

void CButtonElement::setLabel(std::string label) {
    if (label == m_impl->data.label)
        return;

    m_impl->data.label = std::move(label);
    m_impl->label->setText(m_impl->data.label);
}

void CButtonElement::setEnabled(bool enabled) {
    if (enabled == m_impl->data.enabled)
        return;

    m_impl->data.enabled = enabled;
    m_impl->label->recheckColor();
    m_impl->updateContent();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

SP<CButtonBuilder> CButtonElement::rebuild() {
    auto p       = SP<CButtonBuilder>(new CButtonBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SButtonData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CButtonElement::replaceData(const SButtonData& data) {
    m_impl->data = data;

    m_impl->background->rebuild()
        ->color([impl = m_impl.get()] { return buttonColor(*impl); })
        ->borderColor([impl = m_impl.get()] { return buttonBorderColor(*impl); })
        ->borderThickness(data.noBorder ? 0 : 1)
        ->commence();

    m_impl->label->rebuild()
        ->text(std::string{data.label})
        ->markup(data.markup)
        ->fontSize(CFontSize{data.fontSize})
        ->fontFamily(std::string{data.fontFamily})
        ->color([impl = m_impl.get()] {
            auto c = g_palette->m_colors.text;
            if (impl->data.accent)
                c = g_palette->m_colors.accent.asOkLab().l > 0.5 ? g_palette->m_colors.background : g_palette->m_colors.brightText;
            if (!impl->data.enabled)
                c.a *= 0.5F;
            return c;
        })
        ->align(data.alignText)
        ->noEllipsize(!data.ellipsize)
        ->commence();

    m_impl->label->setPositionFlag(HT_POSITION_FLAG_ALL, false);
    m_impl->label->setPositionFlag(
        m_impl->data.alignText == HT_FONT_ALIGN_CENTER ? HT_POSITION_FLAG_CENTER : (m_impl->data.alignText == HT_FONT_ALIGN_RIGHT ? HT_POSITION_FLAG_RIGHT : HT_POSITION_FLAG_LEFT),
        true);
    m_impl->label->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);

    m_impl->updateContent();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

Hyprutils::Math::Vector2D CButtonElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CButtonElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);
}

std::optional<Vector2D> CButtonElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, false);
}

std::optional<Vector2D> CButtonElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, true);
}

bool CButtonElement::acceptsMouseInput() {
    return true;
}

ePointerShape CButtonElement::pointerShape() {
    return HT_POINTER_POINTER;
}

bool CButtonElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
