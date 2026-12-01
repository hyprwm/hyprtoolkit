#include <helpers/Transform.hpp>

#include <gtest/gtest.h>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

// where the top left and the bottom right pixel of a 3x2 image end up in the buffer, following the wl_output.transform spec:
// flip around the vertical axis first, then rotate counter-clockwise
struct STransformCase {
    eTransform transform = HYPRUTILS_TRANSFORM_NORMAL;
    Vector2D   bufferSize;
    Vector2D   topLeft, bottomRight;
};

static const std::array<STransformCase, 8> CASES = {{
    {HYPRUTILS_TRANSFORM_NORMAL, {3, 2}, {0, 0}, {2, 1}},
    {HYPRUTILS_TRANSFORM_90, {2, 3}, {0, 2}, {1, 0}},
    {HYPRUTILS_TRANSFORM_180, {3, 2}, {2, 1}, {0, 0}},
    {HYPRUTILS_TRANSFORM_270, {2, 3}, {1, 0}, {0, 2}},
    {HYPRUTILS_TRANSFORM_FLIPPED, {3, 2}, {2, 0}, {0, 1}},
    {HYPRUTILS_TRANSFORM_FLIPPED_90, {2, 3}, {0, 0}, {1, 2}},
    {HYPRUTILS_TRANSFORM_FLIPPED_180, {3, 2}, {0, 1}, {2, 0}},
    {HYPRUTILS_TRANSFORM_FLIPPED_270, {2, 3}, {1, 2}, {0, 0}},
}};

TEST(Transform, uprightPixelsMapToTheBuffer) {
    const Vector2D UPRIGHT = {3, 2};

    for (const auto& c : CASES) {
        SCOPED_TRACE(c.transform);

        EXPECT_EQ(Transform::transformedSize(UPRIGHT, c.transform), c.bufferSize);
        EXPECT_EQ(Transform::transformedSize(c.bufferSize, c.transform), UPRIGHT);
        EXPECT_EQ(Transform::uprightToBuffer({0, 0, 1, 1}, UPRIGHT, c.transform).pos(), c.topLeft);
        EXPECT_EQ(Transform::uprightToBuffer({2, 1, 1, 1}, UPRIGHT, c.transform).pos(), c.bottomRight);
        EXPECT_EQ(Transform::uprightToBuffer({0, 0, 3, 2}, UPRIGHT, c.transform), CBox({}, c.bufferSize));
    }
}

TEST(Transform, texcoordsMapToTheSamePixels) {
    for (const auto& c : CASES) {
        SCOPED_TRACE(c.transform);

        // centers of the top left and the bottom right pixel
        const auto COORDS = Transform::texcoordsToBuffer({1 / 6.F, 1 / 4.F, 5 / 6.F, 3 / 4.F, 0.5F, 0.5F, 0.5F, 0.5F}, c.transform);

        EXPECT_EQ((Vector2D{COORDS[0], COORDS[1]} * c.bufferSize).floor(), c.topLeft);
        EXPECT_EQ((Vector2D{COORDS[2], COORDS[3]} * c.bufferSize).floor(), c.bottomRight);
        EXPECT_FLOAT_EQ(COORDS[4], 0.5F);
        EXPECT_FLOAT_EQ(COORDS[5], 0.5F);
    }
}

TEST(Transform, unknownWaylandTransformsAreNormal) {
    EXPECT_EQ(Transform::fromWayland(7), HYPRUTILS_TRANSFORM_FLIPPED_270);
    EXPECT_EQ(Transform::fromWayland(8), HYPRUTILS_TRANSFORM_NORMAL);
}
