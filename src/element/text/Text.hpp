
#pragma once

#include <hyprtoolkit/element/Text.hpp>
#include <pango/pangocairo.h>

#include <mutex>
#include <atomic>

#include "../../helpers/Memory.hpp"
#include "../../helpers/Signal.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../core/AnimatedVariable.hpp"
#include "../../resource/assetCache/AssetCacheEntry.hpp"

namespace Hyprtoolkit::Asset {
    struct STextCacheKey;
}

namespace Hyprtoolkit {
    struct STextData {
        std::string                              text;
        bool                                     markup     = true;
        std::string                              fontFamily = g_palette ? g_palette->m_vars.fontFamily : "Sans Serif";
        CFontSize                                fontSize{CFontSize::HT_FONT_TEXT};
        eFontAlignment                           align       = HT_FONT_ALIGN_LEFT;
        colorFn                                  color       = [] { return g_palette->m_colors.text; };
        float                                    a           = 1.F;
        bool                                     noEllipsize = false;
        std::optional<Hyprutils::Math::Vector2D> clampSize;
        CDynamicSize                             size{CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}};
        std::function<void()>                    callback; // called after resource is loaded
        bool                                     async = false;
        std::optional<bool>                      interactable;
        bool                                     selectable = false;
    };

    // behind what's selected, in textboxes too
    CHyprColor selectionColor();

    struct STextLink {
        uint64_t                 begin = 0, end = 0; // in the shown text, not its markup
        std::string              link;
        Hyprutils::Math::CRegion region;
    };

    struct SPangoData {
        PangoLayout*  layout;
        PangoContext* context;

        SPangoData();
        SPangoData(PangoLayout* layout, PangoContext* context);
        SPangoData(const SPangoData&) = delete;
        SPangoData(SPangoData&&) noexcept;
        SPangoData& operator=(const SPangoData&) = delete;
        SPangoData& operator=(SPangoData&&) noexcept;

        void        ref() const;
        void        unref() const;

        ~SPangoData();
    };

    struct STextImpl {
        STextData                                                                                      data;

        std::string                                                                                    parsedText;
        std::vector<STextLink>                                                                         parsedLinks;
        STextLink*                                                                                     hoveredTextLink = nullptr;
        STextLink*                                                                                     pressedTextLink = nullptr;

        WP<CTextElement>                                                                               self;

        float                                                                                          lastScale       = 1.F;
        bool                                                                                           needsTexRefresh = false, newTex = false;

        SPangoData                                                                                     pangoData;

        SP<IRendererTexture>                                                                           tex;
        SP<IRendererTexture>                                                                           oldTex; // while loading a new one
        PHLANIMVAR<CHyprColor>                                                                         color;
        SP<Hyprutils::Animation::SAnimationPropertyConfig>                                             colorAnimationConfig;
        SP<Asset::CAssetCacheEntry>                                                                    pendingEntry; // tex is coming from here
        CHyprSignalListener                                                                            pendingEntryListener;
        Hyprutils::Math::Vector2D                                                                      size;

        // where the texture was drawn last, which can be past our box, e.g. before the new one is there
        Hyprutils::Math::CBox                                                                          paintedBox;

        Hyprutils::Math::Vector2D                                                                      lastCursorPos;

        // offsets in the shown text. It goes from where the mouse was pressed, which can be the end of it
        size_t                                                                                         selectAnchor = 0, selectHead = 0;
        bool                                                                                           selecting    = false; // the mouse is down
        Hyprutils::Math::Vector2D                                                                      pressPos;

        bool                                                                                           waitingForTex         = false;
        bool                                                                                           colorAnimationEnabled = false;
        bool                                                                                           renderColorAtPaint    = false;

        Hyprutils::Math::CBox                                                                          getCharBox(size_t offset);
        std::vector<Hyprutils::Math::CBox>                                                             getRangeBoxes(size_t begin, size_t end); // one per line, more if directions are mixed
        std::optional<size_t>                                                                          vecToOffset(const Hyprutils::Math::Vector2D& vec);
        float                                                                                          getCursorPos(size_t offset);
        float                                                                                          getCursorPos(const Hyprutils::Math::Vector2D& click);
        Hyprutils::Math::Vector2D                                                                      unscale(const Hyprutils::Math::Vector2D& x);
        void                                                                                           setPangoData();
        void                                                                                           setPangoFont();
        void                                                                                           setPangoAlign();
        void                                                                                           setPangoText();
        void                                                                                           setPangoEllipsize();
        void                                                                                           updateScale();
        void                                                                                           scheduleTexRefresh();
        void                                                                                           renderTex();
        void                                                                                           useCacheEntry(const SP<Asset::CAssetCacheEntry>& entry);
        void                                                                                           postTexLoad(SP<Asset::CAssetCacheEntry> entry);
        Hyprgraphics::CTextResource::STextResourceData                                                 resourceData();
        Asset::STextCacheKey                                                                           cacheKey(const Hyprgraphics::CTextResource::STextResourceData& resData);
        void                                                                                           parseText();
        void                                                                                           recheckTextBoxes();
        void                                                                                           onMouseButton(const Input::SMouseButtonEvent& ev);
        void                                                                                           onMouseMove(const Hyprutils::Math::Vector2D& pos);
        void                                                                                           onKey(const Input::SKeyboardKeyEvent& ev);
        std::string_view                                                                               shownText();
        void                                                                                           select(size_t anchor, size_t head);
        std::pair<size_t, size_t>                                                                      selection(); // begin and end, the same if there's none
        bool                                                                                           hasSelection();
        std::pair<size_t, size_t>                                                                      wordAt(const Hyprutils::Math::Vector2D& pos);
        Hyprutils::Math::CBox                                                                          textBox(); // where the text is drawn, which isn't all of our box
        Hyprutils::Math::Vector2D                                                                      applyClampSize(Hyprutils::Math::Vector2D);
        Hyprutils::Math::Vector2D                                                                      naturalSize();
        Hyprutils::Math::Vector2D                                                                      naturalPixelSize();
        bool boxChangeAffectsTexture(const Hyprutils::Math::Vector2D& oldBox, const Hyprutils::Math::Vector2D& newBox);

        friend class CTextboxElement;
        friend struct STextboxImpl;
    };
}
