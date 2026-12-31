#include "Text.hpp"

#include <algorithm>
#include <cmath>
#include <glib-object.h>
#include <hyprtoolkit/core/Markup.hpp>
#include <hyprtoolkit/palette/Palette.hpp>
#include <hyprtoolkit/system/DesktopMethods.hpp>
#include <hyprgraphics/color/Color.hpp>
#include <pango/pango.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../../window/ToolkitWindow.hpp"
#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../renderer/RendererTexture.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../core/BackendContext.hpp"
#include "../../core/Logger.hpp"
#include "../../core/AnimationManager.hpp"
#include "../../helpers/Memory.hpp"

#include "../Element.hpp"
#include "../../helpers/UTF8.hpp"
#include "../../resource/AsyncCallback.hpp"
#include "../../resource/assetCache/TextCache.hpp"
#include "Macros.hpp"

using namespace Hyprtoolkit;
using namespace Hyprgraphics;

// the mouse has to go this far for a click to be a selection, so a shaky one still opens a link
constexpr float SELECT_THRESHOLD = 4.F;

CHyprColor      Hyprtoolkit::selectionColor() {
    auto color = g_palette->m_colors.accent.darken(0.4F);
    color.a    = 0.5F;
    return color;
}

SP<CTextElement> CTextElement::create(const STextData& data) {
    auto p                          = SP<CTextElement>(new CTextElement(data));
    p->impl->self                   = p;
    p->m_impl->self                 = p;
    p->m_impl->colorAnimationConfig = g_animationManager->m_animationTree.getConfig("fast");
    g_animationManager->createAnimation(data.color(), p->m_impl->color, p->m_impl->colorAnimationConfig);
    p->m_impl->color->setCallbackOnBegin(
        [self = WP<CTextElement>{p}](auto) {
            if (self)
                self->impl->damageEntire();
        },
        false);
    p->m_impl->color->setUpdateCallback([self = WP<CTextElement>{p}](auto) {
        if (self)
            self->impl->damageEntire();
    });
    return p;
}

CTextElement::CTextElement(const STextData& data) : IElement(), m_impl(makeUnique<STextImpl>()) {
    m_impl->data = data;
    m_impl->setPangoData();
    m_impl->parseText();

    impl->m_externalEvents.mouseMove.listenStatic([this](const Vector2D& pos) { m_impl->onMouseMove(pos); });
    impl->m_externalEvents.mouseButton2.listenStatic([this](const Input::SMouseButtonEvent& ev) { m_impl->onMouseButton(ev); });
    impl->m_externalEvents.key.listenStatic([this](const Input::SKeyboardKeyEvent& ev) { m_impl->onKey(ev); });
    impl->m_externalEvents.keyboardLeave.listenStatic([this] { m_impl->select(0, 0); });
}

CTextElement::~CTextElement() = default;

