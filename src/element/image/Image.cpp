#include "Image.hpp"

#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../core/BackendContext.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../system/Icons.hpp"
#include "../../system/IconStylesheet.hpp"
#include "../../resource/AsyncCallback.hpp"
#include "../../resource/AnimatedImage.hpp"
#include "../../resource/assetCache/AssetCache.hpp"
#include "../../renderer/RendererTexture.hpp"
#include "../../screencopy/WaylandScreencopyFrame.hpp"

#include "../Element.hpp"

using namespace Hyprtoolkit;

SP<CImageElement> CImageElement::create(const SImageData& data) {
    auto p          = SP<CImageElement>(new CImageElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    return p;
}

CImageElement::CImageElement(const SImageData& data) : IElement(), m_impl(makeUnique<SImageImpl>()) {
    m_impl->data = data;
}

void CImageElement::paint() {
    if (m_impl->failed)
        return;

    auto assetToUse = m_impl->cacheEntry;

    if (!assetToUse || !assetToUse->tex())
        assetToUse = m_impl->oldCacheEntry;

    if (!assetToUse || !assetToUse->tex()) {
        if (!m_impl->waitingForTex)
            renderTex();
        return;
    }

    if (impl->window)
        m_impl->lastScale = impl->window->scale();

    if (m_impl->scalable() && m_impl->preferredSvgSize() != m_impl->size && !m_impl->waitingForTex) {
        renderTex();
        assetToUse = m_impl->oldCacheEntry;
    }

    if (!assetToUse || !assetToUse->tex())
        return; // ???

    g_renderer->renderTexture({
        .box      = impl->position,
        .texture  = assetToUse->tex(),
        .a        = m_impl->data.a,
        .rounding = m_impl->data.rounding,
    });

    if (const auto ANIMATION = assetToUse->animation())
        ANIMATION->painted();
}

void CImageElement::renderTex() {
    const uint64_t GENERATION = ++m_impl->requestGeneration;
    m_impl->failed            = false;
    if (m_impl->cacheEntry && m_impl->cacheEntry->tex())
        m_impl->oldCacheEntry = m_impl->cacheEntry;
    m_impl->cacheEntry.reset();

    if (m_impl->data.screencopy) {
        m_impl->loadScreencopy();
        return;
    }

    // nothing to show yet, e.g. what it's of is still being fetched
    if (m_impl->data.data.empty() && m_impl->data.path.empty() && !m_impl->data.icon) {
        // what it showed before goes away
        if (m_impl->oldCacheEntry) {
            m_impl->oldCacheEntry.reset();
            impl->damageEntire();
        }

        return;
    }

    const auto CACHE_STR = m_impl->getCacheString();

    // embedded data has no identity unless it's given one, its buffer can be reused for another image
    const bool CACHEABLE = m_impl->data.data.empty() || !m_impl->data.cacheKey.empty();

    const auto ASSET = CACHEABLE ? Asset::assetCache()->get(CACHE_STR) : nullptr;
    if (ASSET) {
        g_logger->log(HT_LOG_DEBUG, "CImageElement: path {} was already cached, reusing entry", m_impl->data.path);
        m_impl->failed     = false;
        m_impl->cacheEntry = ASSET;
        m_impl->postImageScheduleRecalc();
        return;
    }

    const auto REQUEST  = makeShared<SImageLoadRequest>();
    REQUEST->generation = GENERATION;
    REQUEST->fitMode    = m_impl->data.fitMode;
    REQUEST->animate    = m_impl->data.animate;
    REQUEST->cacheEntry = makeShared<Asset::CAssetCacheEntry>(CACHE_STR);
    m_impl->cacheEntry  = REQUEST->cacheEntry;

    if (!m_impl->data.data.empty()) {
        // the resource only keeps a span, and the worker may outlive us or our data
        const auto DATA = makeAtomicShared<std::vector<uint8_t>>(m_impl->data.data);
        const auto SIZE = m_impl->preferredSvgSize();

        REQUEST->resource = makeAtomicShared<CImageResource>(*DATA, SIZE);
        REQUEST->resource->m_events.finished.listenStatic([DATA] { ; });

        m_impl->lastData = m_impl->data.data.data();
    } else if (!m_impl->data.icon) {
        const auto SIZE   = m_impl->preferredSvgSize();
        REQUEST->resource = makeAtomicShared<CImageResource>(m_impl->data.path, SIZE);
        REQUEST->path     = m_impl->data.path;
        m_impl->lastPath  = m_impl->data.path;

        if (m_impl->scalable() && (SIZE.x == 0 || SIZE.y == 0))
            return;
    } else {
        REQUEST->path     = reinterpretPointerCast<CSystemIconDescription>(m_impl->data.icon)->m_bestPath;
        m_impl->lastPath  = REQUEST->path;
        const auto SIZE   = m_impl->preferredSvgSize();
        REQUEST->resource = makeAtomicShared<CImageResource>(REQUEST->path, SIZE, SImageAdditionalData{.svgStylesheet = iconStylesheet(*g_palette)});

        if (SIZE.x == 0 || SIZE.y == 0)
            return;
    }

    if (CACHEABLE)
        Asset::assetCache()->cache(CACHE_STR, REQUEST->cacheEntry);

    m_impl->requests.emplace_back(REQUEST);

    m_impl->waitingForTex = true;

    ASP<IAsyncResource> resourceGeneric(REQUEST->resource);

    if (!m_impl->data.sync) {
        // attach listener before enqueueing to avoid missing the finished event
        onResourceFinished(resourceGeneric, [this, self = impl->self, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}, request = WP<SImageLoadRequest>{REQUEST}] {
            if (!self || !lifetime)
                return;

            if (const auto REQUEST = request.lock())
                m_impl->postImageLoad(REQUEST);
        });

        g_asyncResourceGatherer->enqueue(resourceGeneric);
    } else {
        g_asyncResourceGatherer->enqueue(resourceGeneric);
        g_asyncResourceGatherer->await(resourceGeneric);
        m_impl->postImageLoad(REQUEST);
    }
}

