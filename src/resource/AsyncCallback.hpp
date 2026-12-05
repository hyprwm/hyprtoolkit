#pragma once

#include <functional>

#include <hyprgraphics/resource/resources/AsyncResource.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    // Calls fn on the main thread once the resource is finished. fn is also destroyed there.
    void onResourceFinished(const ASP<Hyprgraphics::IAsyncResource>& resource, std::function<void()>&& fn);
}