void CTextElement::setText(std::string text) {
    if (text == m_impl->data.text)
        return;

    m_impl->data.text = std::move(text);
    m_impl->parseText();
    m_impl->scheduleTexRefresh();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CTextElement::replaceData(const STextData& data) {
    const bool TEXT_DIFFERENT      = data.text != m_impl->data.text || data.markup != m_impl->data.markup;
    const auto COLOR               = data.color();
    const bool COLOR_DIFFERENT     = COLOR != m_impl->color->goal();
    const bool ALIGN_DIFFERENT     = data.align != m_impl->data.align;
    const bool ELLIPSIZE_DIFFERENT = data.noEllipsize != m_impl->data.noEllipsize;
    const bool FONT_DIFFERENT      = data.fontFamily != m_impl->data.fontFamily || data.fontSize.ptSize() != m_impl->data.fontSize.ptSize();
    const bool CLAMP_DIFFERENT     = data.clampSize != m_impl->data.clampSize;

    m_impl->data = data;

    if (ALIGN_DIFFERENT)
        m_impl->setPangoAlign();
    if (ELLIPSIZE_DIFFERENT)
        m_impl->setPangoEllipsize();
    if (FONT_DIFFERENT)
        m_impl->setPangoFont();
    if (TEXT_DIFFERENT)
        m_impl->parseText();
    if (!data.selectable)
        m_impl->select(0, 0);

    if (m_impl->colorAnimationEnabled) {
        if (m_impl->color->isBeingAnimated() && (m_impl->color->getConfig() != m_impl->colorAnimationConfig || (m_impl->color->isSpringCurve() && m_impl->color->goal() != COLOR)))
            m_impl->color->setValueAndWarp(m_impl->color->value());
        m_impl->color->setConfig(m_impl->colorAnimationConfig);
        *m_impl->color = COLOR;
    } else {
        m_impl->color->setValueAndWarp(COLOR);
        m_impl->needsTexRefresh = m_impl->needsTexRefresh || COLOR_DIFFERENT;
    }

    if (ALIGN_DIFFERENT || ELLIPSIZE_DIFFERENT || FONT_DIFFERENT || TEXT_DIFFERENT || CLAMP_DIFFERENT)
        m_impl->scheduleTexRefresh();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

SP<CTextBuilder> CTextElement::rebuild() {
    auto p       = SP<CTextBuilder>(new CTextBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<STextData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CTextElement::animateColor(const SAnimation& animation) {
    m_impl->colorAnimationEnabled = !std::holds_alternative<SNoAnimation>(animation);
    m_impl->colorAnimationConfig  = g_animationManager->configFor(animation);
    m_impl->needsTexRefresh       = true;
    if (!m_impl->colorAnimationEnabled)
        m_impl->color->setValueAndWarp(m_impl->color->goal());
    impl->damageEntire();
}

void CTextElement::paint() {
    SP<IRendererTexture> textureToUse = m_impl->tex;

    if (!m_impl->tex)
        textureToUse = m_impl->oldTex;

    if (!textureToUse) {
        if (!m_impl->waitingForTex && !m_impl->pendingEntry)
            m_impl->renderTex();

        // synchronous text is there already
        textureToUse = m_impl->tex;
    }

    if (!textureToUse)
        return;

    m_impl->updateScale();
    if (m_impl->needsTexRefresh) {
        if (!m_impl->pendingEntry)
            m_impl->renderTex();
        textureToUse = m_impl->tex ? m_impl->tex : m_impl->oldTex;
    }

    if (!textureToUse)
        return; // ???

    if (m_impl->newTex) {
        m_impl->newTex = false;
        impl->damageEntire();
    }

    const auto renderBox = m_impl->textBox();

    // our box is all that's damaged otherwise, so what's drawn past it would stay there
    if (renderBox != m_impl->paintedBox) {
        impl->window->damage(m_impl->paintedBox.copy().expand(2));
        impl->window->damage(renderBox.copy().expand(2));
        m_impl->paintedBox = renderBox;
    }

    if (const auto [BEGIN, END] = m_impl->selection(); BEGIN != END) {
        for (const auto& box : m_impl->getRangeBoxes(BEGIN, END)) {
            g_renderer->renderRectangle({.box = box.copy().translate(renderBox.pos()), .color = selectionColor()});
        }
    }

    const auto COLOR = m_impl->color->value();
    g_renderer->renderTexture({
        .box               = renderBox,
        .texture           = textureToUse,
        .a                 = sc<float>(m_impl->data.a * (m_impl->renderColorAtPaint ? COLOR.a : 1.F)),
        .tint              = m_impl->renderColorAtPaint ? std::optional<CHyprColor>{COLOR.stripA()} : std::nullopt,
        .tintGrayscaleOnly = m_impl->renderColorAtPaint,
    });
}

void CTextElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    const auto PREVIOUS_SIZE = impl->position.size();

    IElement::reposition(box);

    // a move keeps the texture, so does a resize the text doesn't run into
    if (m_impl->boxChangeAffectsTexture(PREVIOUS_SIZE, impl->position.size()))
        m_impl->needsTexRefresh = true;

    g_positioner->positionChildren(impl->self.lock());

    pango_layout_set_width(m_impl->pangoData.layout, sc<int>(impl->position.size().x * PANGO_SCALE * m_impl->lastScale));
    pango_layout_set_height(m_impl->pangoData.layout, sc<int>(impl->position.size().y * PANGO_SCALE * m_impl->lastScale));
}

void CTextElement::recheckColor() {
    const auto COLOR = m_impl->data.color();
    if (m_impl->colorAnimationEnabled) {
        if (m_impl->color->isBeingAnimated() && (m_impl->color->getConfig() != m_impl->colorAnimationConfig || (m_impl->color->isSpringCurve() && m_impl->color->goal() != COLOR)))
            m_impl->color->setValueAndWarp(m_impl->color->value());
        m_impl->color->setConfig(m_impl->colorAnimationConfig);
        *m_impl->color = COLOR;
    } else {
        m_impl->color->setValueAndWarp(COLOR);
        m_impl->needsTexRefresh = true;
    }
}

Hyprutils::Math::Vector2D CTextElement::size() {
    return m_impl->unscale(m_impl->size);
}

std::optional<Vector2D> CTextElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    return std::nullopt;
}

std::optional<Vector2D> CTextElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    auto s = m_impl->data.size.calculate(parent, grow);
    if (s.x != -1 && s.y != -1)
        return s;

    auto maxSize = parent - Vector2D{impl->margin * 2, impl->margin * 2};
    if (s.x != -1)
        maxSize.x = s.x;
    if (s.y != -1)
        maxSize.y = s.y;
    maxSize = m_impl->applyClampSize(maxSize);

    m_impl->updateScale();
    auto LAYOUT = m_impl->pangoData.layout;
    if (maxSize.x != 0)
        pango_layout_set_width(LAYOUT, sc<int>(maxSize.x * PANGO_SCALE * m_impl->lastScale));
    else
        pango_layout_set_width(LAYOUT, -1);
    if (maxSize.y != 0)
        pango_layout_set_height(LAYOUT, sc<int>(maxSize.y * PANGO_SCALE * m_impl->lastScale));
    else
        pango_layout_set_height(LAYOUT, -1);

    // not in pixels, that includes where the text is aligned to when rounding
    PangoRectangle ink, logical;
    pango_layout_get_extents(LAYOUT, &ink, &logical);

    const auto PIXELS = Vector2D{PANGO_PIXELS_CEIL(logical.width), PANGO_PIXELS_CEIL(logical.height)};
    auto       result = Vector2D{std::ceil(PIXELS.x / m_impl->lastScale), std::ceil(PIXELS.y / m_impl->lastScale)} + Vector2D(impl->margin * 2, impl->margin * 2);
    if (s.x == -1)
        s.x = result.x;
    if (s.y == -1)
        s.y = result.y;

    pango_layout_set_width(m_impl->pangoData.layout, sc<int>(impl->position.size().x * PANGO_SCALE * m_impl->lastScale));
    pango_layout_set_height(m_impl->pangoData.layout, sc<int>(impl->position.size().y * PANGO_SCALE * m_impl->lastScale));

    return s;
}

std::optional<Vector2D> CTextElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    return Vector2D{0, 0};
}

