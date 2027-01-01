#include <gtest/gtest.h>

#include <format>

#include "core/BackendContext.hpp"
#include "core/InternalBackend.hpp"
#include "element/Element.hpp"
#include "hyprtoolkit/element/Textbox.hpp"
#include "hyprtoolkit/element/ScrollArea.hpp"
#include "hyprtoolkit/element/ColumnLayout.hpp"
#include "hyprtoolkit/element/Null.hpp"
#include "hyprtoolkit/element/RowLayout.hpp"
#include "hyprtoolkit/element/VirtualListView.hpp"
#include "window/EmbeddedSurface.hpp"

#include "../tricks/TestBackend.hpp"
#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

class CEmbeddedTestElement final : public IElement {
  public:
    static SP<CEmbeddedTestElement> create(bool always = false) {
        auto element        = makeShared<CEmbeddedTestElement>(always);
        element->impl->self = element;
        return element;
    }

    void paint() override {
        ;
    }

    Vector2D size() override {
        return impl->position.size();
    }

    bool alwaysGetMouseInput() override {
        return m_always;
    }

    explicit CEmbeddedTestElement(bool always = false) : m_always(always) {}

  private:
    bool m_always = false;
};

class CEmbeddedSurfaceTest : public testing::Test {
  protected:
    void SetUp() override {
        if (!g_backendServices) {
            g_backendServices   = makeUnique<SBackendServices>(makeDefaultBackendServices());
            m_installedServices = true;
        }

        m_surface = makeShared<CEmbeddedSurface>();
        m_surface->setSelf(m_surface, nullptr);
        m_surface->open();
    }

    void TearDown() override {
        m_surface->invalidate();
        m_surface.reset();
        if (m_installedServices)
            g_backendServices.reset();
    }

    SP<CEmbeddedSurface> m_surface;
    bool                 m_installedServices = false;
};

class CEmbeddedSurfaceBackendTest : public CEmbeddedSurfaceTest {
  protected:
    void SetUp() override {
        CEmbeddedSurfaceTest::SetUp();
        m_backend = makeShared<Tests::CTestBackend>();
        g_backend = m_backend;
    }

    void TearDown() override {
        CEmbeddedSurfaceTest::TearDown();
        g_backend.reset();
        m_backend.reset();
    }

    SP<Tests::CTestBackend> m_backend;
};

// Hovers A, moves onto the adjacent B, then moves within B. Returns the enter / leave log.
static std::vector<std::string> hoverAcross(SP<CEmbeddedSurface> surface, bool firstAlways, bool secondAlways) {
    // the elements outlive this function, so the log has to as well
    const auto log = makeShared<std::vector<std::string>>();

    const auto track = [&surface, &log](SP<CEmbeddedTestElement> el, const std::string& name, const CBox& box) {
        el->setReceivesMouse(true);
        el->setMouseEnter([log, name](const Vector2D&) { log->emplace_back(name + " enter"); });
        el->setMouseLeave([log, name] { log->emplace_back(name + " leave"); });
        el->reposition(box);
        surface->rootElement()->addChild(el);
    };

    track(CEmbeddedTestElement::create(firstAlways), "A", {10, 10, 20, 20});
    track(CEmbeddedTestElement::create(secondAlways), "B", {30, 10, 20, 20});

    surface->pointerEnter({15, 15});
    surface->pointerMotion({35, 15});
    surface->pointerMotion({40, 15});

    return *log;
}

TEST_F(CEmbeddedSurfaceTest, frameRequestsAreCoalesced) {
    int requests = 0;
    m_surface->IEmbeddedSurface::m_events.frameRequested.listenStatic([&requests] { requests++; });

    m_surface->resize({100, 50}, {200, 100}, 2.F);
    m_surface->damageEntire();

    EXPECT_EQ(requests, 1);
    EXPECT_EQ(m_surface->pixelSize(), Vector2D(200, 100));
    EXPECT_EQ(m_surface->scale(), 2.F);
}

TEST_F(CEmbeddedSurfaceTest, rootReflowPreservesConfiguredBounds) {
    const auto child = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    m_surface->rootElement()->addChild(child);

    for (const float scale : {1.F, 1.25F, 4.F / 3.F, 1.5F, 2.F}) {
        for (const auto size : {Vector2D{400, 260}, Vector2D{401, 259}, Vector2D{398, 261}}) {
            const auto pixels = (size * scale).floor();
            // Embedded hosts supply logical bounds explicitly; Wayland uses the drawable extent.
            for (const auto logical : {size, pixels / scale}) {
                SCOPED_TRACE(::testing::Message() << scale << ", " << logical.x << "x" << logical.y);
                m_surface->resize(logical, pixels, scale);
                EXPECT_EQ(child->size(), logical);

                for (int i = 0; i < 3; ++i) {
                    m_surface->rootElement()->forceReposition();
                    EXPECT_EQ(m_surface->rootElement()->size(), logical);
                    EXPECT_EQ(child->size(), logical);
                    if (logical != pixels / scale)
                        continue;
                    EXPECT_EQ((CBox{{}, child->size()}.scale(scale).round().size()), pixels);
                }
            }
        }
    }
}

TEST_F(CEmbeddedSurfaceTest, marginAndGrowChangesRelayout) {
    Tests::Tricks::createBackendSupport();

    const auto row   = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    const auto child = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence();
    row->addChild(child);
    m_surface->rootElement()->addChild(row);
    m_surface->resize({100, 50}, {100, 50}, 1.F);
    m_surface->onPreRender();
    EXPECT_EQ(child->impl->position, CBox(0, 20, 10, 10));

    child->setGrow(true, false);
    m_surface->onPreRender();
    EXPECT_EQ(child->impl->position, CBox(0, 20, 100, 10));

    row->setMargin(5);
    m_surface->onPreRender();
    EXPECT_EQ(child->impl->position, CBox(5, 20, 90, 10));
}

