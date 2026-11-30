#include "InternalBackend.hpp"

#include "../helpers/Env.hpp"

#include <print>
#include <cstdio>

using namespace Hyprtoolkit;

IBackend::~IBackend() = default;
IBackend::IBackend()  = default;

ASP<CTimer> IBackend::addTimer(const TimerDuration& timeout, std::function<void()>&& fn) {
    return addTimer(timeout, [fn = std::move(fn)](ASP<CTimer>, void*) { fn(); }, nullptr);
}