bool CTextElement::acceptsMouseInput() {
    return m_impl->data.interactable.value_or(m_impl->data.selectable || !m_impl->parsedLinks.empty()) || IElement::acceptsMouseInput();
}

bool CTextElement::acceptsKeyboardInput() {
    return m_impl->data.selectable;
}

std::function<ePointerShape()> CTextElement::pointerShapeFn() {
    return [this] {
        if (m_impl->hoveredTextLink && !m_impl->hasSelection())
            return HT_POINTER_POINTER;

        return m_impl->data.selectable ? HT_POINTER_TEXT : HT_POINTER_ARROW;
    };
}

bool CTextElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}

SPangoData::SPangoData() : layout(nullptr), context(nullptr) {}

SPangoData::SPangoData(PangoLayout* layout, PangoContext* context) : layout(layout), context(context) {}

SPangoData::SPangoData(SPangoData&& other) noexcept : layout(other.layout), context(other.context) {
    ref();
}

SPangoData& SPangoData::operator=(SPangoData&& other) noexcept {
    if (this != &other) {
        unref();

        layout  = other.layout;
        context = other.context;

        ref();
    }

    return *this;
}

SPangoData::~SPangoData() {
    unref();
}

void SPangoData::unref() const {
    if (layout)
        g_object_unref(layout);
    if (context)
        g_object_unref(context);
}

void SPangoData::ref() const {
    if (layout)
        g_object_ref(layout);
    if (context)
        g_object_ref(context);
}

void STextImpl::setPangoData() {
    PangoFontMap* font_map = pango_cairo_font_map_get_default();
    PangoContext* context  = pango_font_map_create_context(font_map);
    PangoLayout*  layout   = pango_layout_new(context);

    pangoData = {layout, context};

    setPangoFont();
    setPangoAlign();
    setPangoEllipsize();
}

