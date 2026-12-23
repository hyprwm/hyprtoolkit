#include "GLTexture.hpp"
#include "OpenGL.hpp"

#include "../../core/InternalBackend.hpp"
#include "../../core/BackendContext.hpp"
#include "../../resource/AsyncCallback.hpp"

using namespace Hyprtoolkit;

CGLTexture::CGLTexture() {
    if (g_backendServices)
        m_lifetime = g_backendServices->lifetime;
}

void CGLTexture::attachAsync(WP<CGLTexture> self, ASP<Hyprgraphics::IAsyncResource> resource) {
    if (resource->m_ready) {
        m_resource = resource;
        uploadOnContext(self);
        return;
    }

    onResourceFinished(resource, [self, resource, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}] {
        // backend may have been torn down between enqueue and finish (shutdown
        // race). dropping the upload is safe: the texture is either gone too
        // (lock fails below) or about to be.
        const auto SELF = self.lock();
        if (!SELF || !lifetime)
            return;

        SELF->m_resource = resource;
        SELF->uploadOnContext(SELF);
    });
}

void CGLTexture::uploadOnContext(WP<CGLTexture> self) {
    if (g_openGL && g_openGL->m_borrowedContext && !g_openGL->m_window) {
        g_openGL->enqueueGL([self] {
            if (const auto locked = self.lock())
                locked->upload();
        });
        return;
    }

    if (g_openGL)
        g_openGL->makeEGLCurrent();
    upload();
}

CGLTexture::~CGLTexture() {
    destroy();
}

void CGLTexture::upload() {
    const auto BUFFER     = m_resource->m_asset.buffer;
    const auto PIXEL_SIZE = m_resource->m_asset.pixelSize;

    m_resource.reset();

    if (!BUFFER) {
        // empty text has no pixels, but is still as tall as a line. Without a size, it failed
        if (PIXEL_SIZE == Vector2D{})
            g_logger->log(HT_LOG_ERROR, "Resource invalid: failed to load, renderer will ignore");

        m_size = PIXEL_SIZE;
        allocate();
        m_type = TEXTURE_INVALID;
        return;
    }

    m_type = TEXTURE_RGBA;

    createFrom(*BUFFER);
}

void CGLTexture::createFrom(Hyprgraphics::CPixelBuffer& buffer) {
    m_size = buffer.size();

    allocate();
    bind();

    GLCALL(glTexParameteri(m_target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GLCALL(glTexImage2D(m_target, 0, GL_RGBA, m_size.x, m_size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr));

    uploadRegion(buffer, CBox{{}, m_size});
}

void CGLTexture::uploadRegion(Hyprgraphics::CPixelBuffer& buffer, const CRegion& region) {
    constexpr size_t BYTES_PER_PIXEL = 4;

    const auto       FORMAT    = buffer.format();
    const bool       BGR_ORDER = FORMAT == Hyprgraphics::PIXEL_FORMAT_ARGB8888 || FORMAT == Hyprgraphics::PIXEL_FORMAT_XRGB8888;

    bind();

    // uploaded as RGBA, so swap the channels back for BGR, and ignore X
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_SWIZZLE_R, BGR_ORDER ? GL_BLUE : GL_RED));
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_SWIZZLE_B, BGR_ORDER ? GL_RED : GL_BLUE));
    GLCALL(glTexParameteri(m_target, GL_TEXTURE_SWIZZLE_A, buffer.hasAlpha() ? GL_ALPHA : GL_ONE));

    GLCALL(glPixelStorei(GL_UNPACK_ROW_LENGTH, buffer.stride() / BYTES_PER_PIXEL));

    region.copy().intersect(CBox{{}, m_size}).forEachRect([&](const auto& rect) {
        const auto DATA = buffer.data().data() + (rect.y1 * buffer.stride()) + (rect.x1 * BYTES_PER_PIXEL);
        GLCALL(glTexSubImage2D(m_target, 0, rect.x1, rect.y1, rect.x2 - rect.x1, rect.y2 - rect.y1, GL_RGBA, GL_UNSIGNED_BYTE, DATA));
    });

    GLCALL(glPixelStorei(GL_UNPACK_ROW_LENGTH, 0));
    GLCALL(glBindTexture(m_target, 0));
}

size_t CGLTexture::id() {
    return m_texID;
}

IRendererTexture::eTextureType CGLTexture::type() {
    return TEXTURE_GL;
}

void CGLTexture::destroy() {
    if (!m_lifetime) {
        m_texID     = 0;
        m_allocated = false;
        return;
    }

    if (m_allocated && g_openGL && g_openGL->m_borrowedContext && !g_openGL->contextCurrent()) {
        const auto texture = m_texID;
        g_openGL->enqueueGL([texture] { glDeleteTextures(1, &texture); });
        m_texID     = 0;
        m_allocated = false;
        return;
    }

    if (g_openGL)
        g_openGL->makeEGLCurrent();

    if (m_allocated) {
        GLCALL(glDeleteTextures(1, &m_texID));
        m_texID = 0;
    }
    m_allocated = false;
}

void CGLTexture::releaseFromRenderer() {
    if (m_allocated)
        glDeleteTextures(1, &m_texID);
    m_texID     = 0;
    m_allocated = false;
    m_type      = TEXTURE_INVALID;
}

void CGLTexture::allocate() {
    if (!m_allocated)
        GLCALL(glGenTextures(1, &m_texID));
    m_allocated = true;
}

void CGLTexture::bind() {
    GLCALL(glBindTexture(m_target, m_texID));
}

eImageFitMode CGLTexture::fitMode() {
    return m_fitMode;
}

Vector2D CGLTexture::size() {
    return m_size;
}
