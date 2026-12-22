#include "Button.hpp"

using namespace Hyprtoolkit;

SP<CButtonBuilder> CButtonBuilder::begin() {
    SP<CButtonBuilder> p = SP<CButtonBuilder>(new CButtonBuilder());
    p->m_data            = makeUnique<SButtonData>();
    p->m_self            = p;
    return p;
}

SP<CButtonBuilder> CButtonBuilder::label(std::string&& s) {
    m_data->label = std::move(s);
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::icon(const SP<ISystemIconDescription>& x) {
    m_data->icon = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::markup(bool x) {
    m_data->markup = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::noBorder(bool x) {
    m_data->noBorder = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::noBg(bool x) {
    m_data->noBg = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::accent(bool x) {
    m_data->accent = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::ellipsize(bool x) {
    m_data->ellipsize = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::enabled(bool x) {
    m_data->enabled = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::fontFamily(std::string&& x) {
    m_data->fontFamily = std::move(x);
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::fontSize(CFontSize&& x) {
    m_data->fontSize = std::move(x);
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::alignText(eFontAlignment x) {
    m_data->alignText = x;
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::onMainClick(std::function<void(Hyprutils::Memory::CSharedPointer<CButtonElement>)>&& f) {
    m_data->onMainClick = std::move(f);
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::onRightClick(std::function<void(Hyprutils::Memory::CSharedPointer<CButtonElement>)>&& f) {
    m_data->onRightClick = std::move(f);
    return m_self.lock();
}

SP<CButtonBuilder> CButtonBuilder::size(CDynamicSize&& s) {
    m_data->size = std::move(s);
    return m_self.lock();
}

SP<CButtonElement> CButtonBuilder::commence() {
    if (m_element) {
        m_element->replaceData(*m_data);
        return m_element.lock();
    }

    return CButtonElement::create(*m_data);
}
