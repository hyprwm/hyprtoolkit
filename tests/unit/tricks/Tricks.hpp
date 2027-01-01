#pragma once

namespace Hyprtoolkit::Tests::Tricks {

    // doesn't make a backend but initializes needed stuff for elements to work
    void createBackendSupport();

    // puts running float animations at a part of their way, 1 ends them. Doesn't depend on the time, unlike a tick
    void advanceAnimations(float progress);
};