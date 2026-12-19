#pragma once

#include "AssetCache.hpp"

#include <array>

#include <hyprgraphics/resource/resources/TextResource.hpp>
#include <hyprutils/math/Vector2D.hpp>

namespace Hyprtoolkit::Asset {

    // everything a text element sets on its resource, so equal keys render equal textures
    struct STextCacheKey {
        std::string                                     text;
        std::string                                     font;
        size_t                                          fontSize = 0;
        std::array<double, 3>                           color    = {};
        Hyprgraphics::CTextResource::eTextAlignmentMode align    = Hyprgraphics::CTextResource::TEXT_ALIGN_LEFT;
        Hyprutils::Math::Vector2D                       maxSize;
        bool                                            ellipsize = false;
        bool                                            wrap      = false;

        static STextCacheKey                            from(const Hyprgraphics::CTextResource::STextResourceData& data);

        size_t                                          hash() const;
        bool                                            operator==(const STextCacheKey&) const = default;

        struct SHash {
            size_t operator()(const STextCacheKey& key) const;
        };
    };

    using CTextCache = CAssetCache<STextCacheKey, STextCacheKey::SHash>;

    SP<CTextCache> textCache();
};
