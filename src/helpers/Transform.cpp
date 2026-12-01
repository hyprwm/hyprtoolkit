#include "Transform.hpp"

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
