#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"
#include "../types/ImageTypes.hpp"
#include "../types/CornerRadii.hpp"

#include <hyprgraphics/resource/AsyncResourceGatherer.hpp>
#include <hyprgraphics/resource/resources/ImageResource.hpp>

namespace Hyprtoolkit {

    class IRendererTexture;
    struct SImageImpl;
    struct SImageData;
    class CImageElement;
    class ISystemIconDescription;
    class IScreencopyFrame;

    struct SImageLoadEvent {
        bool success = false;

        // of what was loaded, e.g. an svg at the size it was rendered at. Not set if it failed
        Hyprutils::Math::Vector2D pixelSize;
    };

    using imageLoadedFn = std::function<void(Hyprutils::Memory::CSharedPointer<CImageElement>, const SImageLoadEvent&)>;

    class CImageBuilder {
      public:
        ~CImageBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CImageBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        path(std::string&&);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        icon(const Hyprutils::Memory::CSharedPointer<ISystemIconDescription>&);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        data(std::vector<uint8_t>&& data);
        // the same, but images of the same key are the same image: they share their texture, and it's there right away
        // if one of them still shows it. E.g. an url, with the size it was fetched at
        Hyprutils::Memory::CSharedPointer<CImageBuilder> data(std::vector<uint8_t>&& data, std::string&& cacheKey);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        screencopy(const Hyprutils::Memory::CSharedPointer<IScreencopyFrame>&);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        a(float);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        fitMode(eImageFitMode);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        sync(bool);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        animate(bool); // play animated images (default), or show their first frame
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        rounding(int);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        rounding(const SCornerRadii&);
        Hyprutils::Memory::CSharedPointer<CImageBuilder>        size(CDynamicSize&&);

        // after the image was loaded or failed to load, from an idle. Again for every reload, e.g. a new source or an svg at a new size
        Hyprutils::Memory::CSharedPointer<CImageBuilder> onLoaded(imageLoadedFn&&);

        Hyprutils::Memory::CSharedPointer<CImageElement> commence();

      private:
        Hyprutils::Memory::CWeakPointer<CImageBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SImageData>  m_data;
        Hyprutils::Memory::CWeakPointer<CImageElement> m_element;

        CImageBuilder() = default;

        friend class CImageElement;
    };

    class CImageElement : public IElement {
      public:
        virtual ~CImageElement() = default;

        Hyprutils::Memory::CSharedPointer<CImageBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                size();

      private:
        CImageElement(const SImageData& data);
        static Hyprutils::Memory::CSharedPointer<CImageElement> create(const SImageData& data);

        void                                                    replaceData(const SImageData& data);

        //
        virtual void                                     paint();
        virtual void                                     reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D> preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D> minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual std::optional<Hyprutils::Math::Vector2D> maximumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                     positioningDependsOnChild();
        virtual void                                     recheckColor();

        void                                             renderTex();

        Hyprutils::Memory::CUniquePointer<SImageImpl>    m_impl;

        friend class CImageBuilder;
    };
};
