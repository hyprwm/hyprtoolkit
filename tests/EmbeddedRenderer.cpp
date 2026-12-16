#include <gtest/gtest.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <hyprtoolkit/core/EmbeddedBackend.hpp>
#include <hyprtoolkit/core/Timer.hpp>
#include <hyprtoolkit/element/Canvas.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Line.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/window/EmbeddedSurface.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
#include <hyprgraphics/image/PixelBuffer.hpp>

#include "window/EmbeddedSurface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <string_view>
#include <vector>

using namespace Hyprtoolkit;
using namespace Hyprutils::Memory;

class CTestEventLoop final : public IEventLoop {
  public:
    void addFd(int fd, std::function<void()>&& callback) override {
        ;
    }

    void removeFd(int fd) override {
        ;
    }

    CAtomicSharedPointer<CTimer> addTimer(const TimerDuration& timeout, std::function<void(CAtomicSharedPointer<CTimer> self, void* data)> callback, void* data,
                                          bool force) override {
        return m_timers.emplace_back(makeAtomicShared<CTimer>(timeout, std::move(callback), data, force));
    }

    // fires everything armed so far, regardless of the timeout
    void fireTimers() {
        for (const auto& timer : std::exchange(m_timers, {})) {
            if (!timer->cancelled())
                timer->call(timer);
        }
    }

    size_t pendingTimers() const {
        return std::ranges::count_if(m_timers, [](const auto& timer) { return !timer->cancelled(); });
    }

    void addIdle(const std::function<void()>& callback) override {
        callback();
    }

    void cancelPending() override {
        ;
    }

    void enterLoop() override {
        ;
    }

  private:
    std::vector<CAtomicSharedPointer<CTimer>> m_timers;
};

struct SRenderedPixels {
    int                    width = 0, height = 0;
    std::vector<GLubyte>   data;

    std::array<GLubyte, 4> at(int x, int y) const {
        const size_t IDX = ((y * width) + x) * 4;
        return {data.at(IDX), data.at(IDX + 1), data.at(IDX + 2), data.at(IDX + 3)};
    }

    // get a pixel on the diagonal of a corner (clockwise from top left), inset from the rounded edge. Negative inset is outside.
    std::array<GLubyte, 4> atCorner(size_t corner, double radius, double inset) const {
        const int  OFFSET = std::floor(radius - ((radius - inset) / std::numbers::sqrt2));
        const bool RIGHT  = corner == 1 || corner == 2;
        const bool BOTTOM = corner == 2 || corner == 3;
        return at(RIGHT ? width - 1 - OFFSET : OFFSET, BOTTOM ? height - 1 - OFFSET : OFFSET);
    }
};

class CEmbeddedRendererTest : public testing::Test {
  protected:
    void SetUp() override {
        m_display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        if (m_display == EGL_NO_DISPLAY || !eglInitialize(m_display, nullptr, nullptr))
            GTEST_SKIP() << "No surfaceless EGL display";

        ASSERT_TRUE(eglBindAPI(EGL_OPENGL_ES_API));

        const EGLint configAttributes[] = {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE,
        };
        EGLint configCount = 0;
        ASSERT_TRUE(eglChooseConfig(m_display, configAttributes, &m_config, 1, &configCount));
        ASSERT_EQ(configCount, 1);

        const EGLint contextAttributes[] = {
            EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE,
        };
        m_context = eglCreateContext(m_display, m_config, EGL_NO_CONTEXT, contextAttributes);
        ASSERT_NE(m_context, EGL_NO_CONTEXT);

        const EGLint surfaceAttributes[] = {
            EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE,
        };
        m_surface = eglCreatePbufferSurface(m_display, m_config, surfaceAttributes);
        ASSERT_NE(m_surface, EGL_NO_SURFACE);
        ASSERT_TRUE(eglMakeCurrent(m_display, m_surface, m_surface, m_context));
    }

    void TearDown() override {
        if (m_display == EGL_NO_DISPLAY)
            return;

        eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (m_surface != EGL_NO_SURFACE)
            eglDestroySurface(m_display, m_surface);
        if (m_context != EGL_NO_CONTEXT)
            eglDestroyContext(m_display, m_context);
        eglTerminate(m_display);
    }

