#pragma once

#include <hyprtoolkit/core/BackendServices.hpp>

#include <optional>
#include <string>
#include <vector>

namespace Hyprtoolkit::Clipboard {
    // text, in all the types it's known by
    std::vector<SClipboardOffer> textOffers(const std::string& text);

    // the first text there is
    std::optional<std::string> textOf(const std::vector<SClipboardOffer>& offers);
}
