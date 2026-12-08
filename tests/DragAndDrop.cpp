#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/core/DragAndDrop.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/WeakPtr.hpp>
#include <hyprutils/memory/Casts.hpp>

#include <algorithm>
#include <format>
#include <print>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer
#define WP CWeakPointer

static SP<IBackend> backend;

// how far the pointer has to move with the button down before it's a drag
constexpr double             DRAG_THRESHOLD = 8;

static SDragIcon makeDragIcon() {
    constexpr int SIZE   = 64;
    constexpr int RADIUS = 12;

    SDragIcon     icon{
        .pixels  = std::vector<uint8_t>(SIZE * SIZE * 4, 0),
        .size    = {SIZE, SIZE},
        .hotspot = {SIZE / 2.0, SIZE / 2.0},
    };

    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const int  DX     = std::max({RADIUS - x, x - (SIZE - 1 - RADIUS), 0});
            const int  DY     = std::max({RADIUS - y, y - (SIZE - 1 - RADIUS), 0});
            const bool INSIDE = DX * DX + DY * DY <= RADIUS * RADIUS;

            if (!INSIDE)
                continue;

            const size_t INDEX     = (sc<size_t>(y) * SIZE + x) * 4;
            icon.pixels[INDEX]     = 0xd0 * 4 / 5;
            icon.pixels[INDEX + 1] = 0x6f * 4 / 5;
            icon.pixels[INDEX + 2] = 0x2f * 4 / 5;
            icon.pixels[INDEX + 3] = 0xcc;
        }
    }

    return icon;
}

static SP<CRectangleElement> box(const std::string& label, SP<CTextElement>& text) {
    auto rect = CRectangleBuilder::begin()
                    ->color([] { return CHyprColor{0.15F, 0.15F, 0.18F}; })
                    ->borderColor([] { return CHyprColor{0.4F, 0.4F, 0.5F}; })
                    ->borderThickness(1)
                    ->rounding(8)
                    ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {0.5F, 1.F}})
                    ->commence();

    text = CTextBuilder::begin()->text(std::string{label})->color([] { return CHyprColor{0.9F, 0.9F, 0.9F}; })->commence();
    text->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    text->setPositionFlag(IElement::HT_POSITION_FLAG_CENTER, true);
    rect->addChild(text);

    return rect;
}

// drag the left box anywhere, e.g. into a text editor or onto the right box.
// drop text or files from other apps onto the right box.
int main(int argc, char** argv) {
    backend = IBackend::create();

    auto window = CWindowBuilder::begin()->preferredSize({600, 220})->appTitle("drag and drop test")->appClass("hyprtoolkit-dnd")->commence();

    auto row = CRowLayoutBuilder::begin()->gap(10)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    row->setMargin(10);
    window->m_rootElement->addChild(row);

    SP<CTextElement> sourceText, targetText;
    auto             source = box("drag me", sourceText);
    auto             target = box("drop here", targetText);
    row->addChild(source);
    row->addChild(target);

    // the source: starts a drag once the pointer moved far enough with the button down
    struct {
        std::optional<Vector2D> pressedAt;
        int                     drags = 0;
    } sourceState;

    source->setReceivesMouse(true);
    source->setMouseButton2([&sourceState](const Input::SMouseButtonEvent& e) {
        if (e.button == Input::MOUSE_BUTTON_LEFT)
            sourceState.pressedAt = e.down ? std::optional{e.local} : std::nullopt;
    });
    source->setMouseMove([&](const Vector2D& local) {
        if (!sourceState.pressedAt || local.distance(*sourceState.pressedAt) < DRAG_THRESHOLD)
            return;

        sourceState.pressedAt.reset();

        const auto N    = ++sourceState.drags;
        const auto DRAG = source->startDrag({
            .mimeTypes = {"text/plain;charset=utf-8", "text/plain", "text/uri-list"},
            .actions   = HT_DND_ACTION_COPY | HT_DND_ACTION_MOVE,
            .provider =
                [N](const std::string& mime) {
                    std::println("source: sending {}", mime);
                    return mime == "text/uri-list" ? std::string{"file:///tmp/hyprtoolkit%20dnd.txt\r\n"} : std::format("hello from drag #{}", N);
                },
            .icon = makeDragIcon(),
        });

        if (!DRAG) {
            std::println("source: couldn't start a drag");
            return;
        }

        sourceText->setText("dragging...");

        DRAG->m_events.targetChanged.listenStatic([](std::optional<std::string> mime) { std::println("source: target accepted {}", mime.value_or("nothing")); });
        DRAG->m_events.actionChanged.listenStatic([](eDndAction action) { std::println("source: action {}", sc<int>(action)); });
        DRAG->m_events.dropPerformed.listenStatic([] { std::println("source: dropped"); });
        DRAG->m_events.finished.listenStatic([sourceText](eDndAction action) {
            std::println("source: finished with action {}", sc<int>(action));
            sourceText->setText(action == HT_DND_ACTION_MOVE ? "moved away" : "drag me");
        });
        DRAG->m_events.cancelled.listenStatic([sourceText] {
            std::println("source: cancelled");
            sourceText->setText("drag me");
        });
    });

    // the target: prefers files, then text
    target->setReceivesDrops(true);

    const auto pickMime = [](const SP<IDragOffer>& offer) -> std::optional<std::string> {
        for (const auto& mime : {"text/uri-list", "text/plain;charset=utf-8", "text/plain"}) {
            if (std::ranges::contains(offer->mimeTypes(), mime))
                return mime;
        }

        return std::nullopt;
    };

    target->setDragEnter([targetText, pickMime](const SDragEvent& e) {
        std::println("target: enter, offered: {}", e.offer->mimeTypes());

        const auto MIME = pickMime(e.offer);
        e.offer->setActions(HT_DND_ACTION_COPY | HT_DND_ACTION_MOVE, HT_DND_ACTION_COPY);
        e.offer->accept(MIME);

        targetText->setText(MIME ? std::format("drop {}", *MIME) : "can't take that");
    });
    target->setDragLeave([targetText] {
        std::println("target: leave");
        targetText->setText("drop here");
    });
    target->setDrop([targetText, pickMime](const SDragEvent& e) {
        const auto MIME = pickMime(e.offer).value_or("");
        std::println("target: drop with action {}, reading {}", sc<int>(e.offer->action()), MIME);

        // keeping the offer in the callback keeps the drag alive until it's read
        e.offer->receive(MIME, [targetText, MIME, offer = e.offer](std::optional<std::string>&& data) {
            if (!data) {
                std::println("target: couldn't read the data");
                targetText->setText("drop here");
                return;
            }

            if (MIME == "text/uri-list") {
                const auto PATHS = filePathsFromUriList(*data);
                std::println("target: got files {}", PATHS);
                targetText->setText(std::format("{} file(s)", PATHS.size()));
                return;
            }

            std::println("target: got \"{}\"", *data);
            targetText->setText(*data);
        });
    });

    window->m_events.closeRequest.listenStatic([w = WP<IWindow>{window}] {
        w->close();
        backend->destroy();
    });

    window->open();
    backend->enterLoop();
    return 0;
}
