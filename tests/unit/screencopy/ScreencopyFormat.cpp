#include <screencopy/ScreencopyFormat.hpp>

#include <gtest/gtest.h>

#include <drm_fourcc.h>

using namespace Hyprtoolkit;

static std::vector<uint64_t> importsLinear(uint32_t drmFormat) {
    return {DRM_FORMAT_MOD_LINEAR};
}

TEST(Screencopy, opaqueFormatsArePreferred) {
    const auto FORMAT = Screencopy::pickFormat(
        {
            {.drmFormat = DRM_FORMAT_ARGB8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
            {.drmFormat = DRM_FORMAT_XBGR2101010, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
            {.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
        },
        importsLinear);

    // the first one, the compositor knows best
    ASSERT_TRUE(FORMAT);
    EXPECT_EQ(FORMAT->drmFormat, DRM_FORMAT_XBGR2101010);
}

TEST(Screencopy, unusableFormatsAreSkipped) {
    const auto FORMAT = Screencopy::pickFormat(
        {
            {.drmFormat = DRM_FORMAT_NV12, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
            {.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = {I915_FORMAT_MOD_X_TILED}},
            {.drmFormat = DRM_FORMAT_ARGB8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
        },
        importsLinear);

    ASSERT_TRUE(FORMAT);
    EXPECT_EQ(FORMAT->drmFormat, DRM_FORMAT_ARGB8888);

    EXPECT_FALSE(Screencopy::pickFormat({{.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = {I915_FORMAT_MOD_X_TILED}}}, importsLinear));
    EXPECT_FALSE(Screencopy::pickFormat({}, importsLinear));
}

TEST(Screencopy, onlyCommonModifiersAreUsed) {
    const auto FORMAT = Screencopy::pickFormat(
        {
            {.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = {I915_FORMAT_MOD_X_TILED, DRM_FORMAT_MOD_LINEAR, DRM_FORMAT_MOD_INVALID}},
        },
        importsLinear);

    // implicit is always fine if it's offered, drivers don't list it
    ASSERT_TRUE(FORMAT);
    EXPECT_EQ(FORMAT->modifiers, std::vector<uint64_t>({DRM_FORMAT_MOD_LINEAR, DRM_FORMAT_MOD_INVALID}));
}