    // top row first
    SRenderedPixels renderPixels(const Hyprutils::Math::Vector2D& logical, float scale, const std::function<void(CSharedPointer<IElement>)>& populate) {
        IEmbeddedBackend::SCreationData creationData;
        creationData.eventLoop = makeShared<CTestEventLoop>();
        auto   backend         = IEmbeddedBackend::create(creationData);
        auto   surface         = backend->createSurface();

        GLuint framebuffer = 0, texture = 0;
        glGenFramebuffers(1, &framebuffer);
        glGenTextures(1, &texture);
        Hyprutils::Utils::CScopeGuard cleanup{[&] {
            glDeleteFramebuffers(1, &framebuffer);
            glDeleteTextures(1, &texture);
            surface.reset();
            backend->destroy();
        }};

        const auto                    PIXELS = (logical * scale).floor();
        SRenderedPixels               result;
        result.width  = PIXELS.x;
        result.height = PIXELS.y;
        result.data.resize(sc<size_t>(result.width) * result.height * 4);

        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, result.width, result.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

        populate(surface->rootElement());
        surface->resize(PIXELS / scale, PIXELS, scale);

        // sync images still take a few frames to load and get uploaded
        for (int frame = 0; frame < 4; ++frame) {
            surface->render(0);
        }

        glReadPixels(0, 0, result.width, result.height, GL_RGBA, GL_UNSIGNED_BYTE, result.data.data());
        EXPECT_EQ(glGetError(), GL_NO_ERROR);
        return result;
    }

    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLConfig  m_config  = nullptr;
    EGLContext m_context = EGL_NO_CONTEXT;
    EGLSurface m_surface = EGL_NO_SURFACE;
};

TEST_F(CEmbeddedRendererTest, rendersAndRestoresHostState) {
    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop = makeShared<CTestEventLoop>();
    auto backend           = IEmbeddedBackend::create(creationData);
    ASSERT_TRUE(backend);

    auto surface = backend->createSurface();
    ASSERT_TRUE(surface);

    surface->rootElement()->addChild(CRectangleBuilder::begin()
                                         ->color([] { return CHyprColor{1.F, 0.F, 0.F, 1.F}; })
                                         ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                                         ->commence());
    surface->resize({64, 64}, {64, 64}, 1.F);

    GLuint framebuffer = 0, texture = 0, hostVAO = 0, hostVBO = 0, hostUnpackBuffer = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);

    glGenVertexArrays(1, &hostVAO);
    glGenBuffers(1, &hostVBO);
    glGenBuffers(1, &hostUnpackBuffer);
    glBindVertexArray(hostVAO);
    glBindBuffer(GL_ARRAY_BUFFER, hostVBO);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, hostUnpackBuffer);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 5);
    glViewport(3, 4, 17, 19);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_RASTERIZER_DISCARD);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_TRUE);

    surface->render(0);

    GLint value = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &value);
    EXPECT_EQ(value, framebuffer);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &value);
    EXPECT_EQ(value, hostVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &value);
    EXPECT_EQ(value, hostVBO);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &value);
    EXPECT_EQ(value, hostUnpackBuffer);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &value);
    EXPECT_EQ(value, 1);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &value);
    EXPECT_EQ(value, 5);
    EXPECT_TRUE(glIsEnabled(GL_DEPTH_TEST));
    EXPECT_TRUE(glIsEnabled(GL_RASTERIZER_DISCARD));

    GLboolean colorMask[4] = {};
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    EXPECT_FALSE(colorMask[0]);
    EXPECT_TRUE(colorMask[1]);
    EXPECT_FALSE(colorMask[2]);
    EXPECT_TRUE(colorMask[3]);

    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);
    EXPECT_EQ(viewport[0], 3);
    EXPECT_EQ(viewport[1], 4);
    EXPECT_EQ(viewport[2], 17);
    EXPECT_EQ(viewport[3], 19);

    GLubyte pixel[4] = {};
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    EXPECT_GT(pixel[0], 240);
    EXPECT_LT(pixel[1], 10);
    EXPECT_LT(pixel[2], 10);
    EXPECT_GT(pixel[3], 240);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_RASTERIZER_DISCARD);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glDeleteBuffers(1, &hostUnpackBuffer);
    glDeleteBuffers(1, &hostVBO);
    glDeleteVertexArrays(1, &hostVAO);
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteTextures(1, &texture);

    surface.reset();
    backend->destroy();
    backend.reset();
}

