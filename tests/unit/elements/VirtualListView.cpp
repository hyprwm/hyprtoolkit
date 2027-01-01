#include <gtest/gtest.h>

#include <hyprtoolkit/element/VirtualListView.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/core/Input.hpp>
#include <core/InternalBackend.hpp>
#include <layout/Positioner.hpp>

#include "../tricks/Tricks.hpp"
#include "../tricks/TestBackend.hpp"
#include "element/Element.hpp"

#include <algorithm>
#include <map>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

class CVirtualListViewTest : public testing::Test {
  protected:
    void SetUp() override {
        Tests::Tricks::createBackendSupport();

        m_backend = makeShared<Tests::CTestBackend>();
        g_backend = m_backend;

        m_root = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, AREA.size()})->commence();
    }

    void TearDown() override {
        g_backend.reset();
    }

    SP<CVirtualListViewElement> makeList(size_t count, bool anchorToEnd = false) {
        m_list = CVirtualListViewBuilder::begin()
                     ->itemCount(count)
                     ->estimatedItemHeight(40)
                     ->anchorToEnd(anchorToEnd)
                     ->itemFactory([this](size_t index) {
                         ++m_made;
                         auto element      = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, m_height(index)}})->commence();
                         m_elements[index] = element;
                         return element;
                     })
                     ->onVisibleRangeChanged([this](SP<CVirtualListViewElement>, size_t first, size_t last) { m_ranges.emplace_back(first, last); })
                     ->commence();

        m_root->addChild(m_list);
        layout();
        return m_list;
    }

    void layout() {
        g_positioner->position(m_root, AREA);
    }

    void wheel(float delta) {
        m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = delta, .source = Input::AXIS_SOURCE_WHEEL});
        layout();
    }

    // 1px/ms in 50ms, which goes on for another 500
    void flick() {
        auto& axis = m_list->impl->m_externalEvents.mouseAxis;
        for (uint32_t t = 0; t < 50; t += 10) {
            axis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 10.F, .source = Input::AXIS_SOURCE_FINGER, .timeMs = 1000 + t});
        }

        axis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .source = Input::AXIS_SOURCE_FINGER, .stop = true, .timeMs = 1050});
        layout();
    }

    void advance(float progress) {
        Tests::Tricks::advanceAnimations(progress);
        layout();
    }

    // the y of what was made for an index, relative to the list
    double yOf(size_t index) {
        return m_elements.at(index)->impl->position.y - m_list->impl->position.y;
    }

    const CBox                             AREA = {0, 0, 200, 100};

    SP<Tests::CTestBackend>                m_backend;
    SP<CNullElement>                       m_root;
    SP<CVirtualListViewElement>            m_list;
    std::function<float(size_t)>           m_height = [](size_t) { return 40.F; };
    std::map<size_t, SP<IElement>>         m_elements;
    size_t                                 m_made = 0;
    std::vector<std::pair<size_t, size_t>> m_ranges;
};

// a huge list only makes what's around the view: 100 shown, and half of that below
TEST_F(CVirtualListViewTest, onlyMakesWhatsAroundTheView) {
    makeList(100000);

    EXPECT_EQ(m_list->impl->children.size(), 4); // 0 - 160
    EXPECT_EQ(m_made, 4);
    EXPECT_FLOAT_EQ(yOf(0), 0);
    EXPECT_FLOAT_EQ(yOf(3), 120);
}

TEST_F(CVirtualListViewTest, measuresItemsOfAnyHeight) {
    m_height = [](size_t index) { return index % 2 ? 20.F : 30.F; };
    makeList(100);

    EXPECT_FLOAT_EQ(yOf(1), 30);
    EXPECT_FLOAT_EQ(yOf(2), 50);
    EXPECT_FLOAT_EQ(yOf(3), 80);
}

TEST_F(CVirtualListViewTest, scrollsByWheel) {
    makeList(100);

    m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 50.F, .source = Input::AXIS_SOURCE_FINGER});
    layout();

    EXPECT_FLOAT_EQ(yOf(2), 30);
    EXPECT_FALSE(m_list->impl->children.empty());

    // not past the top
    m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = -500.F, .source = Input::AXIS_SOURCE_FINGER});
    layout();

    EXPECT_FLOAT_EQ(yOf(0), 0);
}

TEST_F(CVirtualListViewTest, scrollsToAnIndex) {
    makeList(100);

    m_list->scrollToIndex(50);
    layout();
    EXPECT_FLOAT_EQ(yOf(50), 0);

    // not past the end, 100 items of 40 in 100
    m_list->scrollToIndex(99);
    layout();
    EXPECT_FLOAT_EQ(yOf(99), 60);
}

