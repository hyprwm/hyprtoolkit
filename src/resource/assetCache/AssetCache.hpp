#pragma once

#include "AssetCacheEntry.hpp"

#include <string>

#include <absl/container/flat_hash_map.h>
#include <absl/hash/hash.h>

namespace Hyprtoolkit::Asset {

    // AssetCache is a cache for loading assets. Since we keep assets (images) as
    // textures in VRAM, we don't want to load the same raster asset multiple times.
    // IMPORTANT: AssetCache holds only WEAK references to the entries. You need
    // to hold your own ref somewhere to avoid the asset going dead
    template <typename Key, typename Hash = absl::Hash<Key>>
    class CAssetCache {
      public:
        CAssetCache()  = default;
        ~CAssetCache() = default;

        CAssetCache(const CAssetCache&) = delete;
        CAssetCache(CAssetCache&)       = delete;
        CAssetCache(CAssetCache&&)      = delete;

        // svg / icon entries are keyed per-resolution by the caller (see
        // CImageElement::getCacheString), so a flat string match here is enough.
        // Entries still loading aren't returned: they never finish if their owner dies.
        SP<CAssetCacheEntry> get(const Key& key);

        // like get(), but also returns entries still loading. Only for entries owning
        // their resource (see CAssetCacheEntry::setResource), as those finish without their creator.
        SP<CAssetCacheEntry> getAny(const Key& key);

        // replaces whatever was cached under the key
        void cache(const Key& key, SP<CAssetCacheEntry> entry);

      private:
        void                                                 gc();

        absl::flat_hash_map<Key, WP<CAssetCacheEntry>, Hash> m_entries;

        // expired entries are swept once the map doubles, to keep cache() amortized O(1)
        static constexpr size_t GC_THRESHOLD_MIN = 64;
        size_t                  m_gcThreshold    = GC_THRESHOLD_MIN;
    };

    SP<CAssetCache<std::string>> assetCache();
};
