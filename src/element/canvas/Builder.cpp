#include "Canvas.hpp"

using namespace Hyprtoolkit;

SP<CCanvasBuilder> CCanvasBuilder::begin() {
    SP<CCanvasBuilder> p = SP<CCanvasBuilder>(new CCanvasBuilder());
    p->m_data            = makeUnique<SCanvasData>();
    p->m_self            = p;
    return p;
}

SP<CCanvasBuilder> CCanvasBuilder::draw(canvasDrawFn&& fn) {
    m_data->draw = std::move(fn);
    return m_self.lock();
}

SP<CCanvasBuilder> CCanvasBuilder::size(CDynamicSize&& s) {
    m_data->size = std::move(s);
    return m_self.lock();
}

SP<CCanvasElement> CCanvasBuilder::commence() {
    if (m_element) {
        m_element->replaceData(*m_data);
        return m_element.lock();
    }

    return CCanvasElement::create(*m_data);
}