void STextImpl::setPangoFont() {
    PangoFontDescription* fontDesc = pango_font_description_from_string(data.fontFamily.c_str());
    pango_font_description_set_size(fontDesc, std::round(data.fontSize.ptSize() * lastScale) * PANGO_SCALE);
    pango_layout_set_font_description(pangoData.layout, fontDesc);
    pango_font_description_free(fontDesc);
}

void STextImpl::setPangoAlign() {
    if (data.align == HT_FONT_ALIGN_LEFT)
        pango_layout_set_alignment(pangoData.layout, PANGO_ALIGN_LEFT);
    else if (data.align == HT_FONT_ALIGN_CENTER)
        pango_layout_set_alignment(pangoData.layout, PANGO_ALIGN_CENTER);
    else
        pango_layout_set_alignment(pangoData.layout, PANGO_ALIGN_RIGHT);
}

bool STextImpl::setPangoText() {
    PangoAttrList* attrList = nullptr;
    GError*        gError   = nullptr;
    char*          buf      = nullptr;
    const bool     VALID    = pango_parse_markup(parsedText.c_str(), -1, 0, &attrList, &buf, nullptr, &gError);
    if (VALID)
        pango_layout_set_text(pangoData.layout, buf, -1);
    else {
        g_error_free(gError);
        pango_layout_set_text(pangoData.layout, parsedText.c_str(), -1);
    }

    if (!attrList)
        attrList = pango_attr_list_new();

    if (buf)
        free(buf);

    pango_attr_list_insert(attrList, pango_attr_scale_new(1));
    pango_layout_set_attributes(pangoData.layout, attrList);
    pango_attr_list_unref(attrList);

    return VALID;
}

void STextImpl::setPangoEllipsize() {
    if (data.noEllipsize) {
        pango_layout_set_wrap(pangoData.layout, PANGO_WRAP_WORD_CHAR);
        pango_layout_set_ellipsize(pangoData.layout, PANGO_ELLIPSIZE_NONE);
    } else {
        pango_layout_set_wrap(pangoData.layout, PANGO_WRAP_NONE);
        pango_layout_set_ellipsize(pangoData.layout, PANGO_ELLIPSIZE_END);
    }
}

void STextImpl::updateScale() {
    if (self && self->impl->window && self->impl->window->scale() != lastScale) {
        lastScale = self->impl->window->scale();
        setPangoFont();
        needsTexRefresh = true;
    }
}

CBox STextImpl::getCharBox(size_t offset) {
    auto           LAYOUT = pangoData.layout;

    PangoRectangle rect;

    pango_layout_index_to_pos(LAYOUT, offset, &rect);

    CBox charBox =
        CBox{
            sc<float>(rect.x) / sc<float>(PANGO_SCALE),
            sc<float>(rect.y) / sc<float>(PANGO_SCALE),
            sc<float>(rect.width) / sc<float>(PANGO_SCALE),
            sc<float>(rect.height) / sc<float>(PANGO_SCALE),
        }
            .scale(1.F / lastScale);

    return charBox;
}

std::vector<CBox> STextImpl::getRangeBoxes(size_t begin, size_t end) {
    std::vector<CBox> boxes;

    const auto        ITER = pango_layout_get_iter(pangoData.layout);

    do {
        const auto LINE       = pango_layout_iter_get_line_readonly(ITER);
        const auto LINE_BEGIN = sc<size_t>(LINE->start_index);

        // past the line, pango's ranges go on to the edge of the layout
        const auto FROM = std::max(begin, LINE_BEGIN);
        const auto TO   = std::min(end, LINE_BEGIN + LINE->length);
        if (FROM >= TO)
            continue;

        PangoRectangle logical;
        pango_layout_iter_get_line_extents(ITER, nullptr, &logical);

        // more than one if it's of mixed directions
        int* ranges = nullptr;
        int  count  = 0;
        pango_layout_line_get_x_ranges(LINE, FROM, TO, &ranges, &count);

        for (int i = 0; i < count; ++i) {
            const int LEFT = ranges[i * 2], RIGHT = ranges[(i * 2) + 1];
            boxes.emplace_back(CBox{sc<double>(LEFT), sc<double>(logical.y), sc<double>(RIGHT - LEFT), sc<double>(logical.height)}.scale(1.0 / (PANGO_SCALE * lastScale)));
        }

        g_free(ranges);
    } while (pango_layout_iter_next_line(ITER));

    pango_layout_iter_free(ITER);

    return boxes;
}