TEST_F(CEmbeddedSurfaceTest, insertChildOrdersChildren) {
    Tests::Tricks::createBackendSupport();

    const auto BOX    = [] { return CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence(); };
    const auto row    = CRowLayoutBuilder::begin()->commence();
    const auto first  = BOX();
    const auto second = BOX();
    const auto third  = BOX();
    m_surface->rootElement()->addChild(row);
    m_surface->resize({100, 10}, {100, 10}, 1.F);

    row->addChild(third);
    row->insertChild(first, 0);
    row->insertChild(second, 1);
    m_surface->onPreRender();
    EXPECT_EQ(first->impl->position.x, 0);
    EXPECT_EQ(second->impl->position.x, 10);
    EXPECT_EQ(third->impl->position.x, 20);
    EXPECT_EQ(second->impl->parent, SP<IElement>{row});
    EXPECT_EQ(second->impl->window, m_surface->m_self);

    // already in, so it moves
    row->insertChild(first, 100);
    m_surface->onPreRender();
    EXPECT_EQ(row->impl->children.size(), 3);
    EXPECT_EQ(second->impl->position.x, 0);
    EXPECT_EQ(third->impl->position.x, 10);
    EXPECT_EQ(first->impl->position.x, 20);
}

TEST_F(CEmbeddedSurfaceTest, elementsCanSetThePointerShape) {
    Tests::Tricks::createBackendSupport();

    ePointerShape shape = HT_POINTER_ARROW;
    m_surface->IEmbeddedSurface::m_events.cursorChanged.listenStatic([&shape](ePointerShape x) { shape = x; });

    const auto textbox = CTextboxBuilder::begin()->commence();
    SP<IElement>{textbox}->reposition({0, 0, 50, 50});
    m_surface->rootElement()->addChild(textbox);

    textbox->setPointerShape(HT_POINTER_NOT_ALLOWED);
    EXPECT_EQ(shape, HT_POINTER_ARROW);

    m_surface->pointerEnter({10, 10});
    EXPECT_EQ(shape, HT_POINTER_NOT_ALLOWED);

    // while hovered
    textbox->setPointerShape(HT_POINTER_WAIT);
    EXPECT_EQ(shape, HT_POINTER_WAIT);

    m_surface->pointerMotion({11, 11});
    EXPECT_EQ(shape, HT_POINTER_WAIT);

    textbox->setPointerShape(std::nullopt);
    EXPECT_EQ(shape, HT_POINTER_TEXT);

    m_surface->pointerMotion({60, 60});
    EXPECT_EQ(shape, HT_POINTER_ARROW);
}

TEST_F(CEmbeddedSurfaceTest, mouseButton2CountsClicks) {
    std::vector<uint32_t> counts;
    Vector2D              lastLocal;

    const auto            make = [&](const CBox& box) {
        const auto element = CEmbeddedTestElement::create();
        element->setReceivesMouse(true);
        element->setMouseButton2([&](const Input::SMouseButtonEvent& event) {
            lastLocal = event.local;
            if (event.down)
                counts.emplace_back(event.clickCount);
            else
                EXPECT_EQ(event.clickCount, counts.back());
        });
        element->reposition(box);
        m_surface->rootElement()->addChild(element);
        return element;
    };

    const auto first  = make({10, 10, 50, 20});
    const auto second = make({10, 30, 50, 20});

    const auto click = [this](Input::eMouseButton button = Input::MOUSE_BUTTON_LEFT) {
        m_surface->pointerButton(button, true);
        m_surface->pointerButton(button, false);
    };

    m_surface->pointerEnter({15, 28});
    click();
    EXPECT_EQ(lastLocal, Vector2D(5, 18));
    click();
    click();
    EXPECT_EQ(counts, (std::vector<uint32_t>{1, 2, 3}));

    // another button, too far away and another element all start over
    counts.clear();
    click(Input::MOUSE_BUTTON_RIGHT);
    m_surface->pointerMotion({30, 28});
    click(Input::MOUSE_BUTTON_RIGHT);
    m_surface->pointerMotion({30, 31});
    click(Input::MOUSE_BUTTON_RIGHT);
    EXPECT_EQ(counts, (std::vector<uint32_t>{1, 1, 1}));

    // and so does waiting
    counts.clear();
    m_surface->m_lastClick.time -= std::chrono::seconds(1);
    click(Input::MOUSE_BUTTON_RIGHT);
    EXPECT_EQ(counts, (std::vector<uint32_t>{1}));
}

TEST_F(CEmbeddedSurfaceTest, hiddenElementsGetNoInput) {
    Tests::Tricks::createBackendSupport();

    int        belowPresses = 0, abovePresses = 0;
    const auto below = CEmbeddedTestElement::create();
    below->setReceivesMouse(true);
    below->setMouseButton([&belowPresses](Input::eMouseButton, bool down) { belowPresses += down; });
    below->reposition({0, 0, 50, 50});

    // the parent is what gets hidden, the child is what takes the input
    const auto parent = CNullBuilder::begin()->commence();
    const auto above  = CEmbeddedTestElement::create();
    above->setReceivesMouse(true);
    above->setMouseButton([&abovePresses](Input::eMouseButton, bool down) { abovePresses += down; });
    above->reposition({0, 0, 50, 50});
    parent->addChild(above);

    m_surface->rootElement()->addChild(below);
    m_surface->rootElement()->addChild(parent);

    const auto click = [this] {
        m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
        m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, false);
    };

    m_surface->pointerEnter({10, 10});
    click();
    EXPECT_EQ(abovePresses, 1);

    // without the cursor moving
    parent->setVisible(false);
    click();
    EXPECT_EQ(abovePresses, 1);
    EXPECT_EQ(belowPresses, 1);

    parent->setVisible(true);
    m_surface->pointerMotion({11, 11});
    click();
    EXPECT_EQ(abovePresses, 2);
    EXPECT_EQ(belowPresses, 1);
}

