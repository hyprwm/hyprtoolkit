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

// activating goes through an idle, hovering through a timer
class CContextMenuBackendTest : public testing::Test {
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

TEST_F(CContextMenuBackendTest, activatingFlipsTheCheck) {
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

TEST_F(CContextMenuBackendTest, hoveringOnlySchedulesChanges) {
    const auto menu = CContextMenuBuilder::begin()
                          ->items({
                              CContextMenuItemBuilder::begin()->name("Copy")->commence(),
                              CContextMenuItemBuilder::begin()->name("Theme")->submenu({CContextMenuItemBuilder::begin()->name("Dark")->commence()})->commence(),
                          })
                          ->commence();

    menu->buildContent();

    // no submenu to open or close
    menu->hover(0);
    EXPECT_FALSE(menu->m_impl->submenuTimer);

    menu->hover(1);
    EXPECT_TRUE(menu->m_impl->submenuTimer);

    // moved on before it opened
    menu->hover(0);
    EXPECT_FALSE(menu->m_impl->submenuTimer);
}

TEST_F(CContextMenuBackendTest, hoveringASubmenuKeepsItOpen) {
    const auto menu    = CContextMenuBuilder::begin()
                             ->items({
                                 CContextMenuItemBuilder::begin()->name("Copy")->commence(),
                                 CContextMenuItemBuilder::begin()->name("Theme")->submenu({CContextMenuItemBuilder::begin()->name("Dark")->commence()})->commence(),
                             })
                             ->commence();
    const auto submenu = CContextMenuBuilder::begin()->items({CContextMenuItemBuilder::begin()->name("Dark")->commence()})->commence();

    submenu->m_impl->parent    = menu;
    menu->m_impl->submenu      = submenu;
    menu->m_impl->submenuIndex = 1;

    menu->buildContent();
    submenu->buildContent();

    // on the way to the submenu, over another row
    menu->hover(0);
    EXPECT_TRUE(menu->m_impl->submenuTimer);

    submenu->hover(0);
    EXPECT_FALSE(menu->m_impl->submenuTimer);
    EXPECT_EQ(submenu->root(), menu);
}

TEST_F(CContextMenuBackendTest, pickingAnOptionMovesTheCheck) {
    std::optional<size_t> picked;
    const auto            item = CContextMenuItemBuilder::begin()
                                     ->name("Theme")
                                     ->options({"Light", "Dark", "System"}, 1)
                                     ->onSelected([&picked](SP<CContextMenuItem>, size_t index) { picked = index; })
                                     ->commence();
    const auto            menu = CContextMenuBuilder::begin()->items({item})->commence();

    const auto&           options = item->m_data->submenu;
    ASSERT_EQ(options.size(), 3);
    EXPECT_EQ(item->selected(), 1);
    EXPECT_TRUE(options.at(1)->checked());
    EXPECT_EQ(options.at(1)->m_data->checkStyle, HT_CHECKBOX_STYLE_RADIO);

    menu->activate(options.at(2));
    m_backend->runIdles();

    EXPECT_EQ(picked, 2);
    EXPECT_EQ(item->selected(), 2);
    EXPECT_FALSE(options.at(1)->checked());
    EXPECT_TRUE(options.at(2)->checked());

    // picking it again keeps it picked
    menu->activate(options.at(2));
    m_backend->runIdles();

    EXPECT_TRUE(options.at(2)->checked());
}

TEST(ContextMenu, selectedOptionIsClamped) {
    Tests::Tricks::createBackendSupport();

    EXPECT_EQ(CContextMenuItemBuilder::begin()->name("Theme")->options({"Light", "Dark"}, 5)->commence()->selected(), 1);
}

TEST_F(CContextMenuBackendTest, multiOptionsToggleOnTheirOwn) {
    std::optional<size_t> toggled;
    const auto            item = CContextMenuItemBuilder::begin()
                                     ->name("Style")
                                     ->multiOptions({"Bold", "Italic", "Underline"}, {0, 2})
                                     ->onSelected([&toggled](SP<CContextMenuItem>, size_t index) { toggled = index; })
                                     ->commence();
    const auto            menu = CContextMenuBuilder::begin()->items({item})->commence();

    const auto&           options = item->m_data->submenu;
    ASSERT_EQ(options.size(), 3);
    EXPECT_EQ(item->selectedOptions(), (std::vector<size_t>{0, 2}));
    EXPECT_EQ(options.at(1)->m_data->checkStyle, HT_CHECKBOX_STYLE_CHECKMARK);

    // the menu stays open to toggle more
    EXPECT_TRUE(options.at(1)->m_data->keepsMenuOpen);

    menu->activate(options.at(1));
    m_backend->runIdles();

    EXPECT_EQ(toggled, 1);
    EXPECT_EQ(item->selectedOptions(), (std::vector<size_t>{0, 1, 2}));

    menu->activate(options.at(0));
    m_backend->runIdles();

    EXPECT_EQ(toggled, 0);
    EXPECT_EQ(item->selectedOptions(), (std::vector<size_t>{1, 2}));
}
