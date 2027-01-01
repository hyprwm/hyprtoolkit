#include "VirtualListView.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../../layout/Positioner.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../helpers/SmoothScroll.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../Element.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

// measuring what's made can show that more has to be made, which has to be measured too. Passes only measure
// what's new in them, so they're cheap. Bounded, in case the factory keeps making items of other heights
constexpr size_t            MAX_LAYOUT_PASSES = 8;

constexpr size_t            ALL_ITEMS = std::numeric_limits<size_t>::max();

SP<CVirtualListViewElement> CVirtualListViewElement::create(const SVirtualListViewData& data) {
    auto p          = SP<CVirtualListViewElement>(new CVirtualListViewElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    return p;
}

CVirtualListViewElement::CVirtualListViewElement(const SVirtualListViewData& data) : IElement(), m_impl(makeUnique<SVirtualListViewImpl>()) {
    m_impl->data        = data;
    m_impl->heights     = std::vector<float>(data.itemCount, data.estimatedItemHeight);
    m_impl->pinnedToEnd = data.anchorToEnd;
    impl->clipChildren  = true;

    m_impl->smooth = makeUnique<CSmoothScroll>(
        [this](double step) {
            const double CURRENT = m_impl->currentScroll();
            return std::clamp(step, -CURRENT, m_impl->maxScroll() - CURRENT);
        },
        [this](double step) {
            m_impl->setScroll(m_impl->currentScroll() + step);

            if (m_impl->headedToEnd && std::abs(m_impl->smooth->remaining()) < 0.5)
                m_impl->pinnedToEnd = true;

            m_impl->scheduleLayout();
        });

    m_impl->listeners.axis = impl->m_externalEvents.mouseAxis.listen([this](Input::SAxisEvent e) {
        if (e.axis != Input::AXIS_AXIS_VERTICAL)
            return;

        m_impl->headedToEnd = false;
        m_impl->smooth->axis(e);

        const double REMAINING = m_impl->smooth->remaining();
        m_impl->headedToEnd    = m_impl->data.anchorToEnd && REMAINING > 0 && m_impl->currentScroll() + REMAINING >= m_impl->maxScroll() - 0.5;

        m_impl->scheduleLayout();
    });

    m_impl->listeners.button = impl->m_externalEvents.mouseButton.listen([this](Input::eMouseButton button, bool down) {
        if (down)
            m_impl->smooth->stopKinetic();
    });
}

SP<CVirtualListViewBuilder> CVirtualListViewElement::rebuild() {
    auto p       = SP<CVirtualListViewBuilder>(new CVirtualListViewBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SVirtualListViewData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CVirtualListViewElement::replaceData(const SVirtualListViewData& data) {
    const bool COUNT_CHANGED = data.itemCount != m_impl->heights.size();

    m_impl->data = data;

    // the factory might be another one
    m_impl->dropItems(0, ALL_ITEMS);

    if (COUNT_CHANGED)
        reset(data.itemCount);
    else
        m_impl->scheduleLayout();
}

void CVirtualListViewElement::paint() {
    ; // no-op, the items draw themselves
}

void CVirtualListViewElement::reposition(const CBox& box, const Vector2D& maxSize) {
    IElement::reposition(box);

    m_impl->layout();
}

Vector2D CVirtualListViewElement::size() {
    return impl->position.size();
}

size_t CVirtualListViewElement::itemCount() const {
    return m_impl->heights.size();
}

void CVirtualListViewElement::insertItems(size_t index, size_t count) {
    if (count == 0)
        return;

    auto& list = *m_impl;
    index      = std::min(index, list.heights.size());

    // a list at its very top shows what's new there, otherwise what's shown stays where it is
    const bool AT_TOP = !list.data.anchorToEnd && list.anchorIndex == 0 && list.anchorDelta == 0;

    list.heights.insert(list.heights.begin() + index, count, list.data.estimatedItemHeight);
    list.offsetsDirty   = true;
    list.data.itemCount = list.heights.size();

    for (auto& item : list.items) {
        if (item.index >= index)
            item.index += count;
    }

    if (!AT_TOP && index <= list.anchorIndex)
        list.anchorIndex += count;

    if (list.scrollTarget && index <= *list.scrollTarget)
        *list.scrollTarget += count;

    list.scheduleLayout();
}

void CVirtualListViewElement::removeItems(size_t index, size_t count) {
    auto& list = *m_impl;
    if (count == 0 || index >= list.heights.size())
        return;

    count = std::min(count, list.heights.size() - index);

    list.dropItems(index, count);
    list.heights.erase(list.heights.begin() + index, list.heights.begin() + index + count);
    list.offsetsDirty   = true;
    list.data.itemCount = list.heights.size();

    for (auto& item : list.items) {
        if (item.index >= index)
            item.index -= count;
    }

    if (list.scrollTarget && *list.scrollTarget >= index + count)
        *list.scrollTarget -= count;
    else if (list.scrollTarget && *list.scrollTarget >= index)
        list.scrollTarget.reset();

    if (list.anchorIndex >= index + count)
        list.anchorIndex -= count;
    else if (list.anchorIndex >= index) {
        // it's gone, what came after it takes its place
        list.anchorIndex = index;
        list.anchorDelta = 0;
    }

    list.scheduleLayout();
}

void CVirtualListViewElement::updateItems(size_t index, size_t count) {
    m_impl->dropItems(index, count);
    m_impl->scheduleLayout();
}

void CVirtualListViewElement::reset(size_t count) {
    auto& list = *m_impl;

    list.smooth->stop();
    list.dropItems(0, ALL_ITEMS);
    list.heights        = std::vector<float>(count, list.data.estimatedItemHeight);
    list.offsetsDirty   = true;
    list.data.itemCount = count;
    list.anchorIndex    = 0;
    list.anchorDelta    = 0;
    list.pinnedToEnd    = list.data.anchorToEnd;
    list.scrollTarget.reset();

    list.scheduleLayout();
}

void CVirtualListViewElement::scrollToIndex(size_t index) {
    m_impl->smooth->stop();
    m_impl->pinnedToEnd  = false;
    m_impl->scrollTarget = index;
    m_impl->scheduleLayout();
}

void CVirtualListViewElement::scrollToEnd() {
    m_impl->smooth->stop();
    m_impl->pinnedToEnd = true;
    m_impl->scheduleLayout();
}

void CVirtualListViewElement::animateScroll(const SAnimation& animation) {
    m_impl->smooth->setAnimation(animation);
}

void CVirtualListViewElement::addChild(SP<IElement> child) {
    ;
}

void CVirtualListViewElement::insertChild(SP<IElement> child, size_t index) {
    ;
}

void CVirtualListViewElement::removeChild(SP<IElement> child) {
    ;
}

void CVirtualListViewElement::clearChildren() {
    ;
}

std::optional<Vector2D> CVirtualListViewElement::preferredSize(const Vector2D& parent, bool grow) {
    // a view of what's in it, which never sizes it however tall it is. It takes what it's given
    const auto SIZE = m_impl->data.size.calculate(parent, grow);
    return Vector2D{std::max(0.0, SIZE.x), std::max(0.0, SIZE.y)};
}

std::optional<Vector2D> CVirtualListViewElement::minimumSize(const Vector2D& parent) {
    return Vector2D{0, 0};
}

bool CVirtualListViewElement::acceptsMouseInput() {
    return true;
}

bool CVirtualListViewElement::alwaysGetMouseInput() {
    return true;
}

ePointerShape CVirtualListViewElement::pointerShape() {
    return HT_POINTER_ARROW;
}

bool CVirtualListViewElement::positioningDependsOnChild() {
    return false;
}

void SVirtualListViewImpl::ensureOffsets() {
    if (!offsetsDirty)
        return;

    offsets.resize(heights.size() + 1);
    offsets.at(0) = 0;
    for (size_t i = 0; i < heights.size(); ++i) {
        offsets.at(i + 1) = offsets.at(i) + heights.at(i);
    }

    offsetsDirty = false;
}

double SVirtualListViewImpl::offsetOf(size_t index) {
    ensureOffsets();
    return offsets.at(std::min(index, heights.size()));
}

double SVirtualListViewImpl::total() {
    return offsetOf(heights.size());
}

size_t SVirtualListViewImpl::indexAt(double offset) {
    if (heights.empty())
        return 0;

    ensureOffsets();

    // the last item that starts at or before it. Past ones that take up no space
    const auto   PAST  = std::ranges::upper_bound(offsets, offset);
    const size_t INDEX = PAST == offsets.begin() ? 0 : sc<size_t>(std::distance(offsets.begin(), PAST)) - 1;
    return std::min(INDEX, heights.size() - 1);
}

double SVirtualListViewImpl::maxScroll() {
    return std::max(0.0, total() - self->impl->position.h);
}

double SVirtualListViewImpl::currentScroll() {
    if (pinnedToEnd)
        return maxScroll();

    const double TOP = offsetOf(anchorIndex) + anchorDelta - (data.anchorToEnd ? self->impl->position.h : 0.0);
    return std::clamp(TOP, 0.0, maxScroll());
}

void SVirtualListViewImpl::setScroll(double scroll) {
    const double MAX = maxScroll();
    scroll           = std::clamp(scroll, 0.0, MAX);

    anchorAt(scroll);
    pinnedToEnd = data.anchorToEnd && scroll >= MAX - 0.5;
}

void SVirtualListViewImpl::anchorAt(double scroll) {
    if (!data.anchorToEnd) {
        anchorIndex = indexAt(scroll);
        anchorDelta = std::max(0.0, scroll - offsetOf(anchorIndex));
        return;
    }

    // the item the bottom is in, the one above if it's right between them
    const double BOTTOM = scroll + self->impl->position.h;
    anchorIndex         = indexAt(std::max(0.0, BOTTOM - 0.5));
    anchorDelta         = std::max(0.0, BOTTOM - offsetOf(anchorIndex));
}

double SVirtualListViewImpl::anchorTop(double viewHeight) const {
    return data.anchorToEnd ? viewHeight - anchorDelta : -anchorDelta;
}

void SVirtualListViewImpl::dropItems(size_t first, size_t count) {
    std::erase_if(items, [this, first, count](const SVirtualListItem& item) {
        if (item.index < first || item.index - first >= count)
            return false;

        self->IElement::removeChild(item.element);
        retired.emplace_back(item.element);
        return true;
    });
}

bool SVirtualListViewImpl::ensureItem(size_t index, double width) {
    auto item = std::ranges::find(items, index, &SVirtualListItem::index);

    if (item == items.end()) {
        auto element = data.itemFactory ? data.itemFactory(index) : nullptr;
        if (!element)
            return false;

        self->IElement::addChild(element);
        items.emplace_back(SVirtualListItem{.index = index, .element = std::move(element)});
        item = items.end() - 1;
    }

    if (item->measuredIn == layoutGeneration)
        return false;

    item->measuredIn = layoutGeneration;

    const auto HEIGHT = sc<float>(std::ceil(item->element->measure(Vector2D{width, 0.0}).y));
    if (heights.at(index) == HEIGHT)
        return false;

    heights.at(index) = HEIGHT;
    offsetsDirty      = true;
    return true;
}

bool SVirtualListViewImpl::fill(const CBox& box) {
    // as much again above and below, so scrolling doesn't run into what isn't made yet
    const double OVERSCAN = box.h / 2.0;

    // from what's measured so far, which can move where an item is from the view's bottom
    anchorAt(scrollTarget ? std::min(offsetOf(*scrollTarget), maxScroll()) : currentScroll());

    bool changed = false;

    // down from the anchor to past the bottom
    size_t last = anchorIndex;
    for (double y = anchorTop(box.h); last < heights.size(); ++last) {
        changed = ensureItem(last, box.w) || changed;
        y += heights.at(last);

        if (y >= box.h + OVERSCAN)
            break;
    }

    last = std::min(last, heights.size() - 1);

    // and up from it to past the top
    size_t first = anchorIndex;
    for (double y = anchorTop(box.h); first > 0 && y > -OVERSCAN; --first) {
        changed = ensureItem(first - 1, box.w) || changed;
        y -= heights.at(first - 1);
    }

    dropItems(0, first);
    dropItems(last + 1, ALL_ITEMS);

    return changed;
}

void SVirtualListViewImpl::layout() {
    const auto BOX = self->impl->position;

    ++layoutGeneration;

    if (heights.empty()) {
        dropItems(0, ALL_ITEMS);
        retired.clear();
        notifyVisibleRange();
        return;
    }

    // what's measured moves what's shown when it's clamped or pinned to the end, and that might need more
    for (size_t pass = 0; pass < MAX_LAYOUT_PASSES; ++pass) {
        if (!fill(BOX))
            break;
    }

    scrollTarget.reset();

    const double SCROLL = std::round(currentScroll());

    // from the item it ended up at, so what changes later is compared against the right one
    anchorAt(SCROLL);

    // too few to fill it sit at the bottom, like in a chat
    const double TOP = BOX.y + (data.anchorToEnd ? std::max(0.0, BOX.h - total()) : 0.0);

    for (const auto& item : items) {
        g_positioner->position(item.element, CBox{BOX.x, std::round(TOP + offsetOf(item.index) - SCROLL), BOX.w, heights.at(item.index)});
    }

    // what replaced them is made, and took what it could from them
    retired.clear();

    notifyVisibleRange();
}

void SVirtualListViewImpl::scheduleLayout() {
    if (self->impl->window)
        self->impl->window->scheduleReposition(self->impl->self);
}

void SVirtualListViewImpl::notifyVisibleRange() {
    if (heights.empty()) {
        notifiedRange.reset();
        return;
    }

    if (!data.onVisibleRangeChanged || !g_backend)
        return;

    const double SCROLL = currentScroll();
    const auto   RANGE  = std::pair{indexAt(SCROLL), indexAt(SCROLL + std::max(0.0, self->impl->position.h - 1))};

    if (RANGE == notifiedRange)
        return;

    notifiedRange = RANGE;

    // not from inside of the layout, the callback can change what's being laid out
    g_backend->addIdle([self = self, RANGE] {
        if (!self || !self->m_impl->data.onVisibleRangeChanged)
            return;

        // a copy, it can rebuild us
        const auto ONCHANGED = self->m_impl->data.onVisibleRangeChanged;
        ONCHANGED(self.lock(), RANGE.first, RANGE.second);
    });
}
