#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/window/Window.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

using namespace Hyprtoolkit;
using namespace Hyprutils::Memory;

int main() {
    auto backend = IBackend::create();
    auto window  = CWindowBuilder::begin()->preferredSize({480, 480})->appTitle("Animated image")->appClass("hyprtoolkit-animated-image")->commence();

    auto background = CRectangleBuilder::begin()->color([] { return CHyprColor{0.1F, 0.1F, 0.1F, 1.F}; })->commence();
    window->m_rootElement->addChild(background);

    auto globe = CImageBuilder::begin() //
                     ->path(ASSETS_DIR "/globe.gif")
                     ->fitMode(IMAGE_FIT_MODE_CONTAIN)
                     ->commence();
    background->addChild(globe);

    window->open();
    backend->enterLoop();
    return 0;
}
