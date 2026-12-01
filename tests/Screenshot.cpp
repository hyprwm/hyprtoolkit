#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/core/Output.hpp>
#include <hyprtoolkit/core/Screencopy.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

#include <fstream>
#include <print>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer

static SP<IBackend>           backend;
static SP<IScreencopySession> session;
static SP<IWindow>            window;

static void                   save(const SP<IScreencopyFrame>& frame, const std::string& path) {
    const auto PIXELS = frame->readPixels();
    if (!PIXELS) {
        std::println("couldn't read the pixels");
        return;
    }

    std::ofstream file(path, std::ios::binary);
    file << std::format("P6\n{} {}\n255\n", PIXELS->size.x, PIXELS->size.y);
    for (size_t i = 0; i < PIXELS->data.size(); i += 4) {
        file.write(reinterpret_cast<const char*>(PIXELS->data.data() + i), 3);
    }

    std::println("saved to {}", path);
}

static void show(const SP<IScreencopyFrame>& frame, const std::string& path) {
    if (const auto DMABUF = frame->exportDMABUF())
        std::println("dmabuf: {}x{}, format 0x{:x}, modifier 0x{:x}, {} plane(s)", DMABUF->size.x, DMABUF->size.y, DMABUF->format, DMABUF->modifier, DMABUF->planes.size());

    window = CWindowBuilder::begin()->preferredSize({960, 600})->appTitle("Screenshot")->appClass("hyprtoolkit")->commence();

    auto layout = CColumnLayoutBuilder::begin()->commence();
    auto image  = CImageBuilder::begin()->screencopy(frame)->fitMode(IMAGE_FIT_MODE_CONTAIN)->commence();
    auto button = CButtonBuilder::begin()
                      ->label("Save")
                      ->onMainClick([frame, path](SP<CButtonElement>) { save(frame, path); })
                      ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                      ->commence();

    image->setGrow(true);

    layout->addChild(button);
    layout->addChild(image);

    window->m_rootElement->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{0.1F, 0.1F, 0.1F}; })->commence());
    window->m_rootElement->addChild(layout);
    window->m_events.closeRequest.listenStatic([] { backend->destroy(); });
    window->open();
}

int main(int argc, char** argv, char** envp) {
    const std::string PATH = argc > 1 ? argv[1] : "screenshot.ppm";

    backend = IBackend::create();
    if (!backend || backend->getOutputs().empty())
        return 1;

    auto created = backend->createScreencopySession(backend->getOutputs().front());
    if (!created) {
        std::println("screencopy is not supported");
        return 1;
    }

    session = *created;

    session->m_events.frame.listenStatic([PATH](SP<IScreencopyFrame> frame) {
        show(frame, PATH);
        session.reset();
    });
    session->m_events.failed.listenStatic([](eScreencopyError) {
        std::println("couldn't capture the output");
        backend->destroy();
    });
    session->m_events.stopped.listenStatic([] { backend->destroy(); });

    session->capture();

    backend->enterLoop();

    return 0;
}
