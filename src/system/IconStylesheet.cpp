#include "IconStylesheet.hpp"

#include <hyprtoolkit/palette/Palette.hpp>

#include <cmath>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

using namespace Hyprtoolkit;

static std::string toCSS(const CHyprColor& color) {
    return std::format("rgba({}, {}, {}, {})", std::lround(color.r * 255), std::lround(color.g * 255), std::lround(color.b * 255), color.a);
}

std::string Hyprtoolkit::iconStylesheet(const CPalette& palette) {
    const auto& COLORS = palette.m_colors;

    // Positive, Neutral and NegativeText have no equivalent in the palette, they keep the theme's colors
    const std::vector<std::pair<std::string_view, CHyprColor>> CLASSES = {
        {"Text", COLORS.text},
        {"ViewText", COLORS.text},
        {"ButtonText", COLORS.text},
        {"WindowText", COLORS.text},
        {"Background", COLORS.base},
        {"ViewBackground", COLORS.base},
        {"ButtonBackground", COLORS.base},
        {"WindowBackground", COLORS.base},
        {"Highlight", COLORS.accent},
        {"Accent", COLORS.accent},
        {"ViewFocus", COLORS.accent},
        {"ButtonFocus", COLORS.accent},
        {"ViewHover", COLORS.accent},
        {"ButtonHover", COLORS.accent},
        {"HighlightedText", COLORS.brightText},
    };

    std::string stylesheet;

    // it's a user stylesheet, which loses to the icon's own styles without !important
    for (const auto& [name, color] : CLASSES) {
        stylesheet += std::format(".ColorScheme-{} {{ color: {} !important; }}\n", name, toCSS(color));
    }

    return stylesheet;
}
