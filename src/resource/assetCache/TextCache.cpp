#include "TextCache.hpp"

using namespace Hyprtoolkit;
using namespace Hyprtoolkit::Asset;

// antialiasing, hinting, weight and italic are never set by text elements, so they aren't keyed
STextCacheKey STextCacheKey::from(const Hyprgraphics::CTextResource::STextResourceData& data) {
    const auto RGB = data.color.asRgb();

    return STextCacheKey{
        .text      = data.text,
        .font      = data.font,
        .fontSize  = data.fontSize,
        .color     = {RGB.r, RGB.g, RGB.b},
        .align     = data.align,
        .maxSize   = data.maxSize.value_or(Hyprutils::Math::Vector2D{-1, -1}),
        .ellipsize = data.ellipsize,
        .wrap      = data.wrap,
    };
}

size_t STextCacheKey::hash() const {
    return absl::HashOf(text, font, fontSize, color, align, maxSize.x, maxSize.y, ellipsize, wrap);
}

size_t STextCacheKey::SHash::operator()(const STextCacheKey& key) const {
    return key.hash();
}

SP<CTextCache> Asset::textCache() {
    static auto cache = makeShared<CTextCache>();
    return cache;
}
