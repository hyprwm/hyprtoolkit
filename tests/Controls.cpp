#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/window/ContextMenu.hpp>
#include <hyprtoolkit/system/Icons.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Checkbox.hpp>
#include <hyprtoolkit/element/RadioGroup.hpp>
#include <hyprtoolkit/element/Spinbox.hpp>
#include <hyprtoolkit/element/ProgressBar.hpp>
#include <hyprtoolkit/element/Slider.hpp>
#include <hyprtoolkit/element/ScrollArea.hpp>
#include <hyprtoolkit/element/Combobox.hpp>
#include <hyprtoolkit/element/Textbox.hpp>

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/UniquePtr.hpp>

#include <print>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer
#define WP CWeakPointer
#define UP CUniquePointer

static SP<IBackend>             backend;
static SP<CSliderElement>       hiddenSlider;
static SP<CTextElement>         hiddenText;
static SP<CColumnLayoutElement> mainLayout;
static SP<IWindow>              window;
static SP<IWindow>              popup;
static SP<CTextboxElement>      textbox;
static SP<CContextMenu>         contextMenu;

constexpr float                 SLIDER_HEIGHT = 10.F;

// absolute children are over the rest, they don't make what they're in any bigger. What's made of
// absolute parts (buttons, checkboxes, sliders, textboxes...) still is as big as those
static SP<CColumnLayoutElement> absoluteChildren() {
    const auto TEXT_COLOR = [] { return backend->getPalette()->m_colors.text; };
    const auto COLUMN     = CColumnLayoutBuilder::begin()->gap(6)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();

    COLUMN->addChild(CTextBuilder::begin()->text("Absolute children")->fontSize({CFontSize::HT_FONT_H3})->color(TEXT_COLOR)->commence());

    // as big as its text, the badge hangs over its corner
    const auto PILL   = CRectangleBuilder::begin()
                            ->color([] { return backend->getPalette()->m_colors.alternateBase; })
                            ->rounding(6)
                            ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                            ->commence();
    const auto PADDED = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    PADDED->setMargin(6);
    PADDED->addChild(CTextBuilder::begin()->text("Inbox: just as big as this text")->color(TEXT_COLOR)->commence());
    PILL->addChild(PADDED);

    const auto BADGE = CRectangleBuilder::begin()
                           ->color([] { return backend->getPalette()->m_colors.accent; })
                           ->rounding(9)
                           ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {18, 40}})
                           ->commence();
    BADGE->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    BADGE->setPositionFlag(IElement::HT_POSITION_FLAG_TOP, true);
    BADGE->setPositionFlag(IElement::HT_POSITION_FLAG_RIGHT, true);
    PILL->addChild(BADGE);
    COLUMN->addChild(PILL);

    // all of these are auto sized, and made of absolute parts
    auto iconDesc = backend->systemIcons()->lookupIcon("document-open-symbolic");
    auto buttons  = CRowLayoutBuilder::begin()->gap(6)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    buttons->addChild(CButtonBuilder::begin()->label("Auto button")->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence());
    if (iconDesc->exists())
        buttons->addChild(CButtonBuilder::begin()->label("With an icon")->icon(iconDesc)->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence());
    COLUMN->addChild(buttons);

    COLUMN->addChild(CCheckboxBuilder::begin()->label("An auto checkbox with a label")->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence());
    COLUMN->addChild(
        CSliderBuilder::begin()->max(100)->val(42)->showLabel(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, SLIDER_HEIGHT}})->commence());
    COLUMN->addChild(CComboboxBuilder::begin()->items({"Auto", "sized", "combobox"})->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence());
    COLUMN->addChild(CTextboxBuilder::begin()
                         ->placeholder("password, with its eye")
                         ->password(true)
                         ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {220.F, 30.F}})
                         ->commence());
    COLUMN->addChild(CTextboxBuilder::begin()
                         ->placeholder("auto height: it grows with the lines in it")
                         ->multiline(true)
                         ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_AUTO, {220.F, 1.F}})
                         ->commence());

    return COLUMN;
}

