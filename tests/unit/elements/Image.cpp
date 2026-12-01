#include <gtest/gtest.h>

#include <element/image/Image.hpp>
#include <hyprgraphics/resource/resources/ImageResource.hpp>
#include <hyprtoolkit/system/Icons.hpp>
#include <resource/assetCache/AssetCache.hpp>

#include "core/BackendContext.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

class CDummyIcon final : public ISystemIconDescription {
  public:
    bool exists() override {
        return true;
    }

    bool scalable() override {
        return true;
    }
};

class CDummyFrame final : public IScreencopyFrame {
  public:
    Vector2D size() override {
        return {};
    }

    std::expected<SDMABUF, eScreencopyError> exportDMABUF() override {
        return std::unexpected(SCREENCOPY_ERROR_UNSUPPORTED);
    }

    std::expected<SPixelBuffer, eScreencopyError> readPixels(const std::optional<CBox>& region) override {
        return std::unexpected(SCREENCOPY_ERROR_UNSUPPORTED);
    }
};

// the cache key has to encode the fit mode, otherwise two elements sharing a path but rendering
// with different fit modes collide on one cached texture (the texture bakes in the fit mode). this
// is the hyprpaper "same image, two monitors, different fit_mode" bug.
TEST(Element, imageCacheStringEncodesFitMode) {
    SImageImpl a, b;
    a.data.path = b.data.path = "wallpaper.png";

    a.data.fitMode = IMAGE_FIT_MODE_COVER;
    b.data.fitMode = IMAGE_FIT_MODE_STRETCH;
    EXPECT_NE(a.getCacheString(), b.getCacheString());

    b.data.fitMode = IMAGE_FIT_MODE_COVER;
    EXPECT_EQ(a.getCacheString(), b.getCacheString());
}

TEST(Element, imageSourcesAreExclusive) {
    SImageData data;
    const auto icon = makeShared<CDummyIcon>();

    data.setData({1, 2, 3});
    EXPECT_FALSE(data.data.empty());
    EXPECT_TRUE(data.path.empty());
    EXPECT_FALSE(data.icon);

    data.setPath("image.png");
    EXPECT_TRUE(data.data.empty());
    EXPECT_EQ(data.path, "image.png");
    EXPECT_FALSE(data.icon);

    data.setIcon(icon);
    EXPECT_TRUE(data.data.empty());
    EXPECT_TRUE(data.path.empty());
    EXPECT_EQ(data.icon, icon);

    const auto frame = makeShared<CDummyFrame>();

    data.setScreencopy(frame);
    EXPECT_TRUE(data.data.empty());
    EXPECT_TRUE(data.path.empty());
    EXPECT_FALSE(data.icon);
    EXPECT_EQ(data.screencopy, frame);

    data.setPath("image.png");
    EXPECT_FALSE(data.screencopy);

    data.setScreencopy(frame);
    data.setIcon(icon);
    EXPECT_FALSE(data.screencopy);

    data.setScreencopy(frame);
    data.setData({1, 2, 3});
    EXPECT_FALSE(data.screencopy);
}

TEST(Element, imageCacheEntryReportsFailure) {
    const auto entry = makeShared<Asset::CAssetCacheEntry>("broken-image");
    int        done  = 0;
    entry->m_events.done.listenStatic([&done] { ++done; });

    entry->fail();

    EXPECT_EQ(entry->status(), Asset::CACHE_ENTRY_FAILED);
    EXPECT_EQ(done, 1);
}

TEST(Element, assetCacheOnlyReturnsFinishedEntries) {
    g_backendServices = makeUnique<SBackendServices>(makeDefaultBackendServices());

    // whoever is loading this can die before it's done, so nobody else may wait on it
    const auto pending = makeShared<Asset::CAssetCacheEntry>("shared-image");
    Asset::assetCache()->cache(pending);
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), nullptr);

    // and it must not hide one that did finish
    const auto finished = makeShared<Asset::CAssetCacheEntry>("shared-image", nullptr);
    Asset::assetCache()->cache(finished);
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), finished);

    finished->fail();
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), nullptr);

    g_backendServices.reset();
}

TEST(Element, imageRecognizesScalablePaths) {
    SImageImpl image;

    image.data.path = "image.png";
    EXPECT_FALSE(image.scalable());

    image.data.path = "image.svg";
    EXPECT_TRUE(image.scalable());
}
