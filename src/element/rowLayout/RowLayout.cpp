#include "RowLayout.hpp"
#include <cmath>

#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../window/ToolkitWindow.hpp"

#include "../Element.hpp"
#include "../LinearLayout.hpp"

using namespace Hyprtoolkit;

SP<CRowLayoutElement> CRowLayoutElement::create(const SRowLayoutData& data) {
    auto p          = SP<CRowLayoutElement>(new CRowLayoutElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    return p;
}

CRowLayoutElement::CRowLayoutElement(const SRowLayoutData& data) : IElement(), m_impl(makeUnique<SRowLayoutImpl>()) {
    m_impl->data = data;
}

void CRowLayoutElement::paint() {
    ; // no-op
}

SP<CRowLayoutBuilder> CRowLayoutElement::rebuild() {
    auto p       = SP<CRowLayoutBuilder>(new CRowLayoutBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SRowLayoutData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CRowLayoutElement::replaceData(const SRowLayoutData& data) {
    m_impl->data = data;

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CRowLayoutElement::reposition(const Hyprutils::Math::CBox& sbox, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(sbox);

    const auto CHILDREN = impl->visibleChildren();
    const auto SPACE    = LinearLayout::withoutGaps<true>(impl->position.size(), m_impl->data.gap, CHILDREN.size());
    LinearLayout::reposition<true>(this, impl->position, CHILDREN, {.gap = m_impl->data.gap, .align = m_impl->data.align, .justify = m_impl->data.justify}, SPACE,
                                   [this](SP<IElement> c, const Hyprutils::Math::Vector2D& space) { return childSize(c, space); });
}

Hyprutils::Math::Vector2D CRowLayoutElement::childSize(Hyprutils::Memory::CSharedPointer<IElement> child, const Hyprutils::Math::Vector2D& space) {
    if (const auto PREFERRED = child->preferredSize(space))
        return *PREFERRED;
    if (const auto MINIMUM = child->minimumSize(space))
        return *MINIMUM;
    return {-1, -1};
}

Hyprutils::Math::Vector2D CRowLayoutElement::size() {
    return impl->position.size();
}

std::optional<Hyprutils::Math::Vector2D> CRowLayoutElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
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
    parentForChild      = LinearLayout::withoutGaps<true>(parentForChild, m_impl->data.gap, CHILDREN.size());

    // We never want percent children to drive the preferred size of their parent.
    std::vector<Vector2D> prefs(CHILDREN.size());
    double                fixedWidth = 0;
    size_t                growers    = 0;
    for (size_t i = 0; i < CHILDREN.size(); ++i) {
        if (CHILDREN.at(i)->impl->growH) {
            growers++;
            continue;
        }

        prefs.at(i) = CHILDREN.at(i)->preferredSize(parentForChild, false).value_or({0, 0});
        fixedWidth += prefs.at(i).x;
    }

    // what grows shares what the rest leave, like when it's placed
    const Vector2D LEFT = {std::max(0.0, parentForChild.x - fixedWidth) / std::max<size_t>(1, growers), parentForChild.y};
    for (size_t i = 0; i < CHILDREN.size(); ++i) {
        if (CHILDREN.at(i)->impl->growH)
            prefs.at(i) = CHILDREN.at(i)->preferredSize(LEFT, false).value_or({0, 0});
    }

    Vector2D max;
    for (const auto& childPref : prefs) {
        max.x += childPref.x + m_impl->data.gap;
        max.y = std::max(max.y, childPref.y);
    }

    if (!CHILDREN.empty())
        max.x -= m_impl->data.gap;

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

std::optional<Hyprutils::Math::Vector2D> CRowLayoutElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    const auto CHILDREN = impl->visibleChildren();
    const auto SPACE    = LinearLayout::withoutGaps<true>(impl->position.size(), m_impl->data.gap, CHILDREN.size());

    Vector2D   min;
    for (const auto& child : CHILDREN) {
        min.y = std::max(min.y, childSize(child, SPACE).y);
    }

    return min;
}

bool CRowLayoutElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
