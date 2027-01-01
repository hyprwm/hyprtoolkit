#include <gtest/gtest.h>

#include <algorithm>

#include <core/AnimationManager.hpp>
#include <core/InternalBackend.hpp>
#include <helpers/SmoothScroll.hpp>
#include <palette/ConfigManager.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;

class CSmoothScrollTest : public testing::Test {
  protected:
    void SetUp() override {
        Tests::Tricks::createBackendSupport();
    }

    void wheel(float delta) {
        m_scroll.axis({.axis = Input::AXIS_AXIS_VERTICAL, .delta = delta, .source = Input::AXIS_SOURCE_WHEEL});
    }

    void finger(float delta, uint32_t timeMs) {
        m_scroll.axis({.axis = Input::AXIS_AXIS_VERTICAL, .delta = delta, .source = Input::AXIS_SOURCE_FINGER, .timeMs = timeMs});
    }

    void lift(uint32_t timeMs) {
        m_scroll.axis({.axis = Input::AXIS_AXIS_VERTICAL, .source = Input::AXIS_SOURCE_FINGER, .stop = true, .timeMs = timeMs});
    }

    // 1px/ms in 50ms, which goes on for another 500
    void flick(float direction = 1.F) {
        for (uint32_t t = 0; t < 50; t += 10) {
            finger(10 * direction, 1000 + t);
        }

        lift(1050);
    }

    double        m_pos = 0;
    double        m_max = 400;

    CSmoothScroll m_scroll{
        [this](double step) { return std::clamp(step, -m_pos, m_max - m_pos); },
        [this](double step) { m_pos += step; },
    };
};

TEST_F(CSmoothScrollTest, onlyTheWheelIsAnimated) {
    m_scroll.axis({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 10.5F, .source = Input::AXIS_SOURCE_FINGER});
    EXPECT_DOUBLE_EQ(m_pos, 10.5);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);

    wheel(15);
    EXPECT_DOUBLE_EQ(m_pos, 10.5);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 60);

    Tests::Tricks::advanceAnimations(0.5F);
    EXPECT_DOUBLE_EQ(m_pos, 40.5);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 30);

    // a finger takes over from where it is
    m_scroll.axis({.axis = Input::AXIS_AXIS_VERTICAL, .delta = 1.F, .source = Input::AXIS_SOURCE_FINGER});
    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_DOUBLE_EQ(m_pos, 41.5);
}

TEST_F(CSmoothScrollTest, clicksAddUp) {
    wheel(15);
    Tests::Tricks::advanceAnimations(0.5F);
    wheel(15);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 90);

    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_DOUBLE_EQ(m_pos, 120);

    // and the next ones start over
    wheel(-15);
    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_DOUBLE_EQ(m_pos, 60);
}

// what went past the end isn't there to scroll back through
TEST_F(CSmoothScrollTest, doesntQueueUpPastTheEnd) {
    wheel(1000);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 400);

    wheel(-15);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 340);

    // the content got shorter on the way
    m_max = 200;
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 200);

    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_DOUBLE_EQ(m_pos, 200);
}

// owners can round where they are, so what doesn't make a pixel can't get lost
TEST_F(CSmoothScrollTest, movesByWholePixels) {
    wheel(2.6F); // 10.4

    Tests::Tricks::advanceAnimations(0.04F);
    EXPECT_DOUBLE_EQ(m_pos, 0);

    Tests::Tricks::advanceAnimations(0.5F);
    EXPECT_DOUBLE_EQ(m_pos, 5);

    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_NEAR(m_pos, 10.4, 0.001);
}

TEST_F(CSmoothScrollTest, springsBounceOffTheEnd) {
    m_pos = 380;
    wheel(4); // 396

    Tests::Tricks::advanceAnimations(0.99F);
    EXPECT_DOUBLE_EQ(m_pos, 396);

    // past the target and the end, which doesn't change where it ends up
    const auto VAR = g_animationManager->m_vActiveAnimatedVariables.at(0);
    auto*      var = dynamic_cast<CAnimatedVariable<float>*>(VAR.get());
    ASSERT_TRUE(var);
    var->value() = 30;
    var->onUpdate();
    EXPECT_DOUBLE_EQ(m_pos, 400);

    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_DOUBLE_EQ(m_pos, 396);
}

TEST_F(CSmoothScrollTest, noAnimationIsImmediate) {
    wheel(15);

    // finishes what's going on
    m_scroll.setAnimation(SNoAnimation{});
    EXPECT_DOUBLE_EQ(m_pos, 60);

    wheel(15);
    EXPECT_DOUBLE_EQ(m_pos, 120);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);
}

TEST_F(CSmoothScrollTest, keepsGoingWhenLetGo) {
    m_max = 10000;

    flick();
    EXPECT_DOUBLE_EQ(m_pos, 50);
    EXPECT_NEAR(m_scroll.remaining(), 500, 0.001);

    Tests::Tricks::advanceAnimations(0.5F);
    EXPECT_DOUBLE_EQ(m_pos, 300);

    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_NEAR(m_pos, 550, 0.001);

    flick(-1.F);
    Tests::Tricks::advanceAnimations(1.F);
    EXPECT_NEAR(m_pos, 0, 0.001);
}

TEST_F(CSmoothScrollTest, staysWhenTheFingersWereStill) {
    // rested before they were lifted
    finger(10, 1000);
    finger(10, 1010);
    lift(1200);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);

    // barely moved
    finger(0.2F, 2000);
    finger(0.2F, 2010);
    lift(2020);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);

    // no idea how fast it was, like from hosts that don't tell
    finger(10, 0);
    finger(10, 0);
    lift(0);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);
}

// at full speed, and it's over there instead of waiting for the animation
TEST_F(CSmoothScrollTest, kineticRunsIntoTheEnd) {
    m_max = 250;

    flick();
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 200);

    Tests::Tricks::advanceAnimations(0.25F);
    EXPECT_DOUBLE_EQ(m_pos, 175);

    Tests::Tricks::advanceAnimations(0.5F);
    EXPECT_DOUBLE_EQ(m_pos, 250);
    EXPECT_FALSE(g_animationManager->shouldTickForNext());

    // doesn't go on when there's more later
    m_max = 1000;
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);
}

TEST_F(CSmoothScrollTest, inputTakesOverFromKinetic) {
    m_max = 10000;

    flick();
    Tests::Tricks::advanceAnimations(0.5F);
    finger(1, 2000);
    EXPECT_DOUBLE_EQ(m_pos, 301);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);

    // the wheel goes as far as it always does
    flick();
    wheel(15);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 60);
}

TEST_F(CSmoothScrollTest, canBeTurnedOffInTheConfig) {
    g_config->m_config->parseDynamic("smooth_scroll", "0");

    // whatever the app wants
    m_scroll.setAnimation(AnimationPresets::Slow);
    wheel(15);
    EXPECT_DOUBLE_EQ(m_pos, 60);

    // one doesn't turn off the other
    flick();
    EXPECT_GT(m_scroll.remaining(), 0);
    m_scroll.stop();

    g_config->m_config->parseDynamic("smooth_scroll", "1");
    g_config->m_config->parseDynamic("kinetic_scroll", "0");

    flick();
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 0);

    wheel(15);
    EXPECT_DOUBLE_EQ(m_scroll.remaining(), 60);
}
