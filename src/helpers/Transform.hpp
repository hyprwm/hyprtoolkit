#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Misc.hpp>
#include <hyprutils/math/Vector2D.hpp>

// a transformed buffer is the upright image with the transform already applied to it, same as with wl_surface.set_buffer_transform
namespace Hyprtoolkit::Transform {
    Hyprutils::Math::eTransform fromWayland(uint32_t transform);
    Hyprutils::Math::eTransform invert(Hyprutils::Math::eTransform transform);

    // swaps the sides if the transform does. Works both ways.
    Hyprutils::Math::Vector2D transformedSize(const Hyprutils::Math::Vector2D& size, Hyprutils::Math::eTransform transform);

    // where a box of the upright image is in the buffer
    Hyprutils::Math::CBox uprightToBuffer(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& uprightSize, Hyprutils::Math::eTransform transform);

    // four texcoords of the upright image -> of the buffer
    std::array<float, 8> texcoordsToBuffer(const std::array<float, 8>& texcoords, Hyprutils::Math::eTransform transform);

    // 4 byte pixels of a buffer, without padding -> of the upright image
    std::vector<uint8_t> pixelsToUpright(std::span<const uint8_t> pixels, const Hyprutils::Math::Vector2D& uprightSize, Hyprutils::Math::eTransform transform);
}
