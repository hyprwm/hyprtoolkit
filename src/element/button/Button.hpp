#pragma once

#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include "../../helpers/Memory.hpp"
#include "../../core/InternalBackend.hpp"

namespace Hyprtoolkit {
    struct SButtonData {
        std::string                                                            label      = "Click me";
        SP<ISystemIconDescription>                                             icon       = nullptr;
        bool                                                                   markup     = true;
        bool                                                                   noBorder   = false;
        bool                                                                   noBg       = false;
        bool                                                                   accent     = false;
        bool                                                                   ellipsize  = false;
        bool                                                                   enabled    = true;
        std::string                                                            fontFamily = g_palette ? g_palette->m_vars.fontFamily : "Sans Serif";
        CFontSize                                                              fontSize   = {CFontSize::HT_FONT_TEXT};
        eFontAlignment                                                         alignText  = HT_FONT_ALIGN_CENTER;
        std::function<void(Hyprutils::Memory::CSharedPointer<CButtonElement>)> onMainClick;
        std::function<void(Hyprutils::Memory::CSharedPointer<CButtonElement>)> onRightClick;
        CDynamicSize                                                           size{CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}};
    };

    struct SButtonImpl {
        SButtonData           data;

        WP<CButtonElement>    self;
        SP<CRectangleElement> background;
        SP<CTextElement>      label;
        SP<CImageElement>     image;

        bool                  labelChanged = true;
        bool                  hovered      = false;

        // the icon if there is one, the label otherwise
        void updateContent();
    };
}