TEST_F(CEmbeddedRendererTest, fractionalBordersSurviveReflowAndEdgeDamage) {
    using namespace Hyprutils::Math;

    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop = makeShared<CTestEventLoop>();
    auto backend           = IEmbeddedBackend::create(creationData);
    ASSERT_TRUE(backend);
    auto surface = backend->createSurface();
    ASSERT_TRUE(surface);
    auto window = dynamicPointerCast<CEmbeddedSurface>(surface);
    ASSERT_TRUE(window);

    GLuint framebuffer = 0, texture = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
        window.reset();
        surface.reset();
        backend->destroy();
    }};

    surface->rootElement()->addChild(CRectangleBuilder::begin()
                                         ->color([] { return CHyprColor{1.F, 0.F, 0.F, 1.F}; })
                                         ->borderColor([] { return CHyprColor{0.F, 1.F, 0.F, 1.F}; })
                                         ->borderThickness(1)
                                         ->rounding(8)
                                         ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                                         ->commence());

    for (const float scale : {1.F, 1.25F, 4.F / 3.F, 1.5F, 2.F}) {
        for (const auto size : {Vector2D{400, 260}, Vector2D{401, 259}, Vector2D{398, 261}}) {
            SCOPED_TRACE(::testing::Message() << scale << ", " << size.x << "x" << size.y);
            const auto pixels  = (size * scale).floor();
            const auto logical = pixels / scale;
            const int  width = pixels.x, height = pixels.y;
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
            ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
            surface->resize(logical, pixels, scale);

            for (int frame = 0; frame < 3; ++frame) {
                SCOPED_TRACE(frame);
                if (frame == 1)
                    surface->rootElement()->forceReposition();
                else if (frame == 2) {
                    // Erase the framebuffer edges, then request only logical edge damage.
                    glEnable(GL_SCISSOR_TEST);
                    glClearColor(0.F, 0.F, 0.F, 0.F);
                    for (const auto box : {CBox{0, 0, pixels.x, 1}, CBox{0, pixels.y - 1, pixels.x, 1}, CBox{0, 0, 1, pixels.y}, CBox{pixels.x - 1, 0, 1, pixels.y}}) {
                        glScissor(box.x, box.y, box.w, box.h);
                        glClear(GL_COLOR_BUFFER_BIT);
                    }
                    glDisable(GL_SCISSOR_TEST);

                    const auto w = std::ceil(logical.x), h = std::ceil(logical.y);
                    CRegion    edges{CBox{0, 0, w, h}};
                    edges.subtract(CBox{2, 2, w - 4, h - 4});
                    window->damage(std::move(edges));
                }

                surface->render(frame == 0 ? 0 : 1);

                for (const auto point : {Vector2D{width / 2, 0}, Vector2D{width / 2, height - 1}, Vector2D{0, height / 2}, Vector2D{width - 1, height / 2}}) {
                    SCOPED_TRACE(::testing::Message() << point.x << ", " << point.y);
                    std::array<GLubyte, 4> pixel = {};
                    glReadPixels(point.x, point.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                    EXPECT_LT(pixel[0], 10);
                    EXPECT_GT(pixel[1], 240);
                    EXPECT_LT(pixel[2], 10);
                    EXPECT_GT(pixel[3], 240);
                }

                std::array<GLubyte, 4> center = {};
                glReadPixels(width / 2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center.data());
                EXPECT_GT(center[0], 240);
                EXPECT_LT(center[1], 10);
                EXPECT_GT(center[3], 240);
            }
        }
    }
}

TEST_F(CEmbeddedRendererTest, clicksCarryTheHostsModifiers) {
    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop = makeShared<CTestEventLoop>();
    auto backend           = IEmbeddedBackend::create(creationData);
    ASSERT_TRUE(backend);

    auto                  surface = backend->createSurface();
    std::vector<uint32_t> modifiers;
    const auto            rect = CRectangleBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    rect->setReceivesMouse(true);
    rect->setMouseButton2([&modifiers](const Input::SMouseButtonEvent& event) { modifiers.emplace_back(event.modMask); });
    surface->rootElement()->addChild(rect);
    surface->resize({64, 64}, {64, 64}, 1.F);
    surface->pointerEnter({32, 32});

    surface->pointerButton(Input::MOUSE_BUTTON_LEFT, true);
    backend->setModifiers(Input::HT_MODIFIER_CTRL);
    surface->pointerButton(Input::MOUSE_BUTTON_LEFT, false);

    EXPECT_EQ(modifiers, (std::vector<uint32_t>{0, Input::HT_MODIFIER_CTRL}));
    EXPECT_EQ(backend->currentModifiers(), Input::HT_MODIFIER_CTRL);

    surface.reset();
    backend->destroy();
}