TEST_F(CEmbeddedSurfaceTest, removedElementsGetNoClicks) {
    int        presses = 0;
    const auto element = CEmbeddedTestElement::create();
    element->setReceivesMouse(true);
    element->setMouseButton([&presses](Input::eMouseButton, bool down) { presses += down; });
    element->reposition({0, 0, 50, 50});
    m_surface->rootElement()->addChild(element);

    m_surface->pointerEnter({10, 10});
    m_surface->rootElement()->removeChild(element);
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);

    EXPECT_EQ(presses, 0);
}

TEST_F(CEmbeddedSurfaceTest, hiddenTextboxLosesFocus) {
    Tests::Tricks::createBackendSupport();

    const auto parent  = CNullBuilder::begin()->commence();
    const auto textbox = CTextboxBuilder::begin()->commence();
    parent->addChild(textbox);
    m_surface->rootElement()->addChild(parent);
    textbox->focus();

    parent->setVisible(false);
    m_surface->onPreRender();
    EXPECT_FALSE(m_surface->m_keyboardFocus);
}

TEST_F(CEmbeddedSurfaceTest, visibilityChangesRelayout) {
    Tests::Tricks::createBackendSupport();

    const auto BOX    = [] { return CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence(); };
    const auto row    = CRowLayoutBuilder::begin()->gap(2)->commence();
    const auto first  = BOX();
    const auto second = BOX();
    const auto third  = BOX();
    row->addChild(first);
    row->addChild(second);
    row->addChild(third);
    m_surface->rootElement()->addChild(row);
    m_surface->resize({100, 10}, {100, 10}, 1.F);
    m_surface->onPreRender();
    EXPECT_EQ(third->impl->position.x, 24);
    EXPECT_EQ(row->size(), Vector2D(34, 10));

    second->setVisible(false);
    m_surface->onPreRender();
    EXPECT_EQ(third->impl->position.x, 12);
    EXPECT_EQ(row->size(), Vector2D(22, 10));

    second->setVisible(true);
    m_surface->onPreRender();
    EXPECT_EQ(second->impl->position.x, 12);
    EXPECT_EQ(third->impl->position.x, 24);
}

TEST_F(CEmbeddedSurfaceBackendTest, scrollAreaReportsLayoutScrollingAfterwards) {
    Tests::Tricks::createBackendSupport();

    std::vector<double> scrolls;
    const auto          scroll  = CScrollAreaBuilder::begin()
                                      ->scrollY(true)
                                      ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})
                                      ->onScrolled([&scrolls](SP<CScrollAreaElement>, const Vector2D& pos) { scrolls.emplace_back(pos.y); })
                                      ->commence();
    const auto          content = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 500}})->commence();
    scroll->addChild(content);
    m_surface->rootElement()->addChild(scroll);
    m_surface->resize({100, 100}, {100, 100}, 1.F);

    scroll->ensureVisible(CBox{0, 150, 10, 50});
    m_surface->onPreRender();
    EXPECT_FLOAT_EQ(scroll->getCurrentScroll().y, 100.F);
    EXPECT_TRUE(scrolls.empty());

    m_backend->runIdles();
    EXPECT_EQ(scrolls, std::vector<double>{100});

    // the content got too short for where we are
    content->rebuild()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 150}})->commence();
    m_surface->onPreRender();
    m_backend->runIdles();
    EXPECT_EQ(scrolls, (std::vector<double>{100, 50}));
}

TEST_F(CEmbeddedSurfaceTest, scrollAreaInsertsIntoItsContent) {
    Tests::Tricks::createBackendSupport();

    const auto scroll = CScrollAreaBuilder::begin()->scrollY(true)->commence();
    const auto first  = CNullBuilder::begin()->commence();
    const auto second = CNullBuilder::begin()->commence();

    scroll->addChild(second);
    scroll->insertChild(first, 0);

    EXPECT_EQ(first->impl->parent, second->impl->parent);
    EXPECT_EQ(first->impl->parent->impl->children, (std::vector<SP<IElement>>{first, second}));
}

TEST_F(CEmbeddedSurfaceTest, mouseInputCanBeDisabled) {
    const auto element = CEmbeddedTestElement::create();
    int        moves   = 0;
    element->setMouseMove([&moves](const Vector2D&) { ++moves; });

    element->setReceivesMouse(true);
    element->impl->m_externalEvents.mouseMove.emit({1, 1});
    EXPECT_EQ(moves, 1);
    EXPECT_TRUE(element->acceptsMouseInput());

    element->setReceivesMouse(false);
    element->impl->m_externalEvents.mouseMove.emit({2, 2});
    EXPECT_EQ(moves, 1);
    EXPECT_FALSE(element->acceptsMouseInput());
}

TEST_F(CEmbeddedSurfaceTest, mouseAxisPreservesDelta) {
    const auto        element  = CEmbeddedTestElement::create();
    float             received = 0.F;
    Input::SAxisEvent receivedEvent;
    element->setReceivesMouse(true);
    element->setMouseAxis([&received](Input::eAxisAxis axis, float delta) {
        EXPECT_EQ(axis, Input::AXIS_AXIS_VERTICAL);
        received = delta;
    });
    element->setMouseAxis2([&receivedEvent](const Input::SAxisEvent& e) { receivedEvent = e; });

    element->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = -2.75F, .value120 = -30, .source = Input::AXIS_SOURCE_WHEEL});

    EXPECT_FLOAT_EQ(received, -2.75F);
    EXPECT_FLOAT_EQ(receivedEvent.delta, -2.75F);
    EXPECT_EQ(receivedEvent.value120, -30);
    EXPECT_EQ(receivedEvent.source, Input::AXIS_SOURCE_WHEEL);
}