// at the top even when it and what's around it turn out other than estimated, e.g. it was just made taller
TEST_F(CVirtualListViewTest, scrollsToAnIndexOfAnyHeightAnchoredToEnd) {
    m_height = [](size_t index) { return index % 2 ? 15.F : 70.F; };
    makeList(100, true);

    m_list->scrollToIndex(50);
    layout();
    EXPECT_FLOAT_EQ(yOf(50), 0);

    m_height = [](size_t index) { return index == 50 ? 500.F : (index % 2 ? 15.F : 70.F); };
    m_list->updateItems(50);
    m_list->scrollToIndex(50);
    layout();
    EXPECT_FLOAT_EQ(yOf(50), 0);
}

// e.g. older messages loaded at the top
TEST_F(CVirtualListViewTest, keepsWhatsShownWhenItemsComeAbove) {
    makeList(100);

    m_list->scrollToIndex(50);
    layout();

    const auto SHOWN = m_elements.at(50);
    m_list->insertItems(0, 20);
    layout();

    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, 0);
    EXPECT_TRUE(std::ranges::contains(m_list->impl->children, SP<IElement>{SHOWN}));
}

TEST_F(CVirtualListViewTest, showsWhatsNewAtTheVeryTop) {
    makeList(100);

    const auto BEFORE = m_elements.at(0);
    m_list->insertItems(0, 5);
    layout();

    EXPECT_EQ(m_list->itemCount(), 105);
    EXPECT_NE(m_elements.at(0), BEFORE);
    EXPECT_FLOAT_EQ(yOf(0), 0);
}

TEST_F(CVirtualListViewTest, correctsEstimatesAsItemsAreMeasured) {
    m_height = [](size_t) { return 10.F; };
    makeList(100);

    // 100 shown and 50 below at 10 each, not the 4 the estimate said
    EXPECT_EQ(m_list->impl->children.size(), 15);
}

TEST_F(CVirtualListViewTest, followsTheEndUntilScrolledAway) {
    makeList(100, true);

    // 100 items of 40 in 100: the last one ends at the bottom
    EXPECT_FLOAT_EQ(yOf(99), 60);

    m_list->insertItems(100, 1);
    layout();
    EXPECT_FLOAT_EQ(yOf(100), 60);

    m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = -100.F, .source = Input::AXIS_SOURCE_FINGER});
    layout();
    const auto SHOWN = m_elements.at(98);
    const auto Y     = SHOWN->impl->position.y;

    m_list->insertItems(101, 3);
    layout();
    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, Y);

    m_list->scrollToEnd();
    layout();
    EXPECT_FLOAT_EQ(yOf(103), 60);
}

// a chat at its very top, when older messages come in under the date that stays first: what was read stays put
TEST_F(CVirtualListViewTest, chatKeepsWhatsShownWhenItemsComeUnderItsTop) {
    makeList(100, true);

    m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = -100000.F, .source = Input::AXIS_SOURCE_FINGER});
    layout();
    ASSERT_FLOAT_EQ(yOf(0), 0);

    const auto SHOWN = m_elements.at(1);
    const auto Y     = SHOWN->impl->position.y;
    m_list->insertItems(1, 20);
    layout();

    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, Y);
    EXPECT_TRUE(std::ranges::contains(m_list->impl->children, SP<IElement>{SHOWN}));
}

TEST_F(CVirtualListViewTest, fewItemsSitAtTheBottomWhenAnchoredToEnd) {
    makeList(2, true);

    EXPECT_FLOAT_EQ(yOf(0), 20);
    EXPECT_FLOAT_EQ(yOf(1), 60);
}

// it's a view of what's in it, which never makes it bigger however tall it is. Or what it's in would overflow
TEST_F(CVirtualListViewTest, itemsDontSizeTheList) {
    m_height = [](size_t) { return 5000.F; };
    makeList(3, true);

    const auto PREFERRED = SP<IElement>{m_list}->preferredSize(AREA.size(), false);
    ASSERT_TRUE(PREFERRED.has_value());
    EXPECT_LT(PREFERRED->y, AREA.h);
}

TEST_F(CVirtualListViewTest, dropsRemovedItems) {
    makeList(100);

    const auto MOVED = m_elements.at(3);
    m_list->removeItems(1, 2);
    layout();

    EXPECT_EQ(m_list->itemCount(), 98);
    EXPECT_FLOAT_EQ(yOf(0), 0);
    // what was 3 is 1 now, and keeps its element
    EXPECT_FLOAT_EQ(MOVED->impl->position.y, 40);
    EXPECT_EQ(m_list->impl->children.size(), 4);

    m_list->reset(0);
    layout();
    EXPECT_TRUE(m_list->impl->children.empty());
}