TEST_F(CEmbeddedRendererTest, hiddenElementsAreNotDrawn) {
    const auto RECT = [](const CHyprColor& color) {
        return CRectangleBuilder::begin()->color([color] { return color; })->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    };

    const auto result = renderPixels({64, 64}, 1.F, [&RECT](CSharedPointer<IElement> root) {
        const auto               parent = CNullBuilder::begin()->commence();
        CSharedPointer<IElement> child  = RECT({0.F, 0.F, 1.F, 1.F});
        parent->addChild(child);
        root->addChild(RECT({1.F, 0.F, 0.F, 1.F}));
        root->addChild(parent);

        // has a place to be drawn at, so it's only the visibility that stops it
        child->reposition({0, 0, 64, 64});
        parent->setVisible(false);
    });

    EXPECT_EQ(result.at(32, 32), (std::array<GLubyte, 4>{255, 0, 0, 255}));
}

TEST_F(CEmbeddedRendererTest, roundsEachCornerSeparately) {
    constexpr std::array<int, 4> RADII = {0, 8, 16, 24};

    for (const float scale : {1.F, 1.25F, 1.5F, 2.F}) {
        for (const int border : {0, 4}) {
            const auto PIXELS = renderPixels({60, 60}, scale, [&](auto root) {
                root->addChild(CRectangleBuilder::begin()
                                   ->color([] { return CHyprColor{1.F, 0.F, 0.F, 1.F}; })
                                   ->borderColor([] { return CHyprColor{0.F, 1.F, 0.F, 1.F}; })
                                   ->borderThickness(border)
                                   ->rounding({.topLeft = RADII[0], .topRight = RADII[1], .bottomRight = RADII[2], .bottomLeft = RADII[3]})
                                   ->commence());
            });

            for (size_t corner = 0; corner < RADII.size(); ++corner) {
                SCOPED_TRACE(::testing::Message() << "scale " << scale << ", border " << border << ", corner " << corner);
                const double RADIUS  = RADII[corner] * scale;
                const bool   ROUNDED = RADIUS > 0;

                EXPECT_EQ(PIXELS.atCorner(corner, RADIUS, ROUNDED ? -2.5 : 0)[3], ROUNDED ? 0 : 255);

                const auto EDGE = PIXELS.atCorner(corner, RADIUS, 2.5);
                EXPECT_GT(EDGE[border ? 1 : 0], 240);
                EXPECT_LT(EDGE[border ? 0 : 1], 10);
                EXPECT_GT(EDGE[3], 240);

                const auto FILL = PIXELS.atCorner(corner, RADIUS, 8 * scale);
                EXPECT_GT(FILL[0], 240);
                EXPECT_LT(FILL[1], 10);
                EXPECT_GT(FILL[3], 240);
            }
        }
    }
}

TEST_F(CEmbeddedRendererTest, roundsEachImageCornerSeparately) {
    constexpr std::array<int, 4> RADII  = {0, 8, 16, 24};
    constexpr std::string_view   SVG    = R"(<svg xmlns="http://www.w3.org/2000/svg" width="60" height="60"><rect width="60" height="60" fill="#ff0000"/></svg>)";
    const auto                   PIXELS = renderPixels({60, 60}, 1.F, [&](auto root) {
        root->addChild(CImageBuilder::begin()
                           ->data({SVG.begin(), SVG.end()})
                           ->sync(true)
                           ->rounding({.topLeft = RADII[0], .topRight = RADII[1], .bottomRight = RADII[2], .bottomLeft = RADII[3]})
                           ->commence());
    });

    for (size_t corner = 0; corner < RADII.size(); ++corner) {
        SCOPED_TRACE(corner);
        const bool ROUNDED = RADII[corner] > 0;

        EXPECT_EQ(PIXELS.atCorner(corner, RADII[corner], ROUNDED ? -2.5 : 0)[3], ROUNDED ? 0 : 255);
        EXPECT_GT(PIXELS.atCorner(corner, RADII[corner], 2.5)[3], 240);
    }
}

