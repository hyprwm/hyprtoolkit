#include <gtest/gtest.h>

#include <array>
#include <fcntl.h>

#include <hyprgraphics/resource/resources/TextResource.hpp>
#include <hyprutils/os/FileDescriptor.hpp>

#include <core/InternalBackend.hpp>
#include <renderer/RendererTexture.hpp>
#include <renderer/gl/GLTexture.hpp>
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

    // bytes in memory order, so BGRA for the default format
    static void fill(CPixelBuffer& buffer, const CBox& box, const std::array<uint8_t, 4>& bytes) {
        for (size_t y = box.y; y < box.y + box.h; ++y) {
            for (size_t x = box.x; x < box.x + box.w; ++x) {
                std::ranges::copy(bytes, buffer.data().begin() + (y * buffer.stride()) + (x * 4));
            }
        }
    }

    void fill(const CBox& box, const std::array<uint8_t, 4>& bgra) {
        fill(*m_buffer, box, bgra);
    }

    void expectPixel(const SP<IRendererTexture>& tex, const Vector2D& pos, const std::array<uint8_t, 4>& bgra) {
        // reading back follows the swizzle
        const auto                   PIXELS = g_renderer->readTexture(tex, {pos, {1, 1}});
        const std::array<uint8_t, 4> RGBA   = {bgra[2], bgra[1], bgra[0], bgra[3]};
        EXPECT_TRUE(std::ranges::equal(PIXELS, RGBA)) << pos.x << ", " << pos.y;
    }

    // as if the gatherer had it done
    static SP<IRendererTexture> upload(ASP<Hyprgraphics::IAsyncResource> resource) {
        resource->render();
        resource->m_ready = true;

        return g_renderer->uploadTexture({.resource = resource});
    }

    static SP<IRendererTexture> uploadText(std::string&& text) {
        const auto TEXT = makeAtomicShared<Hyprgraphics::CTextResource>(Hyprgraphics::CTextResource::STextResourceData{.text = std::move(text)});
        return upload(ASP<Hyprgraphics::IAsyncResource>(TEXT));
    }

    CFileDescriptor  m_fd;
    SP<CPixelBuffer> m_buffer = CPixelBuffer::create({16, 8}).value();
};

TEST_F(CTextureTest, createTextureUploadsEverything) {
    fill({0, 0, 16, 8}, {0, 0, 255, 255});
    fill({15, 7, 1, 1}, {0, 255, 0, 255});

    const auto TEX = g_renderer->createTexture(*m_buffer);
    ASSERT_TRUE(TEX);
    EXPECT_EQ(TEX->size(), Vector2D(16, 8));

    expectPixel(TEX, {0, 0}, {0, 0, 255, 255});
    expectPixel(TEX, {15, 7}, {0, 255, 0, 255});
}

TEST_F(CTextureTest, createTextureFollowsTheStride) {
    constexpr size_t STRIDE = 20 * 4;

    auto             buffer = CPixelBuffer::create(std::vector<uint8_t>(STRIDE * 8), {16, 8}, PIXEL_FORMAT_ARGB8888, STRIDE).value();
    fill(*buffer, {0, 0, 16, 8}, {0, 0, 255, 255});
    fill(*buffer, {0, 7, 1, 1}, {0, 255, 0, 255});

    const auto TEX = g_renderer->createTexture(*buffer);
    ASSERT_TRUE(TEX);

    expectPixel(TEX, {15, 0}, {0, 0, 255, 255});
    expectPixel(TEX, {0, 7}, {0, 255, 0, 255});
}

TEST_F(CTextureTest, swizzleFollowsTheFormat) {
    const auto SWIZZLE_OF = [](const SP<IRendererTexture>& tex) {
        std::array<GLint, 4> result = {};
        const auto           GLTEX  = reinterpretPointerCast<CGLTexture>(tex);

        GLTEX->bind();
        glGetTexParameteriv(GLTEX->m_target, GL_TEXTURE_SWIZZLE_R, &result[0]);
        glGetTexParameteriv(GLTEX->m_target, GL_TEXTURE_SWIZZLE_G, &result[1]);
        glGetTexParameteriv(GLTEX->m_target, GL_TEXTURE_SWIZZLE_B, &result[2]);
        glGetTexParameteriv(GLTEX->m_target, GL_TEXTURE_SWIZZLE_A, &result[3]);
        glBindTexture(GLTEX->m_target, 0);

        return result;
    };

    const std::array<std::pair<ePixelFormat, std::array<GLint, 4>>, 4> EXPECTED = {{
        {PIXEL_FORMAT_ARGB8888, {GL_BLUE, GL_GREEN, GL_RED, GL_ALPHA}},
        {PIXEL_FORMAT_XRGB8888, {GL_BLUE, GL_GREEN, GL_RED, GL_ONE}},
        {PIXEL_FORMAT_ABGR8888, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}},
        {PIXEL_FORMAT_XBGR8888, {GL_RED, GL_GREEN, GL_BLUE, GL_ONE}},
    }};

    for (const auto& [format, swizzle] : EXPECTED) {
        const auto TEX = g_renderer->createTexture(*CPixelBuffer::create({4, 4}, format).value());
        ASSERT_TRUE(TEX);
        EXPECT_EQ(SWIZZLE_OF(TEX), swizzle) << sc<int>(format);
    }
}

TEST_F(CTextureTest, updateTextureOnlyUploadsTheRegion) {
    fill({0, 0, 16, 8}, {0, 0, 255, 255});

    const auto TEX = g_renderer->createTexture(*m_buffer);
    ASSERT_TRUE(TEX);

    fill({0, 0, 16, 8}, {255, 0, 0, 255});
    g_renderer->updateTexture(TEX, *m_buffer, CRegion{CBox{3, 2, 4, 3}}.add(CBox{12, 6, 100, 100}));

    expectPixel(TEX, {3, 2}, {255, 0, 0, 255});
    expectPixel(TEX, {6, 4}, {255, 0, 0, 255});
    expectPixel(TEX, {15, 7}, {255, 0, 0, 255});

    expectPixel(TEX, {2, 2}, {0, 0, 255, 255});
    expectPixel(TEX, {7, 4}, {0, 0, 255, 255});
    expectPixel(TEX, {3, 5}, {0, 0, 255, 255});
}

TEST_F(CTextureTest, tooBigIsRefused) {
    // allocating ones are capped below what some gpus allow
    const size_t WIDTH  = g_renderer->getMaxTextureSize() + 1;
    auto         buffer = CPixelBuffer::create(std::vector<uint8_t>(WIDTH * 4), Vector2D{sc<double>(WIDTH), 1.0}, PIXEL_FORMAT_ARGB8888).value();

    EXPECT_FALSE(g_renderer->createTexture(*buffer));
}

TEST_F(CTextureTest, emptyTextIsAsTallAsALine) {
    const auto EMPTY = uploadText("");
    const auto LINE  = uploadText("a");

    ASSERT_GT(LINE->size().y, 0);
    EXPECT_EQ(EMPTY->size(), Vector2D(0.0, LINE->size().y));
}

TEST_F(CTextureTest, failedResourcesHaveNoSize) {
    class CFailedResource : public Hyprgraphics::IAsyncResource {
      public:
        void render() override {
            ;
        }
    };

    const auto FAILED = makeAtomicShared<CFailedResource>();
    EXPECT_EQ(upload(ASP<Hyprgraphics::IAsyncResource>(FAILED))->size(), Vector2D{});
}