std::optional<size_t> STextImpl::vecToOffset(const Vector2D& vec) {
    auto LAYOUT = pangoData.layout;

    auto pangoX = sc<int>(vec.x * PANGO_SCALE), //
        pangoY  = sc<int>(vec.y * PANGO_SCALE);

    int index = 0, trailing = 0;
    pango_layout_xy_to_index(LAYOUT, pangoX, pangoY, &index, &trailing);

    if (index == -1)
        return std::nullopt;

    // trailing is in characters, but offsets are in bytes
    const char* TEXT = pango_layout_get_text(LAYOUT);
    return g_utf8_offset_to_pointer(TEXT + index, trailing) - TEXT;
}

float STextImpl::getCursorPos(size_t offset) {
    if (offset >= parsedText.length() && !parsedText.empty()) {
        auto box = getCharBox(parsedText.length() - 1);
        return box.x + box.size().x;
    } else if (parsedText.empty())
        return 0;

    if (offset == 0)
        return 0;

    auto box = getCharBox(offset);

    return box.x;
}

float STextImpl::getCursorPos(const Hyprutils::Math::Vector2D& click) {
    return getCursorPos(vecToOffset(click).value_or(parsedText.length()));
}

Vector2D STextImpl::unscale(const Vector2D& x) {
    if (!self->impl->window)
        return x + Vector2D{self->impl->margin * 2, self->impl->margin * 2};
    return (x + Vector2D{self->impl->margin * 2, self->impl->margin * 2}) / self->impl->window->scale();
}

void STextImpl::scheduleTexRefresh() {
    needsTexRefresh = true;
}

CTextResource::STextResourceData STextImpl::resourceData() {
    const auto COLOR = colorAnimationEnabled ? CHyprColor{1.F, 1.F, 1.F, 1.F} : data.color();

    return CTextResource::STextResourceData{
        .text      = parsedText,
        .font      = data.fontFamily,
        .fontSize  = sc<size_t>(std::round(data.fontSize.ptSize() * lastScale)),
        .color     = CColor{CColor::SSRGB{.r = COLOR.r, .g = COLOR.g, .b = COLOR.b}},
        .align     = data.align == HT_FONT_ALIGN_LEFT ?
            Hyprgraphics::CTextResource::TEXT_ALIGN_LEFT :
            (data.align == HT_FONT_ALIGN_CENTER ? Hyprgraphics::CTextResource::TEXT_ALIGN_CENTER : Hyprgraphics::CTextResource::TEXT_ALIGN_RIGHT),
        .maxSize   = applyClampSize(self->impl->position.size()) * lastScale,
        .ellipsize = !data.noEllipsize,
        .wrap      = data.noEllipsize,
    };
}

Asset::STextCacheKey STextImpl::cacheKey(const CTextResource::STextResourceData& resData) {
    auto key = Asset::STextCacheKey::from(resData);

    // the texture is rendered at min(natural size, maxSize) per axis, so the
    // size of a box the text fits in doesn't matter and mustn't split the cache
    const auto NATURAL = naturalPixelSize();
    if (NATURAL.x <= key.maxSize.x)
        key.maxSize.x = -1;
    if (NATURAL.y <= key.maxSize.y)
        key.maxSize.y = -1;

    return key;
}

static void uploadTextTexture(const SP<Asset::CAssetCacheEntry>& entry) {
    entry->texDone(g_renderer->uploadTexture({.resource = entry->resource()}));
}