TEST_F(CEmbeddedSurfaceTest, axisStopsArentSentToUsers) {
    const auto element = CEmbeddedTestElement::create();
    int        axes    = 0;
    element->setReceivesMouse(true);
    element->setMouseAxis([&axes](Input::eAxisAxis, float) { ++axes; });
    element->setMouseAxis2([&axes](const Input::SAxisEvent&) { ++axes; });

    element->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .source = Input::AXIS_SOURCE_FINGER, .stop = true});

    EXPECT_EQ(axes, 0);
}

TEST_F(CEmbeddedSurfaceTest, axisEventsKeepTheirSource) {
    Tests::Tricks::createBackendSupport();

    const auto scroll  = CScrollAreaBuilder::begin()->scrollY(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    const auto content = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 500}})->commence();
    scroll->addChild(content);
    m_surface->rootElement()->addChild(scroll);
    m_surface->resize({100, 100}, {100, 100}, 1.F);
    m_surface->pointerEnter({50, 50});

    m_surface->pointerAxis(Input::AXIS_AXIS_VERTICAL, 10.F);
    EXPECT_FLOAT_EQ(scroll->getCurrentScroll().y, 10.F);

    m_surface->pointerAxis({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 10.F, .value120 = 120, .source = Input::AXIS_SOURCE_WHEEL});
    EXPECT_FLOAT_EQ(scroll->getCurrentScroll().y, 50.F);
}

TEST_F(CEmbeddedSurfaceTest, alwaysHoveredElementReceivesPointerEventsOnce) {
    const auto element = CEmbeddedTestElement::create(true);
    int        moves = 0, buttons = 0, axes = 0;
    element->setReceivesMouse(true);
    element->setMouseMove([&moves](const Vector2D&) { ++moves; });
    element->setMouseButton([&buttons](Input::eMouseButton, bool) { ++buttons; });
    element->setMouseAxis([&axes](Input::eAxisAxis, float) { ++axes; });
    element->reposition({10, 10, 20, 20});
    m_surface->rootElement()->addChild(element);

    m_surface->pointerEnter({15, 15});
    m_surface->pointerMotion({16, 16});
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
    m_surface->pointerAxis(Input::AXIS_AXIS_VERTICAL, 1.F);

    EXPECT_EQ(moves, 2);
    EXPECT_EQ(buttons, 1);
    EXPECT_EQ(axes, 1);
}

// a row stays hovered while its buttons are, so they don't go away when they're reached for
TEST_F(CEmbeddedSurfaceTest, staysHoveredOverWhatsInIt) {
    std::vector<std::string> events;

    const auto               row    = CNullBuilder::begin()->commence();
    const auto               button = CNullBuilder::begin()->commence();
    row->setReceivesMouse(true);
    row->setAlwaysGetMouseInput(true);
    button->setReceivesMouse(true);
    row->setMouseEnter([&events](const Vector2D&) { events.emplace_back("row enter"); });
    row->setMouseLeave([&events] { events.emplace_back("row leave"); });
    button->setMouseEnter([&events](const Vector2D&) { events.emplace_back("button enter"); });
    button->setMouseLeave([&events] { events.emplace_back("button leave"); });

    row->addChild(button);
    m_surface->rootElement()->addChild(row);
    SP<IElement>{row}->reposition({0, 0, 100, 40});
    SP<IElement>{button}->reposition({70, 10, 20, 20});

    m_surface->pointerEnter({10, 20});
    m_surface->pointerMotion({80, 20});
    m_surface->pointerMotion({50, 20});
    m_surface->pointerLeave();

    EXPECT_EQ(events, (std::vector<std::string>{"row enter", "button enter", "button leave", "row leave"}));
}

// what's over everything is drawn after the rest, however deep the rest goes
TEST(Element, overlaysAreStackedLast) {
    const auto root  = CNullBuilder::begin()->commence();
    const auto a     = CNullBuilder::begin()->commence();
    const auto a1    = CNullBuilder::begin()->commence();
    const auto a11   = CNullBuilder::begin()->commence();
    const auto over  = CNullBuilder::begin()->commence();
    const auto over1 = CNullBuilder::begin()->commence();
    over->setOverlay(true);

    root->addChild(over);
    root->addChild(a);
    a->addChild(a1);
    a1->addChild(a11);
    over->addChild(over1);

    std::vector<SP<IElement>> order;
    root->impl->stackingOrder([&order](SP<IElement> e) { order.emplace_back(e); });

    EXPECT_EQ(order, (std::vector<SP<IElement>>{root, a, a1, a11, over, over1}));
}

// and it gets the mouse before what's under it, however deep that is
TEST_F(CEmbeddedSurfaceTest, overlaysGetTheMouseFirst) {
    std::vector<std::string> events;

    const auto               deep    = CNullBuilder::begin()->commence();
    const auto               deeper  = CNullBuilder::begin()->commence();
    const auto               overlay = CNullBuilder::begin()->commence();
    deeper->setReceivesMouse(true);
    overlay->setReceivesMouse(true);
    overlay->setOverlay(true);
    deeper->setMouseEnter([&events](const Vector2D&) { events.emplace_back("deeper"); });
    overlay->setMouseEnter([&events](const Vector2D&) { events.emplace_back("overlay"); });

    deep->addChild(deeper);
    m_surface->rootElement()->addChild(deep);
    m_surface->rootElement()->addChild(overlay);
    SP<IElement>{deep}->reposition({0, 0, 100, 100});
    SP<IElement>{deeper}->reposition({0, 0, 100, 100});
    SP<IElement>{overlay}->reposition({0, 0, 100, 100});

    m_surface->pointerEnter({50, 50});
    EXPECT_EQ(events, (std::vector<std::string>{"overlay"}));
}

