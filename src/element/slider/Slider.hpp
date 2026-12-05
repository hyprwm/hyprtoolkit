#pragma once

#include <hyprtoolkit/element/Slider.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/element/Null.hpp>

#include "../../helpers/Memory.hpp"

namespace Hyprtoolkit {

    struct SSliderData {
        float                                                                         min = 0, max = 100, current = 50;
        bool                                                                          snapInt = true;
        std::function<void(Hyprutils::Memory::CSharedPointer<CSliderElement>, float)> onChanged;
        std::function<void(Hyprutils::Memory::CSharedPointer<CSliderElement>, float)> onReleased;
        CDynamicSize                                                                  size{CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {}};
        bool                                                                          showLabel = false;
    };

    struct SSliderImpl {
        SSliderData               data;

        WP<CSliderElement>        self;

        void                      updateValue();
        void                      endDrag();

        std::string               valueAsText();
        void                      setPercentage(float percentage);
        void                      refreshValue();
        void                      normalizeValue();
        float                     percentage() const;
        float                     maxLabelSize();

        SP<CRowLayoutElement>     layout;
        SP<CRectangleElement>     background;
        SP<CRectangleElement>     foreground;
        SP<CTextElement>          valueText;
        SP<CNullElement>          textContainer;

        bool                      dragging = false;
        Hyprutils::Math::Vector2D lastPosLocal;

        bool                      labelChanged = true;
    };
}