void STextImpl::renderTex() {
    oldTex          = tex;
    needsTexRefresh = false;

    ASSERT(!pendingEntry);

    tex.reset();

    waitingForTex = true;

    self->impl->damageEntire();

    auto       resData = resourceData();
    const auto KEY     = cacheKey(resData);

    // a sync text can't wait on someone else's render, it only takes finished ones
    if (const auto CACHED = data.async ? Asset::textCache()->getAny(KEY) : Asset::textCache()->get(KEY); CACHED) {
        useCacheEntry(CACHED);
        return;
    }

    if (Env::isTrace()) {
        const std::string TEXT_SHORT = data.text.size() > 20 ? data.text.substr(0, 20) + "..." : data.text;
        g_logger->log(HT_LOG_TRACE, "TextImpl: scheduling rendering of text \"{}\", with the following params:\nfont: {}, fontSize: {}, maxSize: {}, ellipsize: {}, wrap: {}",
                      TEXT_SHORT,              //
                      resData.font,            //
                      resData.fontSize,        //
                      resData.maxSize.value(), //
                      resData.ellipsize,       //
                      resData.wrap             //
        );
    }

    const auto          RESOURCE = makeAtomicShared<CTextResource>(std::move(resData));
    ASP<IAsyncResource> resourceGeneric(RESOURCE);

    const auto          ENTRY = makeShared<Asset::CAssetCacheEntry>("text");
    ENTRY->setResource(resourceGeneric);
    Asset::textCache()->cache(KEY, ENTRY);

    if (!data.async) {
        g_asyncResourceGatherer->enqueue(resourceGeneric);
        g_asyncResourceGatherer->await(resourceGeneric);
        uploadTextTexture(ENTRY);
    } else {
        // other texts may be waiting on the entry, so it's finished even if we're gone by then
        onResourceFinished(resourceGeneric, [entry = WP<Asset::CAssetCacheEntry>{ENTRY}, lifetime = WP<SBackendLifetime>{g_backendServices->lifetime}] {
            const auto ENTRY = entry.lock();
            if (!ENTRY || !lifetime)
                return;

            uploadTextTexture(ENTRY);
        });

        g_asyncResourceGatherer->enqueue(resourceGeneric);
    }

    useCacheEntry(ENTRY);
}

void STextImpl::useCacheEntry(const SP<Asset::CAssetCacheEntry>& entry) {
    if (entry->status() != Asset::CACHE_ENTRY_PENDING) {
        postTexLoad(entry);
        return;
    }

    pendingEntry         = entry;
    pendingEntryListener = entry->m_events.done.listen([this] { postTexLoad(pendingEntry); });
}

void STextImpl::postTexLoad(SP<Asset::CAssetCacheEntry> entry) {
    pendingEntry.reset();
    pendingEntryListener.reset();

    tex                = entry->tex();
    size               = tex ? tex->size() : Vector2D{};
    renderColorAtPaint = colorAnimationEnabled;
    oldTex.reset();
    if (self->impl->window)
        self->impl->window->scheduleReposition(self->impl->self);

    if (Env::isTrace()) {
        const std::string TEXT_SHORT = data.text.size() > 20 ? data.text.substr(0, 20) + "..." : data.text;

        if (size.x == 0 || size.y == 0)
            g_logger->log(HT_LOG_ERROR, "TextImpl: failed to render text \"{}\"!!!", TEXT_SHORT);
        else
            g_logger->log(HT_LOG_TRACE, "TextImpl: got a tex with size {} for text \"{}\"", size, TEXT_SHORT);
    }

    waitingForTex = false;
    newTex        = true;

    recheckTextBoxes();

    if (data.callback)
        data.callback();
}

static std::string formatColor(uint32_t col) {
    return std::format("#{0:08x}", ((col & 0x00ffffffu) << 8) | (col >> 24));
}

