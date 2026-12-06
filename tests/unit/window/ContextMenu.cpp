#include <gtest/gtest.h>

#include <hyprtoolkit/window/ContextMenu.hpp>

#include "../tricks/Tricks.hpp"
#include "window/ContextMenu.hpp"
#include "window/OptionList.hpp"
#include "element/Element.hpp"

using namespace Hyprtoolkit;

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