// like a hovered row's buttons floating over the row above: that one isn't hovered, the one they're in stays
TEST_F(CEmbeddedSurfaceTest, overlaysKeepWhatTheyreInHovered) {
    std::vector<std::string> events;

    const auto               above   = CNullBuilder::begin()->commence();
    const auto               row     = CNullBuilder::begin()->commence();
    const auto               buttons = CNullBuilder::begin()->commence();
    for (const auto& [element, name] : {std::pair{above, "above"}, std::pair{row, "row"}, std::pair{buttons, "buttons"}}) {
        element->setReceivesMouse(true);
        element->setMouseEnter([&events, name](const Vector2D&) { events.emplace_back(std::format("{} enter", name)); });
        element->setMouseLeave([&events, name] { events.emplace_back(std::format("{} leave", name)); });
    }
    above->setAlwaysGetMouseInput(true);
    row->setAlwaysGetMouseInput(true);
    buttons->setOverlay(true);

    row->addChild(buttons);
    m_surface->rootElement()->addChild(above);
    m_surface->rootElement()->addChild(row);
    SP<IElement>{above}->reposition({0, 0, 100, 50});
    SP<IElement>{row}->reposition({0, 50, 100, 50});
    SP<IElement>{buttons}->reposition({50, 35, 40, 30});

    m_surface->pointerEnter({20, 70});
    m_surface->pointerMotion({60, 40});
    EXPECT_EQ(events, (std::vector<std::string>{"row enter", "buttons enter"}));

    // while what's told is still there
    m_surface->pointerLeave();
}

TEST_F(CEmbeddedSurfaceTest, hoverLeavesBeforeEntering) {
    EXPECT_EQ(hoverAcross(m_surface, false, false), (std::vector<std::string>{"A enter", "A leave", "B enter"}));
}

TEST_F(CEmbeddedSurfaceTest, alwaysHoverLeavesBeforeEntering) {
    for (const auto& [firstAlways, secondAlways] : {std::pair{true, false}, std::pair{false, true}, std::pair{true, true}}) {
        SCOPED_TRACE(::testing::Message() << "A always: " << firstAlways << ", B always: " << secondAlways);

        // start every combination from a clean, unhovered surface
        m_surface->pointerLeave();
        m_surface->rootElement()->clearChildren();

        EXPECT_EQ(hoverAcross(m_surface, firstAlways, secondAlways), (std::vector<std::string>{"A enter", "A leave", "B enter"}));
    }
}

TEST_F(CEmbeddedSurfaceTest, hoverFollowsContentMovingUnderStillCursor) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({100, 100}, {100, 100}, 1.F);

    std::vector<std::string> log;

    const auto               scroll = CScrollAreaBuilder::begin()->scrollY(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    const auto               column = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    scroll->addChild(column);
    m_surface->rootElement()->addChild(scroll);

    for (const auto& name : {"A", "B", "C"}) {
        const auto row = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 50}})->commence();
        row->setReceivesMouse(true);
        row->setMouseEnter([&log, name](const Vector2D&) { log.emplace_back(std::string{name} + " enter"); });
        row->setMouseLeave([&log, name] { log.emplace_back(std::string{name} + " leave"); });
        column->addChild(row);
    }

    m_surface->onPreRender();
    m_surface->pointerEnter({50, 25});

    // without the cursor moving
    scroll->setScroll({0, 50});
    m_surface->onPreRender();
    EXPECT_EQ(log, (std::vector<std::string>{"A enter", "A leave", "B enter"}));

    // nothing is hovered once it's gone
    log.clear();
    m_surface->pointerLeave();
    scroll->setScroll({0, 0});
    m_surface->onPreRender();
    EXPECT_EQ(log, (std::vector<std::string>{"B leave"}));
}

TEST_F(CEmbeddedSurfaceTest, leavingWithAButtonHeldDoesNotLockHover) {
    std::vector<std::string> log;

    const auto               first  = CEmbeddedTestElement::create();
    const auto               second = CEmbeddedTestElement::create();
    first->setReceivesMouse(true);
    second->setReceivesMouse(true);
    first->setMouseButton([&log](Input::eMouseButton, bool down) { log.emplace_back(down ? "first down" : "first up"); });
    second->setMouseButton([&log](Input::eMouseButton, bool down) { log.emplace_back(down ? "second down" : "second up"); });
    first->reposition({10, 10, 20, 20});
    second->reposition({50, 10, 20, 20});
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);

    // the release goes elsewhere, e.g. to a drag
    m_surface->pointerEnter({15, 15});
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
    m_surface->pointerLeave();

    m_surface->pointerEnter({15, 15});
    m_surface->pointerMotion({55, 15});
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, false);

    EXPECT_EQ(log, (std::vector<std::string>{"first down", "second down", "second up"}));
}

TEST_F(CEmbeddedSurfaceTest, windowSeesMouseButtonsWhateverIsHovered) {
    using SButton = std::pair<Input::eMouseButton, bool>;

    std::vector<SButton> windowButtons;
    m_surface->IWindow::m_events.mouseButton.listenStatic([&windowButtons](Input::eMouseButton button, bool down) { windowButtons.emplace_back(button, down); });

    int        elementButtons = 0;
    const auto element        = CEmbeddedTestElement::create();
    element->setReceivesMouse(true);
    element->setMouseButton([&elementButtons](Input::eMouseButton, bool) { ++elementButtons; });
    element->reposition({10, 10, 20, 20});
    m_surface->rootElement()->addChild(element);

    // nothing under the cursor
    m_surface->pointerEnter({50, 50});
    m_surface->pointerButton(Input::MOUSE_BUTTON_BACK, true);
    m_surface->pointerButton(Input::MOUSE_BUTTON_BACK, false);

    // over an element, which still gets it as well
    m_surface->pointerMotion({15, 15});
    m_surface->pointerButton(Input::MOUSE_BUTTON_FORWARD, true);

    EXPECT_EQ(windowButtons, (std::vector<SButton>{{Input::MOUSE_BUTTON_BACK, true}, {Input::MOUSE_BUTTON_BACK, false}, {Input::MOUSE_BUTTON_FORWARD, true}}));
    EXPECT_EQ(elementButtons, 1);
}