TEST_F(CEmbeddedRendererTest, limitsOnlyMixedOversizedRadii) {
    const auto RENDER = [this](const Hyprutils::Math::Vector2D& size, const SCornerRadii& radii) {
        return renderPixels(size, 1.F, [&](auto root) { root->addChild(CRectangleBuilder::begin()->rounding(radii)->commence()); });
    };

    // limited to 10, so the top corners end right where the square bottom begins
    const auto MIXED = RENDER({60, 20}, {.topLeft = 40, .topRight = 40});
    EXPECT_EQ(MIXED.at(0, 0)[3], 0);
    EXPECT_GT(MIXED.at(0, 9)[3], 200);
    EXPECT_GT(MIXED.at(0, 10)[3], 240);
    EXPECT_GT(MIXED.at(0, 19)[3], 240);

    // a thin fill keeps the curve of a wider box
    const auto UNIFORM = RENDER({4, 20}, {10, 10, 10, 10});
    EXPECT_EQ(UNIFORM.at(2, 0)[3], 0);
    EXPECT_GT(UNIFORM.at(2, 10)[3], 240);
}

TEST_F(CEmbeddedRendererTest, roundingDoesNotLeakIntoPolygons) {
    const auto PIXELS = renderPixels({60, 60}, 1.F, [](auto root) {
        root->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{1.F, 0.F, 0.F, 1.F}; })->rounding(20)->commence());
        root->addChild(CLineBuilder::begin()
                           ->color([] { return CHyprColor{0.F, 1.F, 0.F, 1.F}; })
                           ->thick(6)
                           ->points({{0.F, 0.5F}, {1.F, 0.5F}})
                           ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                           ->commence());
    });

    for (const int x : {5, 30, 55}) {
        SCOPED_TRACE(x);
        EXPECT_GT(PIXELS.at(x, 30)[1], 240);
    }
}

// opaque colors only, in the region
static void fillPixels(Hyprgraphics::CPixelBuffer& buffer, const SCanvasDrawDetails& details, const Hyprutils::Math::CBox& box, const CHyprColor& color) {
    const auto                   CLIPPED = box.intersection(details.region);
    const std::array<uint8_t, 4> BGRA    = {sc<uint8_t>(color.b * 255), sc<uint8_t>(color.g * 255), sc<uint8_t>(color.r * 255), 255};

    for (size_t y = CLIPPED.y; y < CLIPPED.y + CLIPPED.h; ++y) {
        for (size_t x = CLIPPED.x; x < CLIPPED.x + CLIPPED.w; ++x) {
            std::ranges::copy(BGRA, buffer.data().begin() + (y * buffer.stride()) + (x * 4));
        }
    }
}

TEST_F(CEmbeddedRendererTest, canvasIsDrawnAtTheScale) {
    constexpr float              SCALE = 1.25F;
    const std::array<GLubyte, 4> RED   = {255, 0, 0, 255};
    const std::array<GLubyte, 4> BLUE  = {0, 0, 255, 255};

    // 8 logical is 10 pixels, so the edge between them has to be sharp
    const auto PIXELS = renderPixels({40, 40}, SCALE, [](CSharedPointer<IElement> root) {
        root->addChild(CCanvasBuilder::begin()
                           ->draw([](Hyprgraphics::CPixelBuffer& buffer, const SCanvasDrawDetails& details) {
                               fillPixels(buffer, details, {0, 0, 40 * details.scale, 40 * details.scale}, {0.F, 0.F, 1.F, 1.F});
                               fillPixels(buffer, details, {0, 0, 8 * details.scale, 8 * details.scale}, {1.F, 0.F, 0.F, 1.F});
                           })
                           ->commence());
    });

    EXPECT_EQ(PIXELS.at(0, 0), RED);
    EXPECT_EQ(PIXELS.at(9, 9), RED);
    EXPECT_EQ(PIXELS.at(10, 9), BLUE);
    EXPECT_EQ(PIXELS.at(9, 10), BLUE);
    EXPECT_EQ(PIXELS.at(49, 49), BLUE);
}

