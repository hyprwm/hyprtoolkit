#include <gtest/gtest.h>

#include "../tricks/Tricks.hpp"
#include "window/OptionList.hpp"

using namespace Hyprtoolkit;

// past its max height, it scrolls instead of growing
TEST(OptionList, sizeIsClamped) {
    Tests::Tricks::createBackendSupport();

    std::vector<SOption> options;
    for (size_t i = 0; i < 100; ++i) {
        options.emplace_back(SOption{.name = "Option"});
    }

    const COptionList LIST{SOptionListData{.options = std::move(options), .maxHeight = 300.F, .minWidth = 500.F}};

    EXPECT_EQ(LIST.rows(), 100);
    EXPECT_EQ(LIST.size(), Hyprutils::Math::Vector2D(500, 300));
}

// the checkbox, in the icon slot, and the submenu arrow take room next to the name
TEST(OptionList, checksAndArrowsWidenIt) {
    Tests::Tricks::createBackendSupport();

    const COptionList PLAIN{SOptionListData{.options = {SOption{.name = "Option"}}}};
    const COptionList CHECKED{SOptionListData{.options = {SOption{.name = "Option", .checked = false}}}};
    const COptionList SUBMENU{SOptionListData{.options = {SOption{.name = "Option", .submenu = true}}}};

    EXPECT_GT(CHECKED.size().x, PLAIN.size().x);
    EXPECT_GT(SUBMENU.size().x, PLAIN.size().x);
}

TEST(OptionList, separatorsHaveNoBox) {
    Tests::Tricks::createBackendSupport();

    const COptionList LIST{SOptionListData{.options = {SOption{.name = "Option"}, SOption{.separator = true}}}};

    EXPECT_TRUE(LIST.optionBox(0));
    EXPECT_FALSE(LIST.optionBox(1));
}
