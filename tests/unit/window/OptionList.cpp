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
