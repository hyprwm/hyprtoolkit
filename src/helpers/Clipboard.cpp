#include "Clipboard.hpp"

#include <algorithm>
#include <array>
#include <string_view>

using namespace Hyprtoolkit;

constexpr std::array<std::string_view, 3> TEXT_MIME_TYPES = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING"};

std::vector<SClipboardOffer>              Clipboard::textOffers(const std::string& text) {
    std::vector<SClipboardOffer> offers;

    for (const auto& type : TEXT_MIME_TYPES) {
        offers.emplace_back(SClipboardOffer{.mimeType = std::string{type}, .data = {text.begin(), text.end()}});
    }

    return offers;
}

std::optional<std::string> Clipboard::textOf(const std::vector<SClipboardOffer>& offers) {
    const auto IT = std::ranges::find_if(offers, [](const auto& offer) { return std::ranges::contains(TEXT_MIME_TYPES, offer.mimeType); });
    if (IT == offers.end())
        return std::nullopt;

    return std::string{IT->data.begin(), IT->data.end()};
}