TEST_F(CEmbeddedRendererTest, canvasOnlyRedrawsTheRegion) {
    using namespace Hyprutils::Math;

    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop    = makeShared<CTestEventLoop>();
    auto              backend = IEmbeddedBackend::create(creationData);
    auto              surface = backend->createSurface();

    CHyprColor        color = {1.F, 0.F, 0.F, 1.F};
    std::vector<CBox> regions;

    auto              canvas = CCanvasBuilder::begin()
                                   ->draw([&](Hyprgraphics::CPixelBuffer& buffer, const SCanvasDrawDetails& details) {
                          regions.emplace_back(details.region);
                          fillPixels(buffer, details, {0, 0, 64, 64}, color);
                                   })
                                   ->commence();

    GLuint            framebuffer = 0, texture = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
        canvas.reset();
        surface.reset();
        backend->destroy();
    }};

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    const auto PIXEL_AT = [](int x, int y) {
        std::array<GLubyte, 4> result = {};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
        return result;
    };

    const std::array<GLubyte, 4> RED  = {255, 0, 0, 255};
    const std::array<GLubyte, 4> BLUE = {0, 0, 255, 255};

    surface->rootElement()->addChild(canvas);
    surface->resize({64, 64}, {64, 64}, 1.F);
    surface->render(0);

    ASSERT_EQ(regions, (std::vector<CBox>{{0, 0, 64, 64}}));
    EXPECT_EQ(PIXEL_AT(0, 0), RED);

    // nothing to do
    surface->render(0);
    EXPECT_EQ(regions.size(), 1);

    color = {0.F, 0.F, 1.F, 1.F};
    canvas->redraw({20, 30, 10, 5});
    surface->render(0);

    ASSERT_EQ(regions.size(), 2);
    EXPECT_EQ(regions.back(), CBox(19, 29, 12, 7));
    EXPECT_EQ(PIXEL_AT(20, 30), BLUE);
    EXPECT_EQ(PIXEL_AT(29, 34), BLUE);
    EXPECT_EQ(PIXEL_AT(15, 30), RED);
    EXPECT_EQ(PIXEL_AT(20, 40), RED);

    // cut off at the edges
    canvas->redraw({60, -10, 100, 20});
    surface->render(0);
    EXPECT_EQ(regions.back(), CBox(59, 0, 5, 11));

    // outside
    canvas->redraw({200, 200, 10, 10});
    surface->render(0);
    EXPECT_EQ(regions.size(), 3);

    canvas->redraw();
    surface->render(0);
    EXPECT_EQ(regions.back(), CBox(0, 0, 64, 64));
    EXPECT_EQ(PIXEL_AT(0, 63), BLUE);

    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(CEmbeddedRendererTest, synchronousTextIsNeverMissing) {
    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop = makeShared<CTestEventLoop>();
    auto   backend         = IEmbeddedBackend::create(creationData);
    auto   surface         = backend->createSurface();
    auto   text            = CTextBuilder::begin()->text("First")->color([] { return CHyprColor{1.F, 1.F, 1.F, 1.F}; })->async(false)->commence();

    GLuint framebuffer = 0, texture = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
        text.reset();
        surface.reset();
        backend->destroy();
    }};

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 200, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    // only one frame, and from scratch
    const auto IS_DRAWN = [&surface] {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        surface->render(0);

        std::vector<GLubyte> pixels(200 * 64 * 4);
        glReadPixels(0, 0, 200, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return std::ranges::any_of(pixels, [](const auto& p) { return p > 100; });
    };

    surface->rootElement()->addChild(text);
    surface->resize({200, 64}, {200, 64}, 1.F);

    EXPECT_TRUE(IS_DRAWN());
    EXPECT_TRUE(IS_DRAWN());

    for (const auto& t : {"Second", "Something longer", "3"}) {
        text->setText(t);
        EXPECT_TRUE(IS_DRAWN()) << t;
    }
}

TEST_F(CEmbeddedRendererTest, textDrawnPastItsBoxIsCleanedUp) {
    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop = makeShared<CTestEventLoop>();
    auto backend           = IEmbeddedBackend::create(creationData);
    auto surface           = backend->createSurface();

    // too short for the lines it wraps into, so they go past the bottom of it
    auto   box  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {40, 10}})->commence();
    auto   text = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->noEllipsize(true)->color([] { return CHyprColor{1.F, 1.F, 1.F, 1.F}; })->async(false)->commence();

    GLuint framebuffer = 0, texture = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
        text.reset();
        box.reset();
        surface.reset();
        backend->destroy();
    }};

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    // the bottom 40 rows (top row first), well under the box and anything that fits in it
    const auto DRAWN_UNDER = [] {
        std::vector<GLubyte> pixels(64 * 40 * 4);
        glReadPixels(0, 24, 64, 40, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return std::ranges::any_of(pixels, [](const auto& p) { return p > 100; });
    };

    box->addChild(text);
    surface->rootElement()->addChild(box);
    surface->resize({64, 64}, {64, 64}, 1.F);

    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    surface->render(0);
    surface->render(0);
    ASSERT_TRUE(DRAWN_UNDER());

    // only what's damaged is drawn again from here, with the damage of the frame before, like windows do
    const auto RENDER_DAMAGED = [&surface] {
        for (int frame = 0; frame < 4; ++frame) {
            surface->render(2);
        }
    };

    RENDER_DAMAGED();
    ASSERT_TRUE(DRAWN_UNDER());

    text->setText("x");
    RENDER_DAMAGED();

    EXPECT_FALSE(DRAWN_UNDER());
}

