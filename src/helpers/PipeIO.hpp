#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <hyprutils/os/FileDescriptor.hpp>

namespace Hyprtoolkit {
    using FAsyncReadCallback = std::function<void(std::optional<std::string>&&)>;

    // reads a non-blocking fd on the loop until EOF, then calls fn with everything read, or std::nullopt on an error
    void readAsync(Hyprutils::OS::CFileDescriptor&& fd, FAsyncReadCallback&& fn);

    // writes everything, blocking. False if the reader went away first
    bool writeAll(int fd, std::string_view data);
}