void STextImpl::parseText() {
    parsedLinks.clear();
    hoveredTextLink = nullptr;
    pressedTextLink = nullptr;
    select(0, 0);

    if (!data.markup) {
        parsedText = Markup::escape(data.text);
        setPangoText();
        return;
    }

    size_t                                 lastTagClose = 0;
    const auto&                            ORIGINAL     = data.text;
    std::string                            newString;
    std::vector<std::pair<size_t, size_t>> rawRanges; // of the links, in newString

    // pango goes through glib's parser as well, so this counts what it will show
    size_t              shown = 0;
    const GMarkupParser PARSER{.text = [](GMarkupParseContext*, const char*, gsize len, gpointer shown, GError**) { *sc<size_t*>(shown) += len; }};
    const auto          CONTEXT = g_markup_parse_context_new(&PARSER, G_MARKUP_DEFAULT_FLAGS, &shown, nullptr);
    bool                valid   = g_markup_parse_context_parse(CONTEXT, "<markup>", -1, nullptr);

    const auto          append = [&](std::string_view markup) {
        newString += markup;
        valid = valid && g_markup_parse_context_parse(CONTEXT, markup.data(), markup.size(), nullptr);
    };

    while (true) {
        size_t tagOpen = ORIGINAL.find("<a href=\"", lastTagClose);

        if (tagOpen == std::string::npos) {
            // no more tags
            newString += ORIGINAL.substr(lastTagClose);
            break;
        }

        const std::string_view BEFORE = std::string_view{ORIGINAL}.substr(lastTagClose, tagOpen - lastTagClose);
        append(BEFORE);

        // find the close
        size_t linkOpen  = tagOpen + 9;
        size_t linkClose = ORIGINAL.find('"', linkOpen);

        if (linkClose == std::string::npos)
            break; // broken tag

        const std::string_view LINK = std::string_view{ORIGINAL}.substr(linkOpen, linkClose - linkOpen);

        // expect spaces or >
        size_t needle = linkClose + 1;
        while (needle < ORIGINAL.size() && (ORIGINAL[needle] == ' ')) {
            needle++;
        }

        if (needle >= ORIGINAL.size() || ORIGINAL[needle] != '>')
            break; // broken tag

        size_t contentOpen  = needle + 1;
        size_t contentClose = ORIGINAL.find("</a>", contentOpen);

        if (contentClose == std::string::npos)
            break; // broken tag

        const std::string_view CONTENT = std::string_view{ORIGINAL}.substr(contentOpen, contentClose - contentOpen);

        // text is only counted once a tag follows it, so these are in the order they have to be
        append(std::format("<u><span foreground=\"{}\">", formatColor(g_palette->m_colors.linkText.getAsHex())));
        const size_t BEGIN = shown, RAW_BEGIN = newString.size();
        append(CONTENT);
        rawRanges.emplace_back(RAW_BEGIN, newString.size());
        append("</span></u>");

        parsedLinks.emplace_back(STextLink{
            .begin = BEGIN,
            .end   = shown,
            // it's markup, so e.g. an & in it is &amp;
            .link = Markup::unescape(LINK),
        });

        lastTagClose = contentClose + 4;
    }

    g_markup_parse_context_free(CONTEXT);

    parsedText = std::move(newString);

    if (setPangoText())
        return;

    for (size_t i = 0; i < parsedLinks.size(); ++i) {
        std::tie(parsedLinks[i].begin, parsedLinks[i].end) = rawRanges[i];
    }
}

void STextImpl::recheckTextBoxes() {
    for (auto& link : parsedLinks) {
        link.region.clear();
        for (const auto& box : getRangeBoxes(link.begin, link.end)) {
            link.region.add(box);
        }
    }
}

static void openLink(const std::string& link) {
    g_logger->log(HT_LOG_DEBUG, "TextImpl: opening link {}", link);

    if (const auto RET = DesktopMethods::openLink(link); !RET)
        g_logger->log(HT_LOG_ERROR, "TextImpl: failed to open link, ret: {}", RET.error());
}

void STextImpl::onMouseButton(const Input::SMouseButtonEvent& ev) {
    if (ev.button != Input::MOUSE_BUTTON_LEFT)
        return;

    // it might have moved under the mouse
    onMouseMove(ev.local);

    if (!ev.down) {
        selecting = false;

        const auto LINK = std::exchange(pressedTextLink, nullptr);
        if (LINK && LINK == hoveredTextLink && !hasSelection())
            openLink(LINK->link);

        return;
    }

    pressedTextLink = hoveredTextLink;

    if (!data.selectable)
        return;

    if (ev.clickCount > 2)
        select(0, shownText().size());
    else if (ev.clickCount == 2) {
        const auto [BEGIN, END] = wordAt(lastCursorPos);
        select(BEGIN, END);
    } else {
        const auto OFFSET = vecToOffset(lastCursorPos * lastScale).value_or(0);
        select(OFFSET, OFFSET);
        pressPos  = lastCursorPos;
        selecting = true;
    }
}

void STextImpl::onMouseMove(const Vector2D& pos) {
    lastCursorPos   = pos - (textBox().pos() - self->impl->position.pos());
    hoveredTextLink = nullptr;

    for (auto& link : parsedLinks) {
        if (!link.region.containsPoint(lastCursorPos))
            continue;

        hoveredTextLink = &link;
        break;
    }

    if (!selecting || (!hasSelection() && pressPos.distanceSq(lastCursorPos) < SELECT_THRESHOLD * SELECT_THRESHOLD))
        return;

    select(selectAnchor, vecToOffset(lastCursorPos * lastScale).value_or(selectHead));
}

void STextImpl::onKey(const Input::SKeyboardKeyEvent& ev) {
    if (!ev.down || !hasSelection() || !(ev.modMask & Input::HT_MODIFIER_CTRL) || (ev.xkbKeysym != XKB_KEY_C && ev.xkbKeysym != XKB_KEY_c))
        return;

    if (!g_backendServices || !g_backendServices->clipboard)
        return;

    const auto [BEGIN, END] = selection();
    g_backendServices->clipboard->setText(std::string{shownText().substr(BEGIN, END - BEGIN)});
}

