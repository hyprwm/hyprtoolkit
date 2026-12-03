#include <hyprtoolkit/core/DragAndDrop.hpp>

#include <charconv>
#include <ranges>
#include <string_view>

#include <hyprutils/memory/Casts.hpp>

using namespace Hyprtoolkit;
using namespace Hyprutils::Memory;

static std::optional<std::string> percentDecode(std::string_view in) {
    std::string out;
    out.reserve(in.size());

    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '%') {
            out += in[i];
            continue;
        }

        if (i + 2 >= in.size())
            return std::nullopt;

        uint8_t    value      = 0;
        const auto ESCAPE     = in.substr(i + 1, 2);
        const auto [END, ERR] = std::from_chars(ESCAPE.data(), ESCAPE.data() + ESCAPE.size(), value, 16);
        if (ERR != std::errc{} || END != ESCAPE.data() + ESCAPE.size())
            return std::nullopt;

        out += sc<char>(value);
        i += 2;
    }

    return out;
}

std::vector<std::string> Hyprtoolkit::filePathsFromUriList(const std::string& list) {
    constexpr std::string_view SCHEME    = "file://";
    constexpr std::string_view LOCALHOST = "localhost";

    std::vector<std::string>   paths;

    for (const auto& range : std::views::split(list, '\n')) {
        std::string_view line{range.begin(), range.end()};

        // lines should end with CRLF, not everyone does that
        if (line.ends_with('\r'))
            line.remove_suffix(1);

        if (line.empty() || line.starts_with('#') || !line.starts_with(SCHEME))
            continue;

        line.remove_prefix(SCHEME.size());

        // the host, nothing means this machine
        if (line.starts_with(LOCALHOST))
            line.remove_prefix(LOCALHOST.size());

        if (!line.starts_with('/'))
            continue;

        if (auto path = percentDecode(line); path)
            paths.emplace_back(std::move(*path));
    }

    return paths;
}
