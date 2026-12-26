#include "VirtualListView.hpp"

using namespace Hyprtoolkit;

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::begin() {
    SP<CVirtualListViewBuilder> p = SP<CVirtualListViewBuilder>(new CVirtualListViewBuilder());
    p->m_data                     = makeUnique<SVirtualListViewData>();
    p->m_self                     = p;
    return p;
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::itemCount(size_t x) {
    m_data->itemCount = x;
    return m_self.lock();
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::itemFactory(std::function<SP<IElement>(size_t index)>&& x) {
    m_data->itemFactory = std::move(x);
    return m_self.lock();
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::estimatedItemHeight(float x) {
    m_data->estimatedItemHeight = x;
    return m_self.lock();
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::anchorToEnd(bool x) {
    m_data->anchorToEnd = x;
    return m_self.lock();
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::onVisibleRangeChanged(std::function<void(SP<CVirtualListViewElement>, size_t first, size_t last)>&& x) {
    m_data->onVisibleRangeChanged = std::move(x);
    return m_self.lock();
}

SP<CVirtualListViewBuilder> CVirtualListViewBuilder::size(CDynamicSize&& s) {
    m_data->size = std::move(s);
    return m_self.lock();
}

SP<CVirtualListViewElement> CVirtualListViewBuilder::commence() {
    if (m_element) {
        m_element->replaceData(*m_data);
        return m_element.lock();
    }

    return CVirtualListViewElement::create(*m_data);
}
