#include "AsyncCallback.hpp"

#include "../core/InternalBackend.hpp"

#include <utility>

using namespace Hyprtoolkit;

void Hyprtoolkit::onResourceFinished(const ASP<Hyprgraphics::IAsyncResource>& resource, std::function<void()>&& fn) {
    // finished is emitted on the worker thread, where fn can't even be copied:
    // it usually holds WPs, and their refcounts aren't atomic.
    const auto FN = makeAtomicShared<std::function<void()>>(std::move(fn));

    resource->m_events.finished.listenStatic([FN] {
        // the backend may have been torn down in the meantime
        if (!g_backend)
            return;

        g_backend->addIdle([FN] {
            // take it out, the last ref to the resource may be dropped by the worker
            const auto CALLBACK = std::exchange(*FN, nullptr);
            if (CALLBACK)
                CALLBACK();
        });
    });
}
