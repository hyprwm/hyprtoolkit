#include "ScreencopyFormat.hpp"

#include <algorithm>
#include <array>

#include <drm_fourcc.h>

#include "../helpers/Format.hpp"

using namespace Hyprtoolkit;

// what can be read back as 8-bit rgba
static constexpr std::array<uint32_t, 8> SUPPORTED_FORMATS = {
    DRM_FORMAT_XRGB8888, DRM_FORMAT_XBGR8888, DRM_FORMAT_XRGB2101010, DRM_FORMAT_XBGR2101010,
    DRM_FORMAT_ARGB8888, DRM_FORMAT_ABGR8888, DRM_FORMAT_ARGB2101010, DRM_FORMAT_ABGR2101010,
};

std::optional<Aquamarine::SDRMFormat> Screencopy::pickFormat(const std::vector<Aquamarine::SDRMFormat>&                      offered,
                                                             const std::function<std::vector<uint64_t>(uint32_t drmFormat)>& importableModifiers) {
    std::optional<Aquamarine::SDRMFormat> fallback;

    for (const auto& format : offered) {
        if (!std::ranges::contains(SUPPORTED_FORMATS, format.drmFormat))
            continue;

        const auto             IMPORTABLE = importableModifiers(format.drmFormat);

        Aquamarine::SDRMFormat usable = {.drmFormat = format.drmFormat};
        std::ranges::copy_if(format.modifiers, std::back_inserter(usable.modifiers), [&IMPORTABLE](uint64_t mod) {
            // implicit: the driver sorts it out, and never lists it
            return mod == DRM_FORMAT_MOD_INVALID || std::ranges::contains(IMPORTABLE, mod);
        });

        if (usable.modifiers.empty())
            continue;

        // an output has nothing to be transparent over
        if (NFormatUtils::isFormatOpaque(format.drmFormat))
            return usable;

        if (!fallback)
            fallback = usable;
    }

    return fallback;
}
