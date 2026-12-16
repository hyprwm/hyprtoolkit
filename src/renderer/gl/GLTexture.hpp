#pragma once

#include <hyprutils/math/Misc.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprgraphics/resource/resources/AsyncResource.hpp>

#include "GL.hpp"

#include <cstdint>

#include "../RendererTexture.hpp"
#include "../../helpers/Memory.hpp"

namespace Hyprutils::Math {
    class CRegion;
}

namespace Hyprtoolkit {
    struct SBackendLifetime;
    enum eGLTextureType : uint8_t {
        TEXTURE_INVALID,  // Invalid
        TEXTURE_RGBA,     // 4 channels
        TEXTURE_RGBX,     // discard A
        TEXTURE_EXTERNAL, // EGLImage
    };

    class CTimer;

    class CGLTexture : public IRendererTexture {
      public:
        CGLTexture();
        virtual ~CGLTexture();

        virtual size_t                    id();
        virtual eTextureType              type();
        virtual void                      destroy();
        virtual eImageFitMode             fitMode();
        virtual Hyprutils::Math::Vector2D size();

        // attaches an async resource. uploads immediately if ready, otherwise
        // arms a listener that runs upload() when the resource is ready. self is
        // captured weakly so the listener becomes a no-op if the texture is
        // destroyed before the resource finishes loading.
        void                              attachAsync(WP<CGLTexture> self, ASP<Hyprgraphics::IAsyncResource> resource);

        eGLTextureType                    m_type      = TEXTURE_RGBA;
        GLenum                            m_target    = GL_TEXTURE_2D;
        bool                              m_allocated = false;
        GLuint                            m_texID     = 0;
        eImageFitMode                     m_fitMode   = IMAGE_FIT_MODE_STRETCH;
        Hyprutils::Math::Vector2D         m_size      = {}; // upright
        Hyprutils::Math::eTransform       m_transform = Hyprutils::Math::HYPRUTILS_TRANSFORM_NORMAL;

        ASP<Hyprgraphics::IAsyncResource> m_resource;
        WP<SBackendLifetime>              m_lifetime;

        void                              upload();
        void                              uploadOnContext(WP<CGLTexture> self);
        void                              releaseFromRenderer();
        void                              allocate();
        void                              bind();

        // allocates storage with the size of the buffer, and uploads all of it
        void createFrom(Hyprgraphics::CPixelBuffer& buffer);

        // uploads a region of the buffer, which has to have the same size as the texture
        void uploadRegion(Hyprgraphics::CPixelBuffer& buffer, const Hyprutils::Math::CRegion& region);
    };
};
