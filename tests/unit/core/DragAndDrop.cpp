#include <gtest/gtest.h>

#include <format>

#include <hyprtoolkit/element/Null.hpp>

#include <element/Element.hpp>
#include <window/WaylandWindow.hpp>
#include <core/InternalBackend.hpp>
#include <core/platforms/WaylandPlatform.hpp>
#include <dnd/WaylandDataOffer.hpp>
#include <dnd/WaylandDragSource.hpp>

#include "../tricks/Tricks.hpp"
#include "../tricks/TestBackend.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

class CFakeOffer : public IDragOffer {
  public:
    CFakeOffer(std::vector<std::string>& log) : m_log(log) {
        ;
    }

    const std::vector<std::string>& mimeTypes() override {
        return m_mimeTypes;
    }

    uint32_t sourceActions() override {
        return HT_DND_ACTION_COPY;
    }

    eDndAction action() override {
        return HT_DND_ACTION_COPY;
    }

    void accept(const std::optional<std::string>& mime) override {
        m_log.emplace_back(mime ? "accept " + *mime : "reject");
    }

    void setActions(uint32_t supported, eDndAction preferred) override {
        ;
    }

    void receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) override {
        fn(std::nullopt);
    }

    std::vector<std::string>  m_mimeTypes = {"text/plain"};
    std::vector<std::string>& m_log;
};

class CDragAndDropTest : public testing::Test {
  protected:
    void SetUp() override {
        Tests::Tricks::createBackendSupport();
        m_backend = makeShared<Tests::CTestBackend>();
        g_backend = m_backend;

        m_window                                = makeShared<CWaylandWindow>(SWindowCreationData{});
        m_window->m_self                        = m_window;
        m_window->m_rootElement->impl->window   = m_window;
        m_window->m_rootElement->impl->position = {0, 0, 200, 100};

        m_offer = makeShared<CFakeOffer>(m_log);
    }

    void TearDown() override {
        m_window.reset();
        g_waylandPlatform.reset();
        g_backend.reset();
        m_backend.reset();
    }

    SP<IElement> addTarget(const std::string& name, const CBox& box, const SP<IElement>& parent = nullptr) {
        auto el = CNullBuilder::begin()->commence();
        (parent ? parent : m_window->m_rootElement)->addChild(el);

        el->impl->position = box;
        el->setReceivesDrops(true);
        el->setDragEnter([this, name](const SDragEvent& e) { m_log.emplace_back(std::format("{} enter {} {}", name, e.local.x, e.local.y)); });
        el->setDragMotion([this, name](const SDragEvent& e) { m_log.emplace_back(std::format("{} motion {} {}", name, e.local.x, e.local.y)); });
        el->setDragLeave([this, name]() { m_log.emplace_back(std::format("{} leave", name)); });
        el->setDrop([this, name](const SDragEvent& e) { m_log.emplace_back(std::format("{} drop {} {}", name, e.local.x, e.local.y)); });

        return el;
    }

    SP<Tests::CTestBackend>  m_backend;
    SP<CWaylandWindow>       m_window;
    SP<CFakeOffer>           m_offer;
    std::vector<std::string> m_log;
};

TEST_F(CDragAndDropTest, dragMovesBetweenTargets) {
    addTarget("a", {0, 0, 50, 50});
    addTarget("b", {100, 0, 50, 50});

    m_window->dragEnter(m_offer, {10, 10});
    m_window->dragMotion({20, 20});
    m_window->dragMotion({110, 5});
    // off any target, whatever b accepted is rejected, and only once
    m_window->dragMotion({75, 5});
    m_window->dragMotion({75, 6});
    m_window->dragLeave();

    const std::vector<std::string> EXPECTED = {
        "reject", "a enter 10 10", "a motion 20 20", "a leave", "reject", "b enter 10 5", "b leave", "reject",
    };
    EXPECT_EQ(m_log, EXPECTED);
}

TEST_F(CDragAndDropTest, dropEndsTheDrag) {
    addTarget("a", {0, 0, 50, 50});

    m_window->dragEnter(m_offer, {10, 10});
    m_window->drop();
    // the compositor can still send a leave after the drop
    m_window->dragLeave();
    m_window->dragMotion({20, 20});

    const std::vector<std::string> EXPECTED = {"reject", "a enter 10 10", "a drop 10 10"};
    EXPECT_EQ(m_log, EXPECTED);
}

