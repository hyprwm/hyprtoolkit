#include "OptionList.hpp"

#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/ScrollArea.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/system/Icons.hpp>

#include "../core/InternalBackend.hpp"
#include "../element/Element.hpp"
#include "../element/checkbox/Checkbox.hpp"
#include "../element/combobox/Combobox.hpp"

#include <algorithm>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

constexpr float     ROW_HEIGHT       = 28.F;
constexpr float     ROW_PAD          = 6.F;
constexpr float     ROW_GAP          = 8.F;
constexpr float     ICON_SIZE        = 16.F;
constexpr float     ARROW_SIZE       = 12.F;
constexpr float     SEPARATOR_HEIGHT = 9.F;
constexpr float     LIST_PAD         = 4.F;

static SP<IElement> makeSeparator() {
    const auto CONTAINER = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, SEPARATOR_HEIGHT}})->commence();
    const auto LINE      = CRectangleBuilder::begin()
                               ->color([] { return g_palette->m_colors.alternateBase; })
                               ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, 1.F}})
                               ->commence();

    LINE->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    LINE->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);
    CONTAINER->addChild(LINE);

    return CONTAINER;
}

static bool hasIcon(const SOption& option) {
    return option.icon && option.icon->exists();
}

// a checkbox takes the icon's place
static bool hasIconSlot(const SOption& option) {
    return option.checked.has_value() || hasIcon(option);
}

static SP<IElement> makeIcon(const SOption& option) {
    const auto SIZE = CDynamicSize{CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {ICON_SIZE, ICON_SIZE}};

    // keeps the names in line with the ones that have an icon
    if (!hasIcon(option))
        return CNullBuilder::begin()->size(CDynamicSize{SIZE})->commence();

    return CImageBuilder::begin()->icon(option.icon)->size(CDynamicSize{SIZE})->commence();
}

static SP<IElement> makeSubmenuArrow() {
    return CDropdownHandleElement::create(SDropdownHandleData{
        .size  = {CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {ARROW_SIZE, ARROW_SIZE}},
        .color = [] { return g_palette->m_colors.text; },
        .right = true,
    });
}

COptionList::COptionList(SOptionListData&& data) : m_data(std::move(data)) {
    const bool HAS_ICONS = std::ranges::any_of(m_data.options, hasIconSlot);

    const auto BACKGROUND = CRectangleBuilder::begin()
                                ->color([] { return g_palette->m_colors.background; })
                                ->borderColor([] { return g_palette->m_colors.alternateBase; })
                                ->borderThickness(1)
                                ->rounding(g_palette->m_vars.bigRounding)
                                ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                                ->commence();

    const auto SCROLL = CScrollAreaBuilder::begin()->scrollY(true)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();

    m_layout = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();
    m_layout->setMargin(LIST_PAD);

    BACKGROUND->addChild(SCROLL);
    SCROLL->addChild(m_layout);

    for (size_t i = 0; i < m_data.options.size(); ++i) {
        m_layout->addChild(m_data.options.at(i).separator ? makeSeparator() : makeRow(i, HAS_ICONS));
    }

    m_element = BACKGROUND;
}

SP<CCheckboxElement> COptionList::makeCheckbox(const SOption& option) {
    return CCheckboxElement::create(SCheckboxData{
        .toggled      = option.checked.value_or(false),
        .style        = option.checkStyle,
        .size         = {CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {ICON_SIZE, ICON_SIZE}},
        .interactable = false,
    });
}

SP<IElement> COptionList::makeRow(size_t index, bool withIcon) {
    const auto& OPTION = m_data.options.at(index);

    auto        row = makeShared<SRow>();
    row->index      = index;

    row->background = CRectangleBuilder::begin()
                          ->color([row = WP<SRow>{row}] {
                              const auto BASE = g_palette->m_colors.base;
                              return row && (row->hovered || row->highlighted) ? BASE.brighten(0.05F) : CHyprColor{BASE.asRGB(), 0.F};
                          })
                          ->rounding(g_palette->m_vars.smallRounding)
                          ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, ROW_HEIGHT}})
                          ->commence();

    const auto CONTENT = CRowLayoutBuilder::begin()->gap(ROW_GAP)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    CONTENT->setMargin(ROW_PAD);

    if (OPTION.checked.has_value())
        row->checkbox = makeCheckbox(OPTION);

    if (withIcon)
        CONTENT->addChild(row->checkbox ? SP<IElement>{row->checkbox} : makeIcon(OPTION));

    const auto TEXT = CTextBuilder::begin()->text(std::string{OPTION.name})->markup(m_data.markup)->color([] { return g_palette->m_colors.text; })->commence();
    CONTENT->addChild(TEXT);

    if (OPTION.submenu) {
        // pushes the arrow to the right
        TEXT->setGrow(true);
        CONTENT->addChild(makeSubmenuArrow());
    }

    row->background->addChild(CONTENT);
    row->background->setReceivesMouse(true);

    // the popup can outlive the rows by a bit, while it's closing
    row->background->setMouseEnter([this, row = WP<SRow>{row}](const Vector2D&) {
        if (!row)
            return;

        row->hovered = true;
        row->background->refreshColors();

        if (m_data.onHovered)
            m_data.onHovered(row->index);
    });

    row->background->setMouseLeave([row = WP<SRow>{row}] {
        if (!row)
            return;

        row->hovered = false;
        row->pressed = false;
        row->background->refreshColors();
    });

    // rows are ours, so we're alive if the row is
    row->background->setMouseButton([this, row = WP<SRow>{row}](Input::eMouseButton button, bool down) {
        if (!row || button != Input::MOUSE_BUTTON_LEFT)
            return;

        if (down) {
            row->pressed = true;
            return;
        }

        if (!row->pressed)
            return;

        row->pressed = false;

        if (m_data.onActivated)
            m_data.onActivated(row->index);
    });

    m_rows.emplace_back(row);
    return row->background;
}

SP<IElement> COptionList::element() const {
    return m_element;
}

size_t COptionList::rows() const {
    return m_rows.size();
}

Vector2D COptionList::size() const {
    const auto SIZE = m_layout->measure();
    return {std::max(SIZE.x, sc<double>(m_data.minWidth)), std::min(SIZE.y, sc<double>(m_data.maxHeight))};
}

SP<COptionList::SRow> COptionList::rowFor(size_t index) const {
    const auto IT = std::ranges::find_if(m_rows, [index](const auto& row) { return row->index == index; });
    return IT == m_rows.end() ? nullptr : *IT;
}

std::optional<CBox> COptionList::optionBox(size_t index) const {
    const auto ROW = rowFor(index);
    if (!ROW)
        return std::nullopt;

    return ROW->background->impl->position.copy().expand(LIST_PAD);
}

void COptionList::setChecked(size_t index, bool checked) {
    const auto ROW = rowFor(index);
    if (!ROW || !ROW->checkbox)
        return;

    ROW->checkbox->setState(checked);
}

void COptionList::highlight(std::optional<size_t> index) {
    for (const auto& row : m_rows) {
        const bool HIGHLIGHTED = row->index == index;
        if (row->highlighted == HIGHLIGHTED)
            continue;

        row->highlighted = HIGHLIGHTED;
        row->background->refreshColors();
    }
}
