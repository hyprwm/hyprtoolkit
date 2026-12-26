#pragma once

#include <hyprtoolkit/core/BackendServices.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Hyprtoolkit::Clipboard {
    using FReceiveCallback = std::function<void(std::optional<std::string>&&)>;

    // the types text is known by, most preferred first
    std::vector<std::string> textMimeTypes();

    bool                     isText(std::string_view mime);

    // the most preferred text type among these
    std::optional<std::string> textMimeOf(const std::vector<std::string>& mimes);

    // text, in all the types it's known by
    std::vector<SClipboardOffer> textOffers(const std::string& text);

    // the first text there is
    std::optional<std::string> textOf(const std::vector<SClipboardOffer>& offers);

    // calls fn on an idle, like reading it from anywhere else would
    void deliver(FReceiveCallback&& fn, std::optional<std::string>&& data);
}