//
static void toggleVisibilityOfSecretSlider() {
    static bool visible = false;

    if (!visible)
        mainLayout->addChild(hiddenSlider);
    else
        mainLayout->removeChild(hiddenSlider);

    visible = !visible;
}

static void toggleTextVisibility() {
    static bool visible = false;

    if (!visible)
        mainLayout->addChild(hiddenText);
    else
        mainLayout->removeChild(hiddenText);

    visible = !visible;
}

static void openPopup() {
    popup = CWindowBuilder::begin() //
                ->type(Hyprtoolkit::HT_WINDOW_POPUP)
                ->preferredSize({350, 600})
                ->pos({200, 200})
                ->parent(window)
                ->commence();

    auto popbg = CRectangleBuilder::begin()
                     ->rounding(10)
                     ->color([] { return backend->getPalette()->m_colors.background.brighten(0.5); })
                     ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})
                     ->commence();

    auto poptext = CTextBuilder::begin() //
                       ->text("THEY CALL ME MR BOOMBASTIC")
                       ->fontSize({CFontSize::HT_FONT_H2})
                       ->color([] { return backend->getPalette()->m_colors.text; })
                       ->commence();

    poptext->setPositionMode(Hyprtoolkit::IElement::HT_POSITION_ABSOLUTE);
    poptext->setPositionFlag(Hyprtoolkit::IElement::HT_POSITION_FLAG_CENTER, true);

    popup->m_rootElement->addChild(popbg);
    popbg->addChild(poptext);

    popup->open();

    popup->m_events.popupClosed.listenStatic([] { popup.reset(); });
}

static SP<CContextMenuItem> contextMenuItem(std::string&& name, const std::string& icon = "") {
    auto builder = CContextMenuItemBuilder::begin()->name(std::string{name})->onActivated([name](SP<CContextMenuItem>) { std::println("Context menu: {}", name); });

    if (!icon.empty())
        builder->icon(backend->systemIcons()->lookupIcon(icon));

    return builder->commence();
}

static void openContextMenu() {
    if (!contextMenu) {
        contextMenu = CContextMenuBuilder::begin()
                          ->items({
                              contextMenuItem("Copy", "edit-copy"),
                              contextMenuItem("Paste", "edit-paste"),
                              CContextMenuItem::separator(),
                              contextMenuItem("Zoom in", "zoom-in"),
                              contextMenuItem("Zoom out", "zoom-out"),
                              CContextMenuItem::separator(),
                              CContextMenuItemBuilder::begin()
                                  ->name("Wrap lines")
                                  ->checkable(true)
                                  ->onActivated([](SP<CContextMenuItem> self) { std::println("Context menu: wrap lines {}", self->checked()); })
                                  ->commence(),
                              CContextMenuItemBuilder::begin()
                                  ->name("Theme")
                                  ->options({"Light", "Dark", "System"}, 2)
                                  ->onSelected([](SP<CContextMenuItem>, size_t index) { std::println("Context menu: theme {}", index); })
                                  ->commence(),
                              CContextMenuItemBuilder::begin()
                                  ->name("Style")
                                  ->multiOptions({"Bold", "Italic", "Underline"}, {0})
                                  ->onSelected([](SP<CContextMenuItem> self, size_t) { std::println("Context menu: style {}", self->selectedOptions()); })
                                  ->commence(),
                              CContextMenuItemBuilder::begin()
                                  ->name("More")
                                  ->submenu({
                                      contextMenuItem("Select all", "edit-select-all"),
                                      CContextMenuItemBuilder::begin()->name("Even more")->submenu({contextMenuItem("Deep down")})->commence(),
                                  })
                                  ->commence(),
                              CContextMenuItem::separator(),
                              contextMenuItem("No icon here"),
                          })
                          ->commence();
    }

    contextMenu->open(window, window->cursorPos());
}

static void selectTextbox() {
    textbox->focus();
}

