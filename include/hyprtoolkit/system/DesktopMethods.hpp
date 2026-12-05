#pragma once

#include <expected>
#include <string>
#include <string_view>

namespace Hyprtoolkit::DesktopMethods {
    // open a link in whatever the user has set for it
    std::expected<void, std::string> openLink(const std::string_view& sv);
};
