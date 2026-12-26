#include "Clipboard.hpp"

#include "../core/InternalBackend.hpp"

#include <algorithm>
#include <array>

using namespace Hyprtoolkit;

constexpr std::array<std::string_view, 3> TEXT_MIME_TYPES = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING"};

std::vector<std::string>                  Clipboard::textMimeTypes() {
    return {TEXT_MIME_TYPES.begin(), TEXT_MIME_TYPES.end()};
}

bool Clipboard::isText(std::string_view mime) {
    return std::ranges::contains(TEXT_MIME_TYPES, mime);
}

std::optional<std::string> Clipboard::textMimeOf(const std::vector<std::string>& mimes) {
    const auto IT = std::ranges::find_if(TEXT_MIME_TYPES, [&mimes](const auto& type) { return std::ranges::contains(mimes, type); });
    if (IT == TEXT_MIME_TYPES.end())
        return std::nullopt;

    return std::string{*IT};
}

std::vector<SClipboardOffer> Clipboard::textOffers(const std::string& text) {
    std::vector<SClipboardOffer> offers;

    for (const auto& type : TEXT_MIME_TYPES) {
        offers.emplace_back(SClipboardOffer{.mimeType = std::string{type}, .data = {text.begin(), text.end()}});
    }

    return offers;
}

std::optional<std::string> Clipboard::textOf(const std::vector<SClipboardOffer>& offers) {
    const auto IT = std::ranges::find_if(offers, [](const auto& offer) { return isText(offer.mimeType); });
    if (IT == offers.end())
        return std::nullopt;

    return std::string{IT->data.begin(), IT->data.end()};
}

void Clipboard::deliver(FReceiveCallback&& fn, std::optional<std::string>&& data) {
    if (!g_backend) {
        fn(std::move(data));
        return;
    }

    g_backend->addIdle([fn = std::move(fn), data = std::move(data)]() mutable { fn(std::move(data)); });
}
