#pragma once

#include <hyprutils/math/Vector2D.hpp>

#include "../helpers/Memory.hpp"

#include <functional>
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
    };

    struct SOptionListData {
        std::vector<SOption> options;
        bool                 markup = false;

        // scrolls past it
        float                       maxHeight = 600.F;
        float                       minWidth  = 0.F;

        std::function<void(size_t)> onActivated; // with the index in options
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

      private:
        struct SRow {
            size_t                index = 0;
            SP<CRectangleElement> background;

            bool                  hovered = false;

            // releases only count after a press on the same row
            bool pressed = false;
        };

        SP<IElement>          makeRow(size_t index, bool withIcon);

        SOptionListData       m_data;
        SP<IElement>          m_element;
        SP<IElement>          m_layout;
        std::vector<SP<SRow>> m_rows;
    };
}
