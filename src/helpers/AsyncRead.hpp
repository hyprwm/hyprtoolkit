#pragma once

#include <functional>
#include <optional>
#include <string>

#include <hyprutils/os/FileDescriptor.hpp>

namespace Hyprtoolkit {
    using FAsyncReadCallback = std::function<void(std::optional<std::string>&&)>;

    // reads a non-blocking fd on the loop until EOF, then calls fn with everything read, or std::nullopt on an error
    void readAsync(Hyprutils::OS::CFileDescriptor&& fd, FAsyncReadCallback&& fn);
}
