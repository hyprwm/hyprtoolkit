#include <gtest/gtest.h>

#include <core/InternalBackend.hpp>
#include <hyprtoolkit/core/Timer.hpp>

#include "../tricks/TestBackend.hpp"

using namespace Hyprtoolkit;

class CTimerTest : public testing::Test {
  protected:
    void SetUp() override {
        m_backend = makeShared<Tests::CTestBackend>();
        g_backend = m_backend;
    }

    void TearDown() override {
        g_backend.reset();
    }

    SP<Tests::CTestBackend> m_backend;
};

TEST_F(CTimerTest, simpleTimerFiresOnce) {
    int        fired = 0;
    const auto timer = g_backend->addTimer(std::chrono::seconds(1), [&fired] { ++fired; });
    ASSERT_TRUE(timer);

    m_backend->fireTimers();
    m_backend->fireTimers();
    EXPECT_EQ(fired, 1);
}