TEST_F(CEmbeddedSurfaceBackendTest, tooltipComesFromParentOfHoveredElement) {
    const auto parent = CEmbeddedTestElement::create();
    const auto child  = CEmbeddedTestElement::create();
    parent->setTooltip("parent tooltip");
    child->setReceivesMouse(true);
    parent->reposition({10, 10, 40, 40});
    child->reposition({20, 20, 20, 20});
    parent->addChild(child);
    m_surface->rootElement()->addChild(parent);

    m_surface->pointerEnter({25, 25});

    ASSERT_TRUE(m_surface->m_mainHoverElement);
    EXPECT_EQ(m_surface->m_mainHoverElement->m_el.lock().get(), child.get());
    EXPECT_EQ(m_surface->m_tooltip.hoverElement.lock().get(), parent.get());
    EXPECT_TRUE(m_surface->m_tooltip.hoverTooltipTimer);

    m_surface->pointerLeave();

    EXPECT_FALSE(m_surface->m_tooltip.hoverElement);
    EXPECT_FALSE(m_surface->m_tooltip.hoverTooltipTimer);
}

TEST_F(CEmbeddedSurfaceBackendTest, tooltipDoesNotCaptureMouseInput) {
    std::vector<std::string> log;

    const auto               parent = CEmbeddedTestElement::create();
    const auto               child  = CEmbeddedTestElement::create();
    parent->setReceivesMouse(true);
    parent->setMouseEnter([&log](const Vector2D&) { log.emplace_back("enter"); });
    parent->setMouseButton([&log](Input::eMouseButton, bool down) { log.emplace_back(down ? "down" : "up"); });
    child->setTooltip("child tooltip");
    parent->reposition({10, 10, 40, 40});
    child->reposition({20, 20, 20, 20});
    parent->addChild(child);
    m_surface->rootElement()->addChild(parent);

    m_surface->pointerEnter({25, 25});
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
    m_surface->pointerButton(Input::MOUSE_BUTTON_LEFT, false);

    EXPECT_EQ(log, (std::vector<std::string>{"enter", "down", "up"}));
    EXPECT_EQ(m_surface->m_tooltip.hoverElement.lock().get(), child.get());
}

TEST_F(CEmbeddedSurfaceTest, textboxFocusCanBeCleared) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->commence();
    m_surface->rootElement()->addChild(textbox);

    textbox->focus();
    EXPECT_EQ(m_surface->m_keyboardFocus.lock().get(), textbox.get());

    textbox->focus(false);
    EXPECT_FALSE(m_surface->m_keyboardFocus);
}

TEST_F(CEmbeddedSurfaceTest, clearingTextboxFocusDoesNotAffectAnotherTextbox) {
    Tests::Tricks::createBackendSupport();

    const auto first  = CTextboxBuilder::begin()->commence();
    const auto second = CTextboxBuilder::begin()->commence();
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);

    second->focus();
    first->focus(false);
    EXPECT_EQ(m_surface->m_keyboardFocus.lock().get(), second.get());

    second->focus();
    EXPECT_EQ(m_surface->m_keyboardFocus.lock().get(), second.get());
}

TEST_F(CEmbeddedSurfaceTest, textboxKnowsWhetherItIsFocused) {
    Tests::Tricks::createBackendSupport();

    const auto first  = CTextboxBuilder::begin()->commence();
    const auto second = CTextboxBuilder::begin()->commence();
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);
    EXPECT_FALSE(first->focused());

    first->focus();
    EXPECT_TRUE(first->focused());
    EXPECT_FALSE(second->focused());

    second->focus();
    EXPECT_FALSE(first->focused());
    EXPECT_TRUE(second->focused());

    second->focus(false);
    EXPECT_FALSE(second->focused());
}

TEST_F(CEmbeddedSurfaceTest, removedTextboxLosesFocus) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->commence();
    m_surface->rootElement()->addChild(textbox);
    textbox->focus();

    // only moved around
    m_surface->rootElement()->clearChildren();
    m_surface->rootElement()->addChild(textbox);
    m_surface->onPreRender();
    EXPECT_TRUE(textbox->focused());

    m_surface->rootElement()->removeChild(textbox);
    m_surface->onPreRender();
    EXPECT_FALSE(m_surface->m_keyboardFocus);

    m_surface->rootElement()->addChild(textbox);
    EXPECT_FALSE(textbox->focused());
}

TEST_F(CEmbeddedSurfaceTest, textboxReportsFocusChanges) {
    Tests::Tricks::createBackendSupport();

    std::vector<std::string> log;
    const auto               make = [&log](const std::string& name) {
        return CTextboxBuilder::begin()->onFocusChanged([&log, name](SP<CTextboxElement>, bool focused) { log.emplace_back(name + (focused ? " in" : " out")); })->commence();
    };

    const auto first  = make("first");
    const auto second = make("second");
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);

    first->focus();
    first->focus();
    second->focus();
    second->focus(false);

    EXPECT_EQ(log, (std::vector<std::string>{"first in", "first out", "second in", "second out"}));
}

TEST_F(CEmbeddedSurfaceTest, keyFilterConsumesKeys) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->commence();
    m_surface->rootElement()->addChild(textbox);
    textbox->focus();

    std::string seen;
    m_surface->IWindow::m_events.keyboardKey.listenStatic([&seen](Input::SKeyboardKeyEvent e) { seen += e.utf8; });

    const auto type = [this](const std::string& utf8) { m_surface->keyboardKey(Input::SKeyboardKeyEvent{.utf8 = utf8}); };

    m_surface->setKeyFilter([](const Input::SKeyboardKeyEvent& e) { return e.utf8 == "b"; });
    type("a");
    type("b");
    type("c");
    EXPECT_EQ(seen, "ac");
    EXPECT_EQ(textbox->currentText(), "ac");

    m_surface->setKeyFilter(nullptr);
    type("b");
    EXPECT_EQ(textbox->currentText(), "acb");
}

