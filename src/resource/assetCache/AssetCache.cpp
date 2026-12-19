#include "AssetCache.hpp"
#include "TextCache.hpp"
#include "../../core/BackendContext.hpp"

#include <algorithm>

using namespace Hyprtoolkit;
using namespace Hyprtoolkit::Asset;

SP<CAssetCache<std::string>> Asset::assetCache() {
    static auto cache = makeShared<CAssetCache<std::string>>();
    return cache;
}

template <typename Key, typename Hash>
SP<CAssetCacheEntry> CAssetCache<Key, Hash>::get(const Key& key) {
    const auto ENTRY = getAny(key);
    if (!ENTRY || ENTRY->status() != CACHE_ENTRY_DONE)
        return nullptr;

    return ENTRY;
}

template <typename Key, typename Hash>
SP<CAssetCacheEntry> CAssetCache<Key, Hash>::getAny(const Key& key) {
    if (!g_backendServices)
        return nullptr;

    const auto IT = m_entries.find(key);
    if (IT == m_entries.end())
        return nullptr;

    const auto ENTRY = IT->second.lock();
    if (!ENTRY || ENTRY->generation() != g_backendServices->lifetime->generation || ENTRY->status() == CACHE_ENTRY_FAILED)
        return nullptr;

    return ENTRY;
}

template <typename Key, typename Hash>
void CAssetCache<Key, Hash>::cache(const Key& key, SP<CAssetCacheEntry> entry) {
    m_entries[key] = entry;

    if (m_entries.size() < m_gcThreshold)
        return;

    gc();
    m_gcThreshold = std::max(GC_THRESHOLD_MIN, m_entries.size() * 2);
}

template <typename Key, typename Hash>
void CAssetCache<Key, Hash>::gc() {
    absl::erase_if(m_entries, [](const auto& e) { return !e.second; });
}

template class Hyprtoolkit::Asset::CAssetCache<std::string>;
template class Hyprtoolkit::Asset::CAssetCache<STextCacheKey, STextCacheKey::SHash>;
