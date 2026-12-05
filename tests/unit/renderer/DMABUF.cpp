#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <span>
#include <fcntl.h>
#include <gbm.h>
#include <xf86drm.h>

#include <drm_fourcc.h>

#include <core/InternalBackend.hpp>
#include <core/platforms/WaylandPlatform.hpp>
#include <renderer/RendererTexture.hpp>
#include <renderer/gl/OpenGL.hpp>

#include <screencopy/ScreencopyFormat.hpp>
#include <screencopy/WaylandScreencopyFrame.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::OS;

// needs a gpu, but no compositor
class CDMABUFTest : public testing::Test {
  protected:
    void SetUp() override {
        m_fd = CFileDescriptor{open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC)};
        if (!m_fd.isValid())
            GTEST_SKIP() << "No render node";

        m_gbm = gbm_create_device(m_fd.get());
        if (!m_gbm)
            GTEST_SKIP() << "No gbm device";

        Tests::Tricks::createBackendSupport();
        g_openGL   = makeShared<COpenGLRenderer>(m_fd.get());
        g_renderer = g_openGL;
    }

    void TearDown() override {
        g_renderer.reset();
        g_openGL.reset();

        m_planeFD.reset();
        if (m_bo)
            gbm_bo_destroy(m_bo);
        if (m_gbm)
            gbm_device_destroy(m_gbm);
    }

    // xrgb, every pixel is its own position: {x * 10, y * 10, 200}. The X is garbage.
    bool makeBuffer(const Vector2D& size) {
        m_bo = gbm_bo_create(m_gbm, size.x, size.y, DRM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
        if (!m_bo)
            return false;

        uint32_t   stride  = 0;
        void*      mapping = nullptr;
        const auto DATA    = sc<uint8_t*>(gbm_bo_map(m_bo, 0, 0, size.x, size.y, GBM_BO_TRANSFER_WRITE, &stride, &mapping));
        if (!DATA)
            return false;

        for (int y = 0; y < size.y; ++y) {
            for (int x = 0; x < size.x; ++x) {
                const std::array<uint8_t, 4> BGRX = {200, sc<uint8_t>(y * 10), sc<uint8_t>(x * 10), 77};
                std::ranges::copy(BGRX, DATA + (y * stride) + (x * 4));
            }
        }

        gbm_bo_unmap(m_bo, mapping);

        m_planeFD = CFileDescriptor{gbm_bo_get_fd_for_plane(m_bo, 0)};
        m_attrs   = {
            .success  = true,
            .size     = size,
            .format   = DRM_FORMAT_XRGB8888,
            .modifier = gbm_bo_get_modifier(m_bo),
            .planes   = 1,
            .offsets  = {gbm_bo_get_offset(m_bo, 0)},
            .strides  = {gbm_bo_get_stride_for_plane(m_bo, 0)},
            .fds      = {m_planeFD.get(), -1, -1, -1},
        };

        return m_planeFD.isValid();
    }

    CFileDescriptor          m_fd, m_planeFD;
    gbm_device*              m_gbm = nullptr;
    gbm_bo*                  m_bo  = nullptr;
    Aquamarine::SDMABUFAttrs m_attrs;
};

TEST_F(CDMABUFTest, importedTexturesHaveAnUprightSize) {
    if (!makeBuffer({16, 8}))
        GTEST_SKIP() << "Can't make a linear buffer";

    const auto NORMAL = g_renderer->importTexture({.attrs = m_attrs});
    if (!NORMAL)
        GTEST_SKIP() << "Can't import a linear buffer";

    EXPECT_EQ(NORMAL->size(), Vector2D(16, 8));

    const auto ROTATED = g_renderer->importTexture({.attrs = m_attrs, .fitMode = IMAGE_FIT_MODE_COVER, .transform = HYPRUTILS_TRANSFORM_90});
    ASSERT_TRUE(ROTATED);
    EXPECT_EQ(ROTATED->size(), Vector2D(8, 16));
    EXPECT_EQ(ROTATED->fitMode(), IMAGE_FIT_MODE_COVER);
}