class CRecordingTextInput final : public ITextInput {
  public:
    void activate(EmbeddedSurfaceID surface, const CBox& cursorBox, const std::string& surroundingText, size_t cursor) override {
        ++m_activations;
    }

    void deactivate(EmbeddedSurfaceID surface) override {
        ;
    }

    size_t m_activations = 0;
};

TEST_F(CEmbeddedSurfaceTest, onlyFocusedTextboxActivatesIM) {
    Tests::Tricks::createBackendSupport();

    const auto im                = makeShared<CRecordingTextInput>();
    g_backendServices->textInput = im;

    const auto textbox = CTextboxBuilder::begin()->defaultText("abc")->commence();
    m_surface->rootElement()->addChild(textbox);

    textbox->setText("def");
    EXPECT_EQ(im->m_activations, 0);

    textbox->focus();
    EXPECT_GT(im->m_activations, 0);

    const auto ACTIVATIONS = im->m_activations;
    textbox->setText("ghi");
    EXPECT_GT(im->m_activations, ACTIVATIONS);
}

TEST_F(CEmbeddedSurfaceTest, textboxCallbackWaitsForIMCommit) {
    Tests::Tricks::createBackendSupport();

    size_t      edits = 0;
    std::string editedText;
    const auto  textbox = CTextboxBuilder::begin()
                              ->onTextEdited([&](SP<CTextboxElement>, const std::string& text) {
                                 ++edits;
                                 editedText = text;
                              })
                              ->commence();
    m_surface->rootElement()->addChild(textbox);
    textbox->focus();

    m_surface->imCommit("é");
    EXPECT_EQ(edits, 0);

    m_surface->imApply();
    EXPECT_EQ(edits, 1);
    EXPECT_EQ(editedText, "é");
}

TEST_F(CEmbeddedSurfaceTest, touchIsCapturedByInitialTarget) {
    const auto element = CEmbeddedTestElement::create();
    element->setReceivesTouch(true);
    element->reposition({10, 10, 20, 20});
    m_surface->rootElement()->addChild(element);

    std::vector<Input::STouchEvent> motions;
    element->setTouchMotion([&motions](const Input::STouchEvent& event) { motions.emplace_back(event); });

    m_surface->touchDown(7, {15, 15}, 10);
    m_surface->touchMotion(7, {80, 40}, 20);
    m_surface->touchUp(7, 30);

    ASSERT_EQ(motions.size(), 1);
    EXPECT_EQ(motions.front().id, 7);
    EXPECT_EQ(motions.front().local, Vector2D(70, 30));
    EXPECT_EQ(motions.front().timeMs, 20);
}

TEST_F(CEmbeddedSurfaceTest, touchHandlersCanCloseTheSurface) {
    const auto element = CEmbeddedTestElement::create();
    element->setReceivesTouch(true);
    m_surface->rootElement()->addChild(element);
    element->impl->position = {10, 10, 50, 50};

    int ups = 0, cancels = 0;
    element->setTouchUp([&](const Input::STouchEvent&) {
        ++ups;
        m_surface->close();
    });
    element->setTouchCancel([&](const Input::STouchEvent&) {
        ++cancels;
        m_surface->close();
    });

    m_surface->touchDown(1, {15, 15}, 10);
    m_surface->touchUp(1, 20);
    EXPECT_EQ(ups, 1);

    m_surface->open();
    m_surface->touchDown(2, {15, 15}, 30);
    m_surface->touchCancel(2, 40);
    EXPECT_EQ(cancels, 1);
}

TEST_F(CEmbeddedSurfaceTest, cancelledPrimaryTouchDoesNotClick) {
    const auto element = CEmbeddedTestElement::create();
    element->setReceivesMouse(true);
    element->reposition({10, 10, 20, 20});
    m_surface->rootElement()->addChild(element);

    int buttons = 0;
    int leaves  = 0;
    element->setMouseButton([&buttons](Input::eMouseButton button, bool pressed) { buttons++; });
    element->setMouseLeave([&leaves] { leaves++; });

    m_surface->touchDown(4, {15, 15}, 10);
    m_surface->touchCancel(4, 20);

    EXPECT_EQ(buttons, 0);
    EXPECT_EQ(leaves, 1);
}

TEST_F(CEmbeddedSurfaceTest, primaryTouchTapKeepsInitialPointerTarget) {
    const auto first  = CEmbeddedTestElement::create();
    const auto second = CEmbeddedTestElement::create();
    first->setReceivesMouse(true);
    second->setReceivesMouse(true);
    first->reposition({10, 10, 20, 20});
    second->reposition({50, 10, 20, 20});
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);

    int firstButtons  = 0;
    int secondButtons = 0;
    first->setMouseButton([&firstButtons](Input::eMouseButton button, bool pressed) { firstButtons++; });
    second->setMouseButton([&secondButtons](Input::eMouseButton button, bool pressed) { secondButtons++; });

    m_surface->touchDown(4, {15, 15}, 10);
    m_surface->touchMotion(4, {55, 15}, 20);
    m_surface->touchUp(4, 30);

    EXPECT_EQ(firstButtons, 2);
    EXPECT_EQ(secondButtons, 0);
}

TEST_F(CEmbeddedSurfaceTest, invalidatedSurfaceIgnoresHostCalls) {
    m_surface->invalidate();

    m_surface->resize({100, 50}, {200, 100}, 2.F);
    m_surface->pointerMotion({10, 10});
    m_surface->keyboardKey({});
    m_surface->touchDown(1, {10, 10}, 0);

    EXPECT_EQ(m_surface->pixelSize(), Vector2D{});
}

