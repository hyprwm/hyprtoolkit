#include <gtest/gtest.h>

#include <array>
#include <fcntl.h>

#include <hyprutils/os/FileDescriptor.hpp>

#include <core/InternalBackend.hpp>
#include <renderer/RendererTexture.hpp>
#include <renderer/gl/OpenGL.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::OS;

// needs a gpu, but no compositor
class CTextureTest : public testing::Test {
  protected:
    void SetUp() override {
        m_fd = CFileDescriptor{open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC)};
        if (!m_fd.isValid())
            GTEST_SKIP() << "No render node";

        Tests::Tricks::createBackendSupport();
        g_openGL   = makeShared<COpenGLRenderer>(m_fd.get());
        g_renderer = g_openGL;
    }

    void TearDown() override {
        g_renderer.reset();
        g_openGL.reset();
    }

    void fill(const CBox& box, double r, double g, double b) {
        const auto CAIRO = cairo_create(m_surface.cairo());
        cairo_set_source_rgb(CAIRO, r, g, b);
        cairo_rectangle(CAIRO, box.x, box.y, box.w, box.h);
        cairo_fill(CAIRO);
        cairo_destroy(CAIRO);
        cairo_surface_flush(m_surface.cairo());
    }

    void expectPixel(const SP<IRendererTexture>& tex, const Vector2D& pos, const std::array<uint8_t, 4>& bgra) {
        // reading back ignores the swizzle
        const auto PIXELS = g_renderer->readTexture(tex, {pos, {1, 1}});
        EXPECT_TRUE(std::ranges::equal(PIXELS, bgra)) << pos.x << ", " << pos.y;
    }

    CFileDescriptor m_fd;
    CCairoSurface   m_surface{cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 16, 8)};
};

TEST_F(CTextureTest, createTextureUploadsEverything) {
    fill({0, 0, 16, 8}, 1, 0, 0);
    fill({15, 7, 1, 1}, 0, 1, 0);

    const auto TEX = g_renderer->createTexture(m_surface);
    ASSERT_TRUE(TEX);
    EXPECT_EQ(TEX->size(), Vector2D(16, 8));

    expectPixel(TEX, {0, 0}, {0, 0, 255, 255});
    expectPixel(TEX, {15, 7}, {0, 255, 0, 255});
}

TEST_F(CTextureTest, updateTextureOnlyUploadsTheRegion) {
    fill({0, 0, 16, 8}, 1, 0, 0);

    const auto TEX = g_renderer->createTexture(m_surface);
    ASSERT_TRUE(TEX);

    fill({0, 0, 16, 8}, 0, 0, 1);
    g_renderer->updateTexture(TEX, m_surface, CRegion{CBox{3, 2, 4, 3}}.add(CBox{12, 6, 100, 100}));

    expectPixel(TEX, {3, 2}, {255, 0, 0, 255});
    expectPixel(TEX, {6, 4}, {255, 0, 0, 255});
    expectPixel(TEX, {15, 7}, {255, 0, 0, 255});

    expectPixel(TEX, {2, 2}, {0, 0, 255, 255});
    expectPixel(TEX, {7, 4}, {0, 0, 255, 255});
    expectPixel(TEX, {3, 5}, {0, 0, 255, 255});
}

TEST_F(CTextureTest, tooBigIsRefused) {
    CCairoSurface surface{cairo_image_surface_create(CAIRO_FORMAT_ARGB32, g_renderer->getMaxTextureSize() + 1, 1)};

    EXPECT_FALSE(g_renderer->createTexture(surface));
}