std::string_view STextImpl::shownText() {
    return pango_layout_get_text(pangoData.layout);
}

void STextImpl::select(size_t anchor, size_t head) {
    if (anchor == selectAnchor && head == selectHead)
        return;

    selectAnchor = anchor;
    selectHead   = head;

    if (self)
        self->impl->damageEntire();
}

std::pair<size_t, size_t> STextImpl::selection() {
    return std::minmax(selectAnchor, selectHead);
}

bool STextImpl::hasSelection() {
    return selectAnchor != selectHead;
}

std::pair<size_t, size_t> STextImpl::wordAt(const Vector2D& pos) {
    const auto TEXT = shownText();
    if (TEXT.empty())
        return {0, 0};

    int index = 0, trailing = 0;
    pango_layout_xy_to_index(pangoData.layout, sc<int>(pos.x * lastScale * PANGO_SCALE), sc<int>(pos.y * lastScale * PANGO_SCALE), &index, &trailing);

    // these are per character, and one more for the end
    int        count = 0;
    const auto ATTRS = pango_layout_get_log_attrs_readonly(pangoData.layout, &count);
    const auto LAST  = count - 1;

    int        begin = std::min(sc<int>(g_utf8_pointer_to_offset(TEXT.data(), TEXT.data() + index)), LAST - 1);
    int        end   = begin + 1;

    while (begin > 0 && !ATTRS[begin].is_word_boundary) {
        begin--;
    }

    while (end < LAST && !ATTRS[end].is_word_boundary) {
        end++;
    }

    return {g_utf8_offset_to_pointer(TEXT.data(), begin) - TEXT.data(), g_utf8_offset_to_pointer(TEXT.data(), end) - TEXT.data()};
}

CBox STextImpl::textBox() {
    CBox       box   = self->impl->position;
    const auto SIZE  = size / lastScale;
    const auto FLAGS = self->impl->positionFlags;

    if (FLAGS & IElement::HT_POSITION_FLAG_HCENTER)
        box.translate({(box.size() - SIZE).x / 2, 0.F});
    if (FLAGS & IElement::HT_POSITION_FLAG_VCENTER)
        box.translate({0.F, (box.size() - SIZE).y / 2});

    return {box.pos(), SIZE};
}

Vector2D STextImpl::naturalSize() {
    const auto PIXELS = naturalPixelSize();
    return Vector2D{std::ceil(PIXELS.x / lastScale), std::ceil(PIXELS.y / lastScale)};
}

Vector2D STextImpl::naturalPixelSize() {
    const auto LAYOUT = pangoData.layout;
    const int  WIDTH  = pango_layout_get_width(LAYOUT);
    const int  HEIGHT = pango_layout_get_height(LAYOUT);
    pango_layout_set_width(LAYOUT, -1);
    pango_layout_set_height(LAYOUT, -1);

    PangoRectangle ink, logical;
    pango_layout_get_pixel_extents(LAYOUT, &ink, &logical);

    // char boxes are read off this layout too
    pango_layout_set_width(LAYOUT, WIDTH);
    pango_layout_set_height(LAYOUT, HEIGHT);

    return Vector2D{logical.width, logical.height};
}

bool STextImpl::boxChangeAffectsTexture(const Vector2D& oldBox, const Vector2D& newBox) {
    const auto OLD = applyClampSize(oldBox);
    const auto NEW = applyClampSize(newBox);
    if (OLD == NEW)
        return false;

    // the texture is rendered at min(natural size, box) per axis, so only an axis that
    // changed while the text didn't fit one of the two sizes renders differently
    const auto NATURAL = naturalSize();
    return (OLD.x != NEW.x && NATURAL.x > std::min(OLD.x, NEW.x)) || (OLD.y != NEW.y && NATURAL.y > std::min(OLD.y, NEW.y));
}

Vector2D STextImpl::applyClampSize(Vector2D size) {
    if (!data.clampSize.has_value())
        return size;

    if (size.x <= 0 || (data.clampSize->x < size.x && data.clampSize->x > 0))
        size.x = data.clampSize->x;
    if (size.y <= 0 || (data.clampSize->y < size.y && data.clampSize->y > 0))
        size.y = data.clampSize->y;

    return size;
}