TEST_F(CDragAndDropTest, innermostTargetWins) {
    const auto OUTER = addTarget("outer", {0, 0, 100, 100});
    addTarget("inner", {10, 10, 20, 20}, OUTER);

    m_window->dragEnter(m_offer, {15, 15});
    m_window->dragMotion({50, 50});

    const std::vector<std::string> EXPECTED = {"reject", "inner enter 5 5", "inner leave", "reject", "outer enter 50 50"};
    EXPECT_EQ(m_log, EXPECTED);
}

TEST_F(CDragAndDropTest, hiddenAndClippedTargetsGetNothing) {
    const auto HIDDEN = addTarget("hidden", {0, 0, 50, 50});
    HIDDEN->setVisible(false);

    auto clip = CNullBuilder::begin()->commence();
    m_window->m_rootElement->addChild(clip);
    clip->impl->position     = {100, 0, 50, 50};
    clip->impl->clipChildren = true;
    addTarget("clipped", {140, 0, 50, 50}, clip);

    m_window->dragEnter(m_offer, {10, 10});
    // inside the target, but outside of what its parent shows
    m_window->dragMotion({160, 10});
    m_window->dragMotion({145, 10});

    const std::vector<std::string> EXPECTED = {"reject", "clipped enter 5 10"};
    EXPECT_EQ(m_log, EXPECTED);
}

TEST_F(CDragAndDropTest, windowSeesEveryDrag) {
    m_window->m_events.dragEnter.listenStatic([this](SDragEvent e) { m_log.emplace_back(std::format("enter {} {}", e.local.x, e.local.y)); });
    m_window->m_events.dragMotion.listenStatic([this](SDragEvent e) { m_log.emplace_back(std::format("motion {} {}", e.local.x, e.local.y)); });
    m_window->m_events.dragLeave.listenStatic([this]() { m_log.emplace_back("leave"); });
    m_window->m_events.drop.listenStatic([this](SDragEvent e) { m_log.emplace_back(std::format("drop {} {}", e.local.x, e.local.y)); });

    m_window->dragEnter(m_offer, {1, 2});
    m_window->dragMotion({3, 4});
    m_window->dragLeave();

    // even without anything accepting it
    m_window->dragEnter(m_offer, {5, 6});
    m_window->drop();

    const std::vector<std::string> EXPECTED = {"enter 1 2", "motion 3 4", "leave", "enter 5 6", "drop 5 6"};
    EXPECT_EQ(m_log, EXPECTED);
}

TEST(DragAndDrop, filePathsFromUriList) {
    const std::string              LIST = "# a comment\r\n"
                                          "file:///home/user/a%20file.txt\r\n"
                                          "file://localhost/etc/hosts\r\n"
                                          "\r\n"
                                          "file:///no/crlf\n"
                                          "file:///%E2%9C%93\r\n"
                                          "file://otherhost/remote\r\n"
                                          "https://example.com/page\r\n"
                                          "file:///broken%2\r\n"
                                          "file:///broken%zz/escape\r\n"
                                          "file:///last/without/newline";

    const std::vector<std::string> EXPECTED = {"/home/user/a file.txt", "/etc/hosts", "/no/crlf", "/✓", "/last/without/newline"};
    EXPECT_EQ(filePathsFromUriList(LIST), EXPECTED);
    EXPECT_TRUE(filePathsFromUriList("").empty());
}

TEST_F(CDragAndDropTest, droppingOnOurselvesSkipsThePipe) {
    g_waylandPlatform               = makeUnique<CWaylandPlatform>();
    g_waylandPlatform->m_dragSource = CWaylandDragSource::create(
        makeShared<CCWlDataSource>(nullptr), SDragSourceData{.mimeTypes = {"text/plain", "text/uri-list"}, .provider = [](const std::string& mime) { return "data as " + mime; }});

    const auto OFFER     = CWaylandDataOffer::create(nullptr);
    OFFER->m_mimeTypes   = {"text/plain", "text/uri-list"};
    OFFER->m_enterSerial = 1;

    std::optional<std::string> uriList, other;
    bool                       otherDone = false;
    OFFER->receive("text/uri-list", [&uriList](std::optional<std::string>&& data) { uriList = std::move(data); });
    OFFER->receive("image/png", [&](std::optional<std::string>&& data) {
        other     = std::move(data);
        otherDone = true;
    });

    // never right away, like from a pipe
    EXPECT_FALSE(uriList);
    m_backend->runIdles();

    EXPECT_EQ(uriList, "data as text/uri-list");
    EXPECT_TRUE(otherDone);
    EXPECT_FALSE(other);
}
