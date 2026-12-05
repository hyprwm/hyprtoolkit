#include "Transform.hpp"

#include <algorithm>

#include <hyprutils/memory/Casts.hpp>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;
using namespace Hyprutils::Memory;

eTransform Transform::fromWayland(uint32_t transform) {
    // the values are the same
    return transform <= HYPRUTILS_TRANSFORM_FLIPPED_270 ? sc<eTransform>(transform) : HYPRUTILS_TRANSFORM_NORMAL;
}

eTransform Transform::invert(eTransform transform) {
    switch (transform) {
        case HYPRUTILS_TRANSFORM_90: return HYPRUTILS_TRANSFORM_270;
        case HYPRUTILS_TRANSFORM_270: return HYPRUTILS_TRANSFORM_90;
        default: return transform; // the rest undo themselves
    }
}

Vector2D Transform::transformedSize(const Vector2D& size, eTransform transform) {
    return transform % 2 == 1 ? Vector2D{size.y, size.x} : size;
}

CBox Transform::uprightToBuffer(const CBox& box, const Vector2D& uprightSize, eTransform transform) {
    return box.copy().transform(invert(transform), uprightSize.x, uprightSize.y);
}

std::array<float, 8> Transform::texcoordsToBuffer(const std::array<float, 8>& texcoords, eTransform transform) {
    std::array<float, 8> result = {};

    for (size_t i = 0; i < texcoords.size(); i += 2) {
        const auto POS = uprightToBuffer({texcoords[i], texcoords[i + 1], 0, 0}, {1, 1}, transform);
        result[i]      = sc<float>(POS.x);
        result[i + 1]  = sc<float>(POS.y);
    }

    return result;
}

std::vector<uint8_t> Transform::pixelsToUpright(std::span<const uint8_t> pixels, const Vector2D& uprightSize, eTransform transform) {
    constexpr size_t BYTES_PER_PIXEL = 4;

    const size_t     WIDTH = uprightSize.x, HEIGHT = uprightSize.y;
    const int64_t    BUFFER_WIDTH = transformedSize(uprightSize, transform).x;

    const auto       INDEX_OF = [&](double x, double y) {
        const auto POS = uprightToBuffer({x, y, 1, 1}, uprightSize, transform);
        return (sc<int64_t>(POS.y) * BUFFER_WIDTH) + sc<int64_t>(POS.x);
    };

    // it's linear, so going one pixel in the image is always the same distance in the buffer
    const int64_t        ORIGIN = INDEX_OF(0, 0);
    const int64_t        STEP_X = INDEX_OF(1, 0) - ORIGIN;
    const int64_t        STEP_Y = INDEX_OF(0, 1) - ORIGIN;

    std::vector<uint8_t> result(WIDTH * HEIGHT * BYTES_PER_PIXEL);

    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            const int64_t SRC = ORIGIN + (sc<int64_t>(x) * STEP_X) + (sc<int64_t>(y) * STEP_Y);
            std::ranges::copy(pixels.subspan(SRC * BYTES_PER_PIXEL, BYTES_PER_PIXEL), result.begin() + (((y * WIDTH) + x) * BYTES_PER_PIXEL));
        }
    }

    return result;
}