// 4x4, red and then blue, 100ms each, looping forever
static constexpr auto ANIMATED_GIF = std::to_array<uint8_t>({
    0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x04, 0x00, 0x04, 0x00, 0x81, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x21, 0xff, 0x0b, 0x4e, 0x45, 0x54, 0x53, 0x43, 0x41, 0x50, 0x45, 0x32, 0x2e, 0x30, 0x03, 0x01, 0x00, 0x00, 0x00, 0x21, 0xf9, 0x04, 0x00,
    0x0a, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x08, 0x09, 0x00, 0x01, 0x08, 0x1c, 0x48, 0xb0, 0x20, 0x80,
    0x80, 0x00, 0x21, 0xf9, 0x04, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x81, 0x00, 0x00, 0xff, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x01, 0x08, 0x1c, 0x48, 0xb0, 0x20, 0x80, 0x80, 0x00, 0x3b,
});

TEST_F(CEmbeddedRendererTest, animatedImagesOnlyAdvanceWhenPainted) {
    constexpr std::array<GLubyte, 4> RED = {255, 0, 0, 255}, BLUE = {0, 0, 255, 255};

    const auto                       EVENT_LOOP = makeShared<CTestEventLoop>();
    IEmbeddedBackend::SCreationData  creationData;
    creationData.eventLoop = EVENT_LOOP;
    auto   backend         = IEmbeddedBackend::create(creationData);
    auto   surface         = backend->createSurface();
    auto   image           = CImageBuilder::begin()->data({ANIMATED_GIF.begin(), ANIMATED_GIF.end()})->sync(true)->commence();

    GLuint framebuffer = 0, texture = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &texture);
    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
        image.reset();
        surface.reset();
        backend->destroy();
    }};

    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    // sync images still take a few frames to load and get uploaded
    const auto RENDER = [&surface] {
        for (int frame = 0; frame < 4; ++frame) {
            surface->render(0);
        }

        std::array<GLubyte, 4> pixel = {};
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    surface->rootElement()->addChild(image);
    surface->resize({16, 16}, {16, 16}, 1.F);

    EXPECT_EQ(RENDER(), RED);
    EXPECT_EQ(EVENT_LOOP->pendingTimers(), 1);

    EVENT_LOOP->fireTimers();
    EXPECT_EQ(RENDER(), BLUE);
    EXPECT_EQ(EVENT_LOOP->pendingTimers(), 1);

    // the next frame isn't painted, so the one after it isn't armed
    image->setVisible(false);
    EVENT_LOOP->fireTimers();
    RENDER();
    EXPECT_EQ(EVENT_LOOP->pendingTimers(), 0);

    // loops back around
    image->setVisible(true);
    EXPECT_EQ(RENDER(), RED);
    EXPECT_EQ(EVENT_LOOP->pendingTimers(), 1);

    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(CEmbeddedRendererTest, stillImagesDontAnimate) {
    const auto                      EVENT_LOOP = makeShared<CTestEventLoop>();
    IEmbeddedBackend::SCreationData creationData;
    creationData.eventLoop                = EVENT_LOOP;
    auto                          backend = IEmbeddedBackend::create(creationData);
    auto                          surface = backend->createSurface();
    auto                          image   = CImageBuilder::begin()->data({ANIMATED_GIF.begin(), ANIMATED_GIF.end()})->sync(true)->animate(false)->commence();

    Hyprutils::Utils::CScopeGuard cleanup{[&] {
        image.reset();
        surface.reset();
        backend->destroy();
    }};

    surface->rootElement()->addChild(image);
    surface->resize({16, 16}, {16, 16}, 1.F);

    for (int frame = 0; frame < 4; ++frame) {
        surface->render(0);
    }

    EXPECT_EQ(EVENT_LOOP->pendingTimers(), 0);
}
