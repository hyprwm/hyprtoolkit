#pragma once

#include <string>
#include <string_view>

namespace Hyprtoolkit::Markup {
    // Escape text so that it shows up as-is when used inside of markup.
    std::string escape(std::string_view text);

    // What escaped text stands for, e.g. the link in an <a href="">. Only the named entities and &#39;
    std::string unescape(std::string_view text);
}