static SP<IElement> stretchLayout(std::string&& label, SP<IElement> control) {
    auto bg = CRectangleBuilder::begin()
                  ->color([] { return backend->getPalette()->m_colors.alternateBase; })
                  ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                  ->rounding(4)
                  ->commence();
    auto layoutE = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    auto labelE  = CTextBuilder::begin()->text(std::move(label))->color([] { return backend->getPalette()->m_colors.text; })->commence();
    auto nullE   = CNullBuilder::begin()->commence();
    nullE->setGrow(true);

    auto container = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    container->setMargin(4);

    bg->addChild(container);
    container->addChild(layoutE);

    layoutE->addChild(labelE);
    layoutE->addChild(nullE);
    layoutE->addChild(control);

    return bg;
}

int main(int argc, char** argv, char** envp) {
    backend = IBackend::create();

    //
    window = CWindowBuilder::begin() //
                 ->preferredSize({480, 700})
                 ->minSize({480, 480})
                 ->maxSize({1280, 720})
                 ->resizable(true)
                 ->appTitle("Controls")
                 ->appClass("hyprtoolkit-controls")
                 ->commence();

    auto bg = CRectangleBuilder::begin()->color([] { return backend->getPalette()->m_colors.background; })->commence();

    window->m_rootElement->addChild(bg);

    auto scroll = CScrollAreaBuilder::begin()->scrollY(true)->showScrollbar(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();

    mainLayout = CColumnLayoutBuilder::begin()->gap(3)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {0.7F, 1.F}})->commence();

    mainLayout->setMargin(3);
    mainLayout->setPositionMode(Hyprtoolkit::IElement::HT_POSITION_ABSOLUTE);
    mainLayout->setPositionFlag(Hyprtoolkit::IElement::HT_POSITION_FLAG_HCENTER, true);

    bg->addChild(scroll);
    scroll->addChild(mainLayout);

    auto title = CTextBuilder::begin() //
                     ->text("Controls")
                     ->fontSize({CFontSize::HT_FONT_H2})
                     ->color([] { return backend->getPalette()->m_colors.text; })
                     ->commence();
    title->setTooltip("Example tooltip!! Woo!");

    auto hr = CRectangleBuilder::begin() //
                  ->color([] { return CHyprColor{backend->getPalette()->m_colors.text.darken(0.65)}; })
                  ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {0.5F, 9.F}})
                  ->commence();

    hr->setMargin(4);

    auto button1 = CButtonBuilder::begin()
                       ->label("Secret")
                       ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->onMainClick([](SP<CButtonElement>) { toggleVisibilityOfSecretSlider(); })
                       ->commence();

    auto button2 = CButtonBuilder::begin()
                       ->label("Popup")
                       ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->onMainClick([](SP<CButtonElement>) { openPopup(); })
                       ->commence();

    auto button3 = CButtonBuilder::begin()
                       ->label("Select textbox")
                       ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->onMainClick([](SP<CButtonElement>) { selectTextbox(); })
                       ->commence();

    auto button4 = CButtonBuilder::begin()
                       ->label("Show text")
                       ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->onMainClick([](SP<CButtonElement>) { toggleTextVisibility(); })
                       ->commence();

    auto button5 = CButtonBuilder::begin()
                       ->label("Show context menu")
                       ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->onMainClick([](SP<CButtonElement>) { openContextMenu(); })
                       ->commence();

    auto checkbox  = stretchLayout("checkbox 1", CCheckboxBuilder::begin()->commence());
    auto checkbox2 = stretchLayout("checkbox 2", CCheckboxBuilder::begin()->commence());

    auto radio1 = CCheckboxBuilder::begin()->label("first")->style(HT_CHECKBOX_STYLE_RADIO)->toggled(true)->commence();
    auto radio2 = CCheckboxBuilder::begin()->label("second")->style(HT_CHECKBOX_STYLE_RADIO)->commence();
    auto radio3 = CCheckboxBuilder::begin()->label("third")->style(HT_CHECKBOX_STYLE_RADIO)->commence();

    auto radioGroup = CRadioGroup::create();
    radioGroup->add(radio1);
    radioGroup->add(radio2);
    radioGroup->add(radio3);

    auto radioRow = CRowLayoutBuilder::begin()->gap(8)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    radioRow->addChild(radio1);
    radioRow->addChild(radio2);
    radioRow->addChild(radio3);

    auto spinbox = CSpinboxBuilder::begin()
                       ->label("Spinbox")
                       ->items({"Hello", "World", "Amongus"})
                       ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                       ->fill(true)
                       ->commence();

    auto slider = stretchLayout("Slider", CSliderBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {0.5F, SLIDER_HEIGHT}})->commence());

    auto slider2 = stretchLayout(
        "Big Slider", CSliderBuilder::begin()->max(10000)->val(2500)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {0.5F, SLIDER_HEIGHT}})->commence());

    auto progress = stretchLayout(
        "Progress", CProgressBarBuilder::begin()->value(0.42F)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {0.5F, 14.F}})->commence());

    auto combo = stretchLayout(
        "Combo",
        CComboboxBuilder::begin()
            ->items({"According", "to",  "all",  "known", "laws",   "of",    "aviation", "there",   "is",   "no",    "way",  "that", "a",      "bee",   "should", "be",
                     "able",      "to",  "fly.", "its",   "wings",  "are",   "too",      "small",   "to",   "get",   "its",  "fat",  "little", "body",  "off",    "the",
                     "ground.",   "the", "bee",  "of",    "course", "flies", "anyways,", "because", "bees", "don't", "care", "what", "humans", "think", "is",     "impossible."})
            ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {0.3F, 25.F}})
            ->commence());

    textbox = CTextboxBuilder::begin()
                  ->defaultText("")
                  ->placeholder("placeholder")
                  ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {150.F, 60.F}})
                  ->multiline(true)
                  ->commence();

    auto textboxCont = stretchLayout("Textbox", textbox);

    auto text = CTextBuilder::begin()
                    ->text("This is a link test: <a href=\"https://hypr.land\">click me</a>! Test overflow as well woo woo woo woo woo woo woo woo I am vaxry")
                    ->commence();
    text->setTooltip("Example tooltip!");

    hiddenSlider = CSliderBuilder::begin()->max(100)->val(69)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, SLIDER_HEIGHT}})->commence();
    hiddenText   = CTextBuilder::begin()
                     ->text("hi hi overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow overflow")
                     ->commence();

    auto rowl = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    rowl->addChild(CTextBuilder::begin()->text("hello this will be ellipsized woooo oooo ooo oo oo oo oo o oo")->commence());

    mainLayout->addChild(title);
    mainLayout->addChild(hr);
    mainLayout->addChild(button1);
    mainLayout->addChild(button2);
    mainLayout->addChild(button3);
    mainLayout->addChild(button4);
    mainLayout->addChild(button5);
    mainLayout->addChild(checkbox);
    mainLayout->addChild(checkbox2);
    mainLayout->addChild(radioRow);
    mainLayout->addChild(spinbox);
    mainLayout->addChild(slider);
    mainLayout->addChild(slider2);
    mainLayout->addChild(progress);
    mainLayout->addChild(combo);
    mainLayout->addChild(textboxCont);
    mainLayout->addChild(text);
    mainLayout->addChild(rowl);
    mainLayout->addChild(absoluteChildren());

    auto iconDesc = backend->systemIcons()->lookupIcon("action-unavailable-symbolic");
    if (!iconDesc->exists())
        iconDesc = backend->systemIcons()->lookupIcon("action-unavailable");
    if (iconDesc->exists())
        mainLayout->addChild(CImageBuilder::begin()->icon(iconDesc)->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {40, 40}})->commence());

    window->m_events.closeRequest.listenStatic([w = WP<IWindow>{window}] {
        w->close();
        backend->destroy();
    });

    window->open();

    backend->enterLoop();

    return 0;
}
