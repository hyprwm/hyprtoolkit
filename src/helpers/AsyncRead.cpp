#include "AsyncRead.hpp"

#include <array>
#include <cerrno>
#include <unistd.h>

#include <hyprutils/memory/Casts.hpp>

#include "Memory.hpp"
#include "../core/BackendContext.hpp"

using namespace Hyprtoolkit;

struct SAsyncRead {
    Hyprutils::OS::CFileDescriptor fd;
    std::string                    data;
    FAsyncReadCallback             fn;
};

static void readAvailable(const SP<SAsyncRead>& state) {
    std::array<char, 4096> buf{};

    for (;;) {
        const ssize_t N = read(state->fd.get(), buf.data(), buf.size());

        if (N > 0) {
            state->data.append(buf.data(), sc<size_t>(N));
            continue;
        }

        if (N == 0) {
            state->fn(std::move(state->data));
            return;
        }

        if (errno == EINTR)
            continue;

        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;

        state->fn(std::nullopt);
        return;
    }

    if (!g_backendServices || !g_backendServices->doOnReadable) {
        state->fn(std::nullopt);
        return;
    }

    // the loop closes what it's given once it fires, so it gets a copy
    g_backendServices->doOnReadable(state->fd.duplicate(), [state] { readAvailable(state); });
}

void Hyprtoolkit::readAsync(Hyprutils::OS::CFileDescriptor&& fd, FAsyncReadCallback&& fn) {
    readAvailable(makeShared<SAsyncRead>(SAsyncRead{.fd = std::move(fd), .fn = std::move(fn)}));
}