void SImageImpl::postImageLoad(const SP<SImageLoadRequest>& request) {
    if (!request || !request->resource || !request->cacheEntry)
        return;

    bool loaded = false;
    if (request->resource->m_asset.buffer) {
        ASP<IAsyncResource> resourceGeneric(request->resource);
        const auto          imageSize = request->resource->m_asset.pixelSize;

        const auto          MAX_SIZE = g_renderer->getMaxTextureSize();
        if (imageSize.x > MAX_SIZE || imageSize.y > MAX_SIZE) {
            request->cacheEntry->fail();
            g_logger->log(HT_LOG_ERROR, "Image: failed loading, image dimensions {}x{} exceed max texture size {}", (int)imageSize.x, (int)imageSize.y, MAX_SIZE);
        } else {
            const auto TEX = g_renderer->uploadTexture({.resource = resourceGeneric, .fitMode = request->fitMode});
            request->cacheEntry->texDone(TEX);

            if (request->animate)
                request->cacheEntry->setAnimation(CAnimatedImage::create(request->resource, TEX));

            loaded = true;
        }
    } else {
        request->cacheEntry->fail();
        g_logger->log(HT_LOG_ERROR, "Image: failed loading, hyprgraphics couldn't load asset {}", request->path);
    }

    const bool CURRENT = request->generation == requestGeneration;
    if (CURRENT) {
        cacheEntry = request->cacheEntry;
        failed     = !loaded;
        if (loaded)
            size = request->resource->m_asset.pixelSize;
    }

    std::erase(requests, request);

    if (CURRENT)
        postImageScheduleRecalc();
}

void SImageImpl::loadScreencopy() {
    const auto FRAME = dynamicPointerCast<CWaylandScreencopyFrame>(data.screencopy);
    const auto TEX   = FRAME ? FRAME->texture(data.fitMode) : nullptr;

    if (TEX)
        cacheEntry = makeShared<Asset::CAssetCacheEntry>("screencopy", TEX);
    else
        g_logger->log(HT_LOG_ERROR, "Image: failed loading, couldn't import a screencopy frame");

    failed = !TEX;
    postImageScheduleRecalc();
}

