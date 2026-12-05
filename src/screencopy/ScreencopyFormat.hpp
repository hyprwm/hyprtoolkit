#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include <aquamarine/backend/Misc.hpp>

namespace Hyprtoolkit::Screencopy {
    // picks what to capture into, with only the modifiers that can be used. Nullopt if there is nothing suitable.
    std::optional<Aquamarine::SDRMFormat> pickFormat(const std::vector<Aquamarine::SDRMFormat>&                      offered,
                                                     const std::function<std::vector<uint64_t>(uint32_t drmFormat)>& importableModifiers);
}
