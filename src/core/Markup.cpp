#include <hyprtoolkit/core/Markup.hpp>

#include <algorithm>
#include <array>
#include <utility>

using namespace Hyprtoolkit;

std::string Markup::escape(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());

    for (const auto& c : text) {
        switch (c) {
            case '&': escaped += "&amp;"; break;
            case '<': escaped += "&lt;"; break;
            case '>': escaped += "&gt;"; break;
            case '"': escaped += "&quot;"; break;
            case '\'': escaped += "&apos;"; break;
            default: escaped += c; break;
        }
    }

    return escaped;
}

std::string Markup::unescape(std::string_view text) {
    constexpr std::array<std::pair<std::string_view, char>, 6> ENTITIES = {{
        {"&amp;", '&'},
        {"&lt;", '<'},
        {"&gt;", '>'},
        {"&quot;", '"'},
        {"&apos;", '\''},
        {"&#39;", '\''},
    }};

    std::string                                                unescaped;
    unescaped.reserve(text.size());

    for (size_t i = 0; i < text.size(); ++i) {
        const auto ENTITY = text[i] == '&' ? std::ranges::find_if(ENTITIES, [&](const auto& entity) { return text.substr(i).starts_with(entity.first); }) : ENTITIES.end();

        if (ENTITY == ENTITIES.end()) {
            unescaped += text[i];
            continue;
        }

        unescaped += ENTITY->second;
        i += ENTITY->first.size() - 1;
    }

    return unescaped;
}
