#pragma once

#include <hyprtoolkit/element/Checkbox.hpp>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Vector2D.hpp>

#include "../helpers/Memory.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Hyprtoolkit {
    class IElement;
    class CRectangleElement;
    class ISystemIconDescription;

    struct SOption {
        std::string                name;
        SP<ISystemIconDescription> icon;

        // a line between groups of options, can't be picked
        bool separator = false;

        // set: a checkbox in the icon's place
        std::optional<bool> checked;
        eCheckboxStyle      checkStyle = HT_CHECKBOX_STYLE_CHECKMARK;

        // an arrow on the right, at more options
        bool submenu = false;
    };

    struct SOptionListData {
        std::vector<SOption> options;
        bool                 markup = false;

        // scrolls past it
        float maxHeight = 600.F;
        float minWidth  = 0.F;

        // with the index in options
        std::function<void(size_t)> onActivated;
        std::function<void(size_t)> onHovered;
    };

    // rows of options to pick one from, the look of context menus and dropdowns
    class COptionList {
      public:
        COptionList(SOptionListData&& data);
        ~COptionList() = default;

        SP<IElement> element() const;
        size_t       rows() const;

        // what a popup with it should be sized to
        Hyprutils::Math::Vector2D size() const;

        // where an option is, logical, with the list's padding around it. Opening a list next to it lines their rows up. Empty for a separator
        std::optional<Hyprutils::Math::CBox> optionBox(size_t index) const;

        // keeps an option lit without the pointer on it, e.g. while its submenu is open
        void highlight(std::optional<size_t> index);

        // e.g. an option toggled without closing the list
        void setChecked(size_t index, bool checked);

      private:
        struct SRow {
            size_t                index = 0;
            SP<CRectangleElement> background;

            SP<CCheckboxElement>  checkbox;

            bool                  hovered     = false;
            bool                  highlighted = false;

            // releases only count after a press on the same row
            bool pressed = false;
        };

        SP<IElement>                makeRow(size_t index, bool withIcon);
        SP<SRow>                    rowFor(size_t index) const;

        static SP<CCheckboxElement> makeCheckbox(const SOption& option);

        SOptionListData             m_data;
        SP<IElement>                m_element;
        SP<IElement>                m_layout;
        std::vector<SP<SRow>>       m_rows;
    };
}