TEST_F(CEmbeddedSurfaceTest, repositionScheduledDuringPreRenderIsKept) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({200, 100}, {200, 100}, 1.F);

    const auto fixed = [] { return CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 100}})->commence(); };

    auto       scheduler       = fixed();
    auto       schedulerHolder = fixed();
    schedulerHolder->addChild(scheduler);
    m_surface->rootElement()->addChild(schedulerHolder);

    auto leaf       = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence();
    auto leafHolder = fixed();
    leafHolder->addChild(leaf);
    m_surface->rootElement()->addChild(leafHolder);

    m_surface->onPreRender();
    m_surface->onPreRender();

    scheduler->setRepositioned([this, &scheduler] { m_surface->scheduleReposition(scheduler); });

    m_surface->m_needsReposition.clear();
    m_surface->m_needsReposition.shrink_to_fit();
    m_surface->m_needsReposition.reserve(2);
    m_surface->scheduleReposition(scheduler);
    m_surface->scheduleReposition(leaf);
    ASSERT_EQ(m_surface->m_needsReposition.size(), m_surface->m_needsReposition.capacity());

    m_surface->onPreRender();

    EXPECT_FALSE(m_surface->m_needsReposition.empty());
}

TEST_F(CEmbeddedSurfaceTest, repositionsAreCoalesced) {
    const auto first  = CEmbeddedTestElement::create();
    const auto second = CEmbeddedTestElement::create();
    m_surface->rootElement()->addChild(first);
    m_surface->rootElement()->addChild(second);

    m_surface->m_needsReposition.clear();

    // nothing drains these until the next render, which might be a long time away
    for (size_t i = 0; i < 100; ++i) {
        m_surface->scheduleReposition(first);
        m_surface->scheduleReposition(second);
    }

    EXPECT_EQ(m_surface->m_needsReposition, (std::vector<WP<IElement>>{first, second}));

    // it still has to ask for a frame
    m_surface->m_needsFrame = false;
    m_surface->scheduleReposition(first);
    EXPECT_TRUE(m_surface->m_needsFrame);
}

// regression: laying out a scroll area used to schedule another reposition of it, so a window
// with one never went idle.
TEST_F(CEmbeddedSurfaceTest, scrollAreaLayoutSettles) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({200, 100}, {200, 100}, 1.F);

    auto scroll  = CScrollAreaBuilder::begin()->scrollY(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    auto content = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {50, 300}})->commence();
    scroll->addChild(content);
    m_surface->rootElement()->addChild(scroll);

    m_surface->onPreRender();
    EXPECT_TRUE(m_surface->m_needsReposition.empty());

    scroll->setScroll({0.F, 50.F});
    ASSERT_FALSE(m_surface->m_needsReposition.empty());

    m_surface->onPreRender();
    EXPECT_FLOAT_EQ(content->impl->position.y, -50.F);
    EXPECT_TRUE(m_surface->m_needsReposition.empty());
}

// regression: a content change only laid out the content, so the max scroll stayed what it was.
TEST_F(CEmbeddedSurfaceTest, scrollAreaFollowsGrowingContent) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({200, 100}, {200, 100}, 1.F);

    auto scroll = CScrollAreaBuilder::begin()->scrollY(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    auto column = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    scroll->addChild(column);
    m_surface->rootElement()->addChild(scroll);

    const auto addRow = [&column] { column->addChild(CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {50, 80}})->commence()); };

    addRow();
    addRow();
    m_surface->onPreRender();
    EXPECT_EQ(scroll->getMaxScroll(), Vector2D(0, 60));
    ASSERT_TRUE(m_surface->m_needsReposition.empty());

    addRow();
    m_surface->onPreRender();
    EXPECT_EQ(scroll->getMaxScroll(), Vector2D(0, 140));
    EXPECT_TRUE(m_surface->m_needsReposition.empty());
}

TEST_F(CEmbeddedSurfaceTest, clearingChildrenSchedulesReposition) {
    const auto parent = CEmbeddedTestElement::create();
    parent->addChild(CEmbeddedTestElement::create());
    m_surface->rootElement()->addChild(parent);

    m_surface->m_needsReposition.clear();
    parent->clearChildren();
    ASSERT_EQ(m_surface->m_needsReposition.size(), 1);
    EXPECT_EQ(m_surface->m_needsReposition.front(), SP<IElement>{parent});

    // nothing left to clear
    m_surface->m_needsReposition.clear();
    parent->clearChildren();
    EXPECT_TRUE(m_surface->m_needsReposition.empty());
}

TEST_F(CEmbeddedSurfaceTest, detachedElementDoesNotDropRootReposition) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({200, 100}, {200, 100}, 1.F);

    auto child = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {50, 50}})->commence();
    m_surface->rootElement()->addChild(child);
    m_surface->onPreRender();
    ASSERT_EQ(child->size(), (Vector2D{50, 50}));

    auto detached = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence();
    m_surface->scheduleReposition(detached);
    m_surface->scheduleReposition(m_surface->rootElement());
    child->rebuild()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {80, 50}})->commence();

    m_surface->onPreRender();

    EXPECT_EQ(child->size(), (Vector2D{80, 50}));
}

// a list keeps its old items until it's laid out, which can be in the same pass they were scheduled for
TEST_F(CEmbeddedSurfaceTest, elementCanDieDuringTheRepositionPass) {
    Tests::Tricks::createBackendSupport();
    m_surface->resize({200, 100}, {200, 100}, 1.F);

    WP<IElement> item;
    const auto   list = CVirtualListViewBuilder::begin()
                            ->itemCount(1)
                            ->itemFactory([&item](size_t) {
                              const auto element = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 40}})->commence();
                              item               = element;
                              return element;
                            })
                            ->commence();
    m_surface->rootElement()->addChild(list);
    m_surface->onPreRender();

    const auto OLD = item;
    ASSERT_TRUE(OLD);

    m_surface->m_needsReposition.clear();
    m_surface->scheduleReposition(m_surface->rootElement());
    m_surface->scheduleReposition(OLD);
    list->updateItems(0);
    ASSERT_TRUE(OLD);

    m_surface->onPreRender();

    EXPECT_FALSE(OLD);
    EXPECT_TRUE(item);
}
