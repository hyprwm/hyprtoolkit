#include "ColumnLayout.hpp"
#include <cmath>

#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../window/ToolkitWindow.hpp"

#include "../Element.hpp"
#include "../LinearLayout.hpp"

using namespace Hyprtoolkit;

SP<CColumnLayoutElement> CColumnLayoutElement::create(const SColumnLayoutData& data) {
    auto p          = SP<CColumnLayoutElement>(new CColumnLayoutElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    return p;
}

CColumnLayoutElement::CColumnLayoutElement(const SColumnLayoutData& data) : IElement(), m_impl(makeUnique<SColumnLayoutImpl>()) {
    m_impl->data = data;
}

void CColumnLayoutElement::paint() {
    ; // no-op
}

SP<CColumnLayoutBuilder> CColumnLayoutElement::rebuild() {
    auto p       = SP<CColumnLayoutBuilder>(new CColumnLayoutBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SColumnLayoutData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CColumnLayoutElement::replaceData(const SColumnLayoutData& data) {
    m_impl->data = data;

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CColumnLayoutElement::reposition(const Hyprutils::Math::CBox& sbox, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(sbox);

    const auto CHILDREN = impl->visibleChildren();
    const auto SPACE    = LinearLayout::withoutGaps<false>(impl->position.size(), m_impl->data.gap, CHILDREN.size());
    LinearLayout::reposition<false>(this, impl->position, CHILDREN, {.gap = m_impl->data.gap, .align = m_impl->data.align, .justify = m_impl->data.justify}, SPACE,
                                    [this](SP<IElement> c, const Hyprutils::Math::Vector2D& space) { return childSize(c, space); });
}

Hyprutils::Math::Vector2D CColumnLayoutElement::size() {
    return impl->position.size();
}

Hyprutils::Math::Vector2D CColumnLayoutElement::childSize(Hyprutils::Memory::CSharedPointer<IElement> child, const Hyprutils::Math::Vector2D& space) {
    if (const auto PREFERRED = child->preferredSize(space))
        return *PREFERRED;
    if (const auto MINIMUM = child->minimumSize(space))
        return *MINIMUM;
    return {-1, -1};
}

std::optional<Hyprutils::Math::Vector2D> CColumnLayoutElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    auto calc = m_impl->data.size.calculate(parent, grow);

    if (calc.x != -1 && calc.y != -1)
        return calc;

    Vector2D parentForChild = parent;
    parentForChild.x -= impl->margin * 2;
    parentForChild.y -= impl->margin * 2;

    // children get our share of the parent inside our margin, even if it's a percent we don't report.
    // In whole pixels, layouts don't hand out less than that
    const auto BOUNDS = m_impl->data.size.calculate(parent, true).floor();
    if (BOUNDS.x != -1)
        parentForChild.x = BOUNDS.x - impl->margin * 2;
    if (BOUNDS.y != -1)
        parentForChild.y = BOUNDS.y - impl->margin * 2;

    const auto CHILDREN = impl->visibleChildren();
    parentForChild      = LinearLayout::withoutGaps<false>(parentForChild, m_impl->data.gap, CHILDREN.size());

    Vector2D max;
    for (const auto& child : CHILDREN) {
        // We never want percent children to drive the preferred size of their parent.
        Vector2D childPref = child->preferredSize(parentForChild, false).value_or({0, 0});

        max.x = std::max(max.x, childPref.x);
        max.y += childPref.y + m_impl->data.gap;
    }

    if (!CHILDREN.empty())
        max.y -= m_impl->data.gap;

    max.x += impl->margin * 2;
    max.y += impl->margin * 2;

    max.x = std::ceil(max.x);
    max.y = std::ceil(max.y);

    if (calc.x == -1)
        calc.x = max.x;
    if (calc.y == -1)
        calc.y = max.y;

    return calc;
}

std::optional<Hyprutils::Math::Vector2D> CColumnLayoutElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    const auto CHILDREN = impl->visibleChildren();
    const auto SPACE    = LinearLayout::withoutGaps<false>(impl->position.size(), m_impl->data.gap, CHILDREN.size());

    Vector2D   min;
    for (const auto& child : CHILDREN) {
        min.x = std::max(min.x, childSize(child, SPACE).x);
    }

    return min;
}

bool CColumnLayoutElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
