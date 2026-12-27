#include <gtest/gtest.h>

#include <element/image/Image.hpp>
#include <hyprgraphics/resource/resources/ImageResource.hpp>
#include <hyprgraphics/resource/resources/TextResource.hpp>
#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/system/Icons.hpp>
#include <system/Icons.hpp>
#include <resource/assetCache/AssetCache.hpp>

#include "core/BackendContext.hpp"
#include "core/InternalBackend.hpp"
#include "../tricks/TestBackend.hpp"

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

TEST(Element, imageDataIsCachedOnlyUnderAKey) {
    SImageImpl a, b;
    a.data.setData({1, 2, 3});
    b.data.setData({1, 2, 3});
    EXPECT_NE(a.getCacheString(), b.getCacheString());

    a.data.setData({1, 2, 3}, "mxc://example.org/avatar@64");
    b.data.setData({4, 5, 6}, "mxc://example.org/avatar@64");
    EXPECT_EQ(a.getCacheString(), b.getCacheString());

    b.data.fitMode = IMAGE_FIT_MODE_COVER;
    EXPECT_NE(a.getCacheString(), b.getCacheString());

    // new data without a key isn't the old image
    a.data.setData({1, 2, 3});
    EXPECT_TRUE(a.data.cacheKey.empty());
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
    Asset::assetCache()->cache("shared-image", pending);
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), nullptr);

    // and it must not hide one that did finish
    const auto finished = makeShared<Asset::CAssetCacheEntry>("shared-image", nullptr);
    Asset::assetCache()->cache("shared-image", finished);
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), finished);

    finished->fail();
    EXPECT_EQ(Asset::assetCache()->get("shared-image"), nullptr);

    g_backendServices.reset();
}

TEST(Element, assetCacheGetAnyReturnsLoadingEntries) {
    g_backendServices = makeUnique<SBackendServices>(makeDefaultBackendServices());

    const auto pending = makeShared<Asset::CAssetCacheEntry>("loading-image");
    Asset::assetCache()->cache("loading-image", pending);
    EXPECT_EQ(Asset::assetCache()->getAny("loading-image"), pending);

    pending->fail();
    EXPECT_EQ(Asset::assetCache()->getAny("loading-image"), nullptr);

    g_backendServices.reset();
}

// the resource holds the whole cpu-side image, it must not outlive the upload
TEST(Element, assetCacheEntryDropsResourceWhenDone) {
    const auto                        entry = makeShared<Asset::CAssetCacheEntry>("image");
    const auto                        text  = makeAtomicShared<Hyprgraphics::CTextResource>(Hyprgraphics::CTextResource::STextResourceData{});
    ASP<Hyprgraphics::IAsyncResource> resource(text);

    entry->setResource(resource);
    EXPECT_TRUE(entry->resource());

    entry->texDone(nullptr);
    EXPECT_FALSE(entry->resource());
}

TEST(Element, imageRecognizesScalablePaths) {
    SImageImpl image;

    image.data.path = "image.png";
    EXPECT_FALSE(image.scalable());

    image.data.path = "image.svg";
    EXPECT_TRUE(image.scalable());
}

class CImageLoadTest : public testing::Test {
  protected:
    void SetUp() override {
        m_backend = makeShared<Tests::CTestBackend>();
        g_backend = m_backend;

        m_element             = CImageBuilder::begin()->commence();
        m_image.self          = m_element;
        m_image.data.onLoaded = [this](SP<CImageElement> element, const SImageLoadEvent& event) {
            EXPECT_EQ(element, m_element);
            m_event = event;
        };
    }

    void TearDown() override {
        g_backend.reset();
    }

    SP<Tests::CTestBackend>        m_backend;
    SP<CImageElement>              m_element;
    SImageImpl                     m_image;
    std::optional<SImageLoadEvent> m_event;
};

// it can be in a paint, which mustn't be changed under its feet
TEST_F(CImageLoadTest, reportsTheSizeFromAnIdle) {
    m_image.size = {100, 50};
    m_image.postImageScheduleRecalc();
    EXPECT_FALSE(m_event);

    m_backend->runIdles();
    ASSERT_TRUE(m_event);
    EXPECT_TRUE(m_event->success);
    EXPECT_EQ(m_event->pixelSize, Vector2D(100, 50));
}

TEST_F(CImageLoadTest, reportsFailures) {
    m_image.size   = {100, 50}; // of the last one
    m_image.failed = true;
    m_image.postImageScheduleRecalc();

    m_backend->runIdles();
    ASSERT_TRUE(m_event);
    EXPECT_FALSE(m_event->success);
    EXPECT_EQ(m_event->pixelSize, Vector2D{});
}

TEST_F(CImageLoadTest, isntReportedToGoneElements) {
    m_image.postImageScheduleRecalc();
    m_element.reset();

    m_backend->runIdles();
    EXPECT_FALSE(m_event);
}

// a cache hit mustn't keep the texture it replaced alive
TEST_F(CImageLoadTest, dropsTheOldEntry) {
    m_image.oldCacheEntry = makeShared<Asset::CAssetCacheEntry>("old");
    m_image.postImageScheduleRecalc();

    EXPECT_FALSE(m_image.oldCacheEntry);
}

TEST_F(CImageLoadTest, isntReportedOnceCleared) {
    m_image.postImageScheduleRecalc();
    m_image.data.onLoaded = {};

    m_backend->runIdles();
    EXPECT_FALSE(m_event);
}

// icons are recolored to the palette, so a cached icon can't be reused once the palette changed
TEST_F(CImageLoadTest, iconCacheStringFollowsThePalette) {
    const auto icon  = makeShared<CSystemIconDescription>();
    icon->m_bestPath = "icon.svg";
    m_image.data.setIcon(icon);

    g_palette                = CPalette::emptyPalette();
    const auto BEFORE        = m_image.getCacheString();
    g_palette->m_colors.text = CHyprColor{1.F, 0.F, 0.F};

    EXPECT_NE(m_image.getCacheString(), BEFORE);

    g_palette.reset();
}
