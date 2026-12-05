#include <hyprtoolkit/core/Markup.hpp>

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
