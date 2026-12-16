#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"

#include <hyprutils/memory/UniquePtr.hpp>

namespace Hyprgraphics {
    class CPixelBuffer;
}

namespace Hyprtoolkit {

    struct SCanvasData;
    struct SCanvasImpl;
    class CCanvasElement;

    struct SCanvasDrawDetails {
        // in pixels, relative to the canvas. It was cleared to transparent, and only it is uploaded, so draw inside of it.
        Hyprutils::Math::CBox region;

        // of the window, pixels = logical * scale
        float scale = 1.F;
    };

    /*
        Draws a region of the canvas into its pixels: premultiplied ARGB8888, at the scale of the window.
        Don't change the element from here.
    */
    using canvasDrawFn = std::function<void(Hyprgraphics::CPixelBuffer& buffer, const SCanvasDrawDetails& details)>;

    class CCanvasBuilder {
      public:
        ~CCanvasBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CCanvasBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CCanvasBuilder>        draw(canvasDrawFn&&);
        Hyprutils::Memory::CSharedPointer<CCanvasBuilder>        size(CDynamicSize&&);

        Hyprutils::Memory::CSharedPointer<CCanvasElement>        commence();

      private:
        Hyprutils::Memory::CWeakPointer<CCanvasBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SCanvasData>  m_data;
        Hyprutils::Memory::CWeakPointer<CCanvasElement> m_element;

        CCanvasBuilder() = default;

        friend class CCanvasElement;
    };

    // drawn on the cpu, at the scale of the window
    class CCanvasElement : public IElement {
      public:
        virtual ~CCanvasElement() = default;

        Hyprutils::Memory::CSharedPointer<CCanvasBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                 size();

        // draw it again, or only a region of it, before the next frame. Resizing and colors changing do this on their own.
        void redraw();
        void redraw(const Hyprutils::Math::CBox& region);

      private:
        CCanvasElement(const SCanvasData& data);
        static Hyprutils::Memory::CSharedPointer<CCanvasElement> create(const SCanvasData& data);

        void                                                     replaceData(const SCanvasData& data);
        bool                                                     updateSurface();
        void                                                     drawPending();

        virtual void                                             paint();
        virtual void                                             reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D>         preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D>         minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual std::optional<Hyprutils::Math::Vector2D>         maximumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                             positioningDependsOnChild();
        virtual void                                             recheckColor();

        Hyprutils::Memory::CUniquePointer<SCanvasImpl>           m_impl;

        friend class CCanvasBuilder;
    };
};
