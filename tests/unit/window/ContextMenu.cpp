#include <gtest/gtest.h>

#include <hyprtoolkit/window/ContextMenu.hpp>

#include "../tricks/TestBackend.hpp"
#include "../tricks/Tricks.hpp"
#include "core/BackendContext.hpp"
#include "core/InternalBackend.hpp"
#include "window/ContextMenu.hpp"
#include "window/OptionList.hpp"
#include "element/Element.hpp"

using namespace Hyprtoolkit;

// activating goes through an idle
class CContextMenuActivationTest : public testing::Test {
  protected:
    void SetUp() override {
        Tests::Tricks::createBackendSupport();
        m_backend         = makeShared<Tests::CTestBackend>();
        g_backend         = m_backend;
        g_backendServices = makeUnique<SBackendServices>(makeDefaultBackendServices());
    }

    void TearDown() override {
        g_backendServices.reset();
        g_backend.reset();
    }

    SP<Tests::CTestBackend> m_backend;
};

TEST(ContextMenu, itemNeedsAName) {
    Tests::Tricks::createBackendSupport();

    EXPECT_FALSE(CContextMenuItemBuilder::begin()->commence());
    EXPECT_TRUE(CContextMenuItemBuilder::begin()->name("Copy")->commence());
}

TEST(ContextMenu, skipsItemsWithoutAName) {
    Tests::Tricks::createBackendSupport();

    const auto menu = CContextMenuBuilder::begin()
                          ->items({
                              CContextMenuItemBuilder::begin()->name("Copy")->commence(),
                              CContextMenuItemBuilder::begin()->commence(),
                              CContextMenuItem::separator(),
                          })
                          ->commence();

    EXPECT_EQ(menu->m_impl->data.items.size(), 2);
}

TEST(ContextMenu, buildsARowPerItem) {
    Tests::Tricks::createBackendSupport();

    const auto menu = CContextMenuBuilder::begin()
                          ->items({
                              CContextMenuItemBuilder::begin()->name("Copy")->commence(),
                              CContextMenuItem::separator(),
                              CContextMenuItemBuilder::begin()->name("Paste")->commence(),
                          })
                          ->commence();

    menu->buildContent();

    // separators aren't clickable
    EXPECT_EQ(menu->m_impl->list->rows(), 2);

    // what the popup is sized to
    const auto SIZE = menu->m_impl->list->size();
    EXPECT_GT(SIZE.x, 0);
    EXPECT_GT(SIZE.y, 28 * 2);
}

TEST(ContextMenu, rebuildReplacesTheItems) {
    Tests::Tricks::createBackendSupport();

    const auto menu    = CContextMenuBuilder::begin()->items({CContextMenuItemBuilder::begin()->name("Copy")->commence()})->commence();
    const auto rebuilt = menu->rebuild()->items({CContextMenuItem::separator(), CContextMenuItem::separator()})->commence();

    EXPECT_EQ(rebuilt, menu);
    EXPECT_EQ(menu->m_impl->data.items.size(), 2);
}

TEST_F(CContextMenuActivationTest, activatingFlipsTheCheck) {
    bool       checkedInCallback = false;
    const auto item              = CContextMenuItemBuilder::begin()
                                       ->name("Wrap lines")
                                       ->checkable(false)
                                       ->onActivated([&checkedInCallback](SP<CContextMenuItem> self) { checkedInCallback = self->checked(); })
                                       ->commence();
    const auto menu              = CContextMenuBuilder::begin()->items({item})->commence();

    menu->activate(item);
    m_backend->runIdles();

    EXPECT_TRUE(item->checked());
    EXPECT_TRUE(checkedInCallback);

    menu->activate(item);
    m_backend->runIdles();

    EXPECT_FALSE(item->checked());
}

TEST(ContextMenu, checkableItemsGetACheckbox) {
    Tests::Tricks::createBackendSupport();

    const auto plain = CContextMenuBuilder::begin()->items({CContextMenuItemBuilder::begin()->name("Wrap lines past the minimum width of a menu")->commence()})->commence();
    const auto checkable =
        CContextMenuBuilder::begin()->items({CContextMenuItemBuilder::begin()->name("Wrap lines past the minimum width of a menu")->checkable(false)->commence()})->commence();

    plain->buildContent();
    checkable->buildContent();

    EXPECT_GT(checkable->m_impl->list->size().x, plain->m_impl->list->size().x);
}
