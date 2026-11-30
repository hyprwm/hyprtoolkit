#pragma once

#include <string>
#include <string_view>

namespace Hyprtoolkit::Markup {
    // Escape text so that it shows up as-is when used inside of markup.
    std::string escape(std::string_view text);
}
