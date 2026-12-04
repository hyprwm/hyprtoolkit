#include <helpers/Clipboard.hpp>

#include <gtest/gtest.h>

using namespace Hyprtoolkit;

class CTextClipboard final : public IClipboard {
  public:
    void setText(const std::string& text) override {
        m_text = text;
    }

    std::string getText() override {
        return m_text;
    }

    std::string m_text;
};

TEST(Clipboard, textOfFindsTheTextAmongOthers) {
    const auto offers = std::vector<SClipboardOffer>{
        {.mimeType = "image/png", .data = {0x89, 'P', 'N', 'G'}},
        {.mimeType = "text/plain", .data = {'h', 'i'}},
    };

    EXPECT_EQ(Clipboard::textOf(offers), "hi");
    EXPECT_EQ(Clipboard::textOf({offers.front()}), std::nullopt);
}

TEST(Clipboard, textOffersRoundTrip) {
    EXPECT_EQ(Clipboard::textOf(Clipboard::textOffers("世 hello")), "世 hello");
}

TEST(Clipboard, setDataFallsBackToText) {
    CTextClipboard clipboard;

    clipboard.setData({{.mimeType = "image/png", .data = {0x89}}});
    EXPECT_EQ(clipboard.getText(), "");

    clipboard.setData({{.mimeType = "image/png", .data = {0x89}}, {.mimeType = "UTF8_STRING", .data = {'o', 'k'}}});
    EXPECT_EQ(clipboard.getText(), "ok");
}