TEST_F(CVirtualListViewTest, remakesUpdatedItems) {
    makeList(100);

    const auto BEFORE = m_elements.at(1);
    m_height          = [](size_t) { return 60.F; };
    m_list->updateItems(1);
    layout();

    EXPECT_NE(m_elements.at(1), BEFORE);
    EXPECT_FLOAT_EQ(yOf(2), 100);
}

// what's remade can take over what the one before had, e.g. its images. That one is around until then
TEST_F(CVirtualListViewTest, keepsRemadeItemsUntilTheyreReplaced) {
    makeList(100);

    const WP<IElement> BEFORE = m_elements.at(1);
    m_elements.erase(1);
    m_list->updateItems(1);
    EXPECT_TRUE(BEFORE);

    layout();
    EXPECT_FALSE(BEFORE);
    EXPECT_TRUE(m_elements.contains(1));
}

TEST_F(CVirtualListViewTest, reportsTheVisibleRange) {
    makeList(100);
    m_backend->runIdles();

    m_list->impl->m_externalEvents.mouseAxis.emit({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 100.F, .source = Input::AXIS_SOURCE_FINGER});
    layout();
    layout(); // same range, not again
    m_backend->runIdles();

    EXPECT_EQ(m_ranges, (std::vector<std::pair<size_t, size_t>>{{0, 2}, {2, 4}}));
}

TEST_F(CVirtualListViewTest, wheelIsAnimated) {
    makeList(100);

    wheel(25); // 100
    EXPECT_FLOAT_EQ(yOf(0), 0);

    advance(0.5F);
    EXPECT_FLOAT_EQ(yOf(2), 30);

    advance(1.F);
    EXPECT_FLOAT_EQ(yOf(3), 20);

    m_list->animateScroll(SNoAnimation{});
    wheel(-5);
    EXPECT_FLOAT_EQ(yOf(3), 40);
}

// what's on the way neither moves what's shown, nor how far it goes from there
TEST_F(CVirtualListViewTest, itemsAboveDontDisturbTheAnimation) {
    makeList(100);
    m_list->scrollToIndex(50);
    layout();

    wheel(10); // 40
    advance(0.5F);

    const auto SHOWN = m_elements.at(51);
    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, 20);

    m_list->insertItems(0, 20);
    layout();
    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, 20);

    advance(1.F);
    EXPECT_FLOAT_EQ(SHOWN->impl->position.y, 0);
}

// slower than a pixel per frame, which is less than what it's laid out by
TEST_F(CVirtualListViewTest, slowAnimationsGetThere) {
    makeList(100);

    wheel(2.5F); // 10
    for (size_t i = 1; i <= 100; ++i) {
        advance(i / 100.F);
    }

    EXPECT_FLOAT_EQ(yOf(0), -10);
}

// e.g. a new message while scrolling back down to the last one
TEST_F(CVirtualListViewTest, followsAnEndThatMovesOnTheWay) {
    makeList(100, true);

    wheel(-20); // 80
    advance(1.F);
    EXPECT_FLOAT_EQ(yOf(99), 140);

    wheel(50);
    advance(0.5F);
    EXPECT_FLOAT_EQ(yOf(99), 100);

    m_list->insertItems(100, 1);
    layout();
    advance(1.F);
    EXPECT_FLOAT_EQ(yOf(100), 60);

    m_list->insertItems(101, 1);
    layout();
    EXPECT_FLOAT_EQ(yOf(101), 60);

    // not when it's going elsewhere
    wheel(-20);
    advance(0.5F);
    m_list->insertItems(102, 1);
    advance(1.F);
    EXPECT_FLOAT_EQ(yOf(101), 140);
}

TEST_F(CVirtualListViewTest, scrollsKinetically) {
    makeList(100, true);
    m_list->scrollToIndex(90);
    layout();

    flick(); // with 250 left to the end after it

    advance(0.25F);
    EXPECT_FLOAT_EQ(yOf(95), 25);

    // follows the end once it's there
    advance(0.9F);
    m_list->insertItems(100, 1);
    layout();
    EXPECT_FLOAT_EQ(yOf(100), 60);

    // and can be stopped on the way
    m_list->scrollToIndex(90);
    layout();
    flick();
    advance(0.25F);
    m_list->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, true);
    advance(1.F);
    EXPECT_FLOAT_EQ(yOf(95), 25);
}
