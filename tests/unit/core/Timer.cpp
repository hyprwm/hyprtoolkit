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

TEST_F(CTimerTest, repeatingTimerRunsUntilCancelled) {
    int        fired = 0, forgotten = 0;
    const auto timer = g_backend->addRepeatingTimer(std::chrono::seconds(1), [&fired] { ++fired; });
    g_backend->addRepeatingTimer(std::chrono::seconds(1), [&forgotten] { ++forgotten; });

    m_backend->fireTimers();
    m_backend->fireTimers();
    EXPECT_EQ(fired, 2);
    EXPECT_FALSE(timer->cancelled());

    timer->cancel();
    m_backend->fireTimers();
    EXPECT_EQ(fired, 2);
    EXPECT_TRUE(timer->cancelled());

    // nobody held on to this one
    EXPECT_EQ(forgotten, 3);
}

TEST_F(CTimerTest, repeatingTimerCanCancelItself) {
    int                 fired = 0;
    SP<CRepeatingTimer> timer;
    timer = g_backend->addRepeatingTimer(std::chrono::seconds(1), [&fired, &timer] {
        ++fired;
        timer->cancel();
        timer.reset();
    });

    m_backend->fireTimers();
    m_backend->fireTimers();
    EXPECT_EQ(fired, 1);
}
