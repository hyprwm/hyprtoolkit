#include "Image.hpp"

using namespace Hyprtoolkit;

void SImageData::setPath(std::string&& value) {
    path = std::move(value);
    icon.reset();
    data.clear();
    screencopy.reset();
}

void SImageData::setIcon(const SP<ISystemIconDescription>& value) {
    path.clear();
    icon = value;
    data.clear();
    screencopy.reset();
}

void SImageData::setData(std::vector<uint8_t>&& value, std::string&& key) {
    path.clear();
    icon.reset();
    data     = std::move(value);
    cacheKey = std::move(key);
    screencopy.reset();
}

void SImageData::setScreencopy(const SP<IScreencopyFrame>& value) {
    path.clear();
    icon.reset();
    data.clear();
    screencopy = value;
}

SP<CImageBuilder> CImageBuilder::begin() {
    SP<CImageBuilder> p = SP<CImageBuilder>(new CImageBuilder());
    p->m_data           = makeUnique<SImageData>();
    p->m_self           = p;
    return p;
}

SP<CImageBuilder> CImageBuilder::path(std::string&& s) {
    m_data->setPath(std::move(s));
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::a(float a) {
    m_data->a = a;
    return m_self.lock();
}

Hyprutils::Memory::CSharedPointer<CImageBuilder> CImageBuilder::sync(bool x) {
    m_data->sync = x;
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::animate(bool x) {
    m_data->animate = x;
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::fitMode(eImageFitMode x) {
    m_data->fitMode = x;
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::rounding(int x) {
    return rounding(SCornerRadii{x, x, x, x});
}

SP<CImageBuilder> CImageBuilder::rounding(const SCornerRadii& x) {
    m_data->rounding = x;
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::icon(const SP<ISystemIconDescription>& x) {
    m_data->setIcon(x);
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::data(std::vector<uint8_t>&& x, std::string&& cacheKey) {
    m_data->setData(std::move(x), std::move(cacheKey));
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::data(std::vector<uint8_t>&& x) {
    m_data->setData(std::move(x));
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::screencopy(const SP<IScreencopyFrame>& x) {
    m_data->setScreencopy(x);
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::size(CDynamicSize&& s) {
    m_data->size = std::move(s);
    return m_self.lock();
}

SP<CImageBuilder> CImageBuilder::onLoaded(imageLoadedFn&& fn) {
    m_data->onLoaded = std::move(fn);
    return m_self.lock();
}

SP<CImageElement> CImageBuilder::commence() {
    if (m_element) {
        m_element->replaceData(*m_data);
        return m_element.lock();
    }

    return CImageElement::create(*m_data);
}