TEST_F(CDMABUFTest, texturesReadBackAsRGBA) {
    if (!makeBuffer({16, 8}))
        GTEST_SKIP() << "Can't make a linear buffer";

    const auto TEX = g_renderer->importTexture({.attrs = m_attrs});
    if (!TEX)
        GTEST_SKIP() << "Can't import a linear buffer";

    const auto PIXELS = g_renderer->readTexture(TEX, {3, 2, 5, 4});
    ASSERT_EQ(PIXELS.size(), 5 * 4 * 4);

    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 5; ++x) {
            SCOPED_TRACE(::testing::Message() << x << ", " << y);

            // the X is garbage, but has to be opaque
            const std::array<uint8_t, 4> EXPECTED = {sc<uint8_t>((x + 3) * 10), sc<uint8_t>((y + 2) * 10), 200, 255};
            EXPECT_TRUE(std::ranges::equal(std::span{PIXELS}.subspan(((y * 5) + x) * 4, 4), EXPECTED));
        }
    }
}

TEST_F(CDMABUFTest, screencopyFramesOutliveThePlatform) {
    Aquamarine::SBackendImplementationOptions implementation;
    implementation.backendType = Aquamarine::eBackendType::AQ_BACKEND_NULL;

    auto aqBackend        = Aquamarine::CBackend::create({implementation}, Aquamarine::SBackendOptions{});
    auto platform         = makeUnique<CWaylandPlatform>();
    platform->m_allocator = Aquamarine::CGBMAllocator::create(m_fd.duplicate().take(), aqBackend);
    if (!platform->m_allocator)
        GTEST_SKIP() << "No gbm allocator";

    const auto FORMAT = Screencopy::pickFormat({{.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = g_renderer->importableModifiers(DRM_FORMAT_XRGB8888)}},
                                               [](uint32_t drmFormat) { return g_renderer->importableModifiers(drmFormat); });
    if (!FORMAT)
        GTEST_SKIP() << "No explicit modifiers";

    auto buffer = platform->allocateCaptureBuffer({64, 32}, *FORMAT);
    ASSERT_TRUE(buffer);
    EXPECT_TRUE(std::ranges::contains(FORMAT->modifiers, buffer->dmabuf().modifier));

    const auto FRAME = makeShared<CWaylandScreencopyFrame>(buffer, platform->m_allocator, HYPRUTILS_TRANSFORM_90);
    buffer.reset();
    platform.reset();
    aqBackend.reset();

    EXPECT_EQ(FRAME->size(), Vector2D(32, 64));

    const auto ALL = FRAME->readPixels();
    ASSERT_TRUE(ALL);
    EXPECT_EQ(ALL->size, Vector2D(32, 64));
    EXPECT_EQ(ALL->data.size(), 32 * 64 * 4);

    const auto CUT_OFF = FRAME->readPixels(CBox{30, 60, 100, 100});
    ASSERT_TRUE(CUT_OFF);
    EXPECT_EQ(CUT_OFF->size, Vector2D(2, 4));
    EXPECT_EQ(CUT_OFF->data.size(), 2 * 4 * 4);

    EXPECT_FALSE(FRAME->readPixels(CBox{32, 0, 10, 10}));
    EXPECT_FALSE(FRAME->readPixels(CBox{5, 5, 0, 0}));

    g_renderer.reset();
    g_openGL.reset();

    EXPECT_FALSE(FRAME->readPixels());

    const auto EXPORTED = FRAME->exportDMABUF();
    ASSERT_TRUE(EXPORTED);
    EXPECT_EQ(EXPORTED->size, Vector2D(64, 32));
    EXPECT_EQ(EXPORTED->format, DRM_FORMAT_XRGB8888);
    EXPECT_EQ(EXPORTED->transform, HYPRUTILS_TRANSFORM_90);
    ASSERT_FALSE(EXPORTED->planes.empty());
    EXPECT_TRUE(EXPORTED->planes[0].fd.isValid());
}