void SImageImpl::postImageScheduleRecalc() {
    waitingForTex = false;
    oldCacheEntry.reset();

    const auto ANIMATION = cacheEntry ? cacheEntry->animation() : nullptr;
    frameListener        = ANIMATION ? ANIMATION->m_events.frame.listen([this] { self->impl->damageEntire(); }) : nullptr;

    if (!failed) {
        if (cacheEntry && cacheEntry->tex())
            size = cacheEntry->tex()->size();
        self->impl->damageEntire();

        if (self->impl->window)
            self->impl->window->scheduleReposition(self);
    }

    if (!data.onLoaded)
        return;

    // this can be in a paint, and whoever is told might change or drop us
    g_backend->addIdle([this, self = self, event = SImageLoadEvent{.success = !failed, .pixelSize = failed ? Vector2D{} : size}] {
        // the callback could've been cleared since
        if (!self || !data.onLoaded)
            return;

        data.onLoaded(self.lock(), event);
    });
}

std::string SImageImpl::getCacheString() {
    // animations share their texture, so a still one can't share it with a playing one
    const auto STILL = data.animate ? "" : "-still";

    if (!data.data.empty()) {
        if (data.cacheKey.empty()) // uncacheable
            return std::format("data-{:x}", rc<uintptr_t>(data.data.data()));

        return std::format("data-{}-{}{}", data.cacheKey, sc<int>(data.fitMode), STILL);
    }

    if (!data.icon)
        return data.path.ends_with(".svg") ? std::format("{}-{}x{}-{}{}", data.path, preferredSvgSize().x, preferredSvgSize().y, sc<int>(data.fitMode), STILL) :
                                             std::format("{}-{}{}", data.path, sc<int>(data.fitMode), STILL);
    else
        return std::format("icon-{}-{}x{}-{}-{:x}{}", reinterpretPointerCast<CSystemIconDescription>(data.icon)->m_bestPath, preferredSvgSize().x, preferredSvgSize().y,
                           sc<int>(data.fitMode), std::hash<std::string>{}(iconStylesheet(*g_palette)), STILL);
}

bool SImageImpl::scalable() const {
    return data.icon ? data.icon->scalable() : data.path.ends_with(".svg");
}

SP<CImageBuilder> CImageElement::rebuild() {
    auto p       = SP<CImageBuilder>(new CImageBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SImageData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CImageElement::replaceData(const SImageData& data) {
    m_impl->data = data;

    renderTex();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CImageElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

void CImageElement::recheckColor() {
    // icons follow the palette, the cache string changes with it
    if (!m_impl->data.icon || !m_impl->cacheEntry || m_impl->cacheEntry->source() == m_impl->getCacheString())
        return;

    renderTex();
}

Hyprutils::Math::Vector2D CImageElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CImageElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    auto s = m_impl->data.size.calculate(parent, grow);
    if (s.x != -1 && s.y != -1)
        return s;

    const float SCALE = impl->window ? impl->window->scale() : 1.F;

    if (s.x == -1 && s.y == -1)
        return m_impl->size / SCALE;

    if (m_impl->size.y == 0)
        return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);

    const double ASPECT_RATIO = m_impl->size.x / m_impl->size.y;

    if (s.y == -1)
        return Vector2D{s.x, s.x * (1 / ASPECT_RATIO)};

    return Vector2D{ASPECT_RATIO * s.y, s.y};
}

std::optional<Vector2D> CImageElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent, false);
    if (s.x != -1 && s.y != -1)
        return s;
    return Vector2D{0, 0};
}

std::optional<Vector2D> CImageElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent);
    if (s.x != -1 && s.y != -1)
        return s;
    return std::nullopt;
}

bool CImageElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}

Vector2D SImageImpl::preferredSvgSize() {
    auto max = std::max(self->impl->position.size().x, self->impl->position.size().y);

    return Vector2D{max * lastScale, max * lastScale}.round();
}
