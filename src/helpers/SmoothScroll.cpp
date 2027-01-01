#include "SmoothScroll.hpp"

#include <cmath>
#include <utility>

#include "../core/AnimationManager.hpp"
#include "../core/InternalBackend.hpp"
#include "../palette/ConfigManager.hpp"

using namespace Hyprtoolkit;

// a wheel click is usually 15px, which barely moves anything. Touchpads already scroll by the pixel.
constexpr float WHEEL_SCROLL_MULTIPLIER = 4.F;

// how far back to look for the speed fingers were lifted at, and how long they can be still before that
constexpr uint32_t VELOCITY_WINDOW_MS = 100;
constexpr uint32_t MAX_REST_MS        = 50;

// in px/ms, slower is meant to stay where it is
constexpr double MIN_KINETIC_VELOCITY = 0.05;

// starts out at full speed and takes its time to stop, like something sliding does
static const SBezierAnimation KINETIC_ANIMATION = {
    .duration = std::chrono::milliseconds{2000},
    .control1 = {0.25, 1.0},
    .control2 = {0.3, 1.0},
};

CSmoothScroll::CSmoothScroll(std::function<double(double)>&& clampStep, std::function<void(double)>&& move) : m_clampStep(std::move(clampStep)), m_move(std::move(move)) {
    ;
}

void CSmoothScroll::setAnimation(const SAnimation& animation) {
    m_animation = animation;

    if (m_travelled && !m_kinetic && std::holds_alternative<SNoAnimation>(animation))
        m_travelled->warp();
}

void CSmoothScroll::axis(const Input::SAxisEvent& event) {
    if (event.stop) {
        startKinetic(event.timeMs);
        return;
    }

    const bool WHEEL = event.source == Input::AXIS_SOURCE_WHEEL || event.source == Input::AXIS_SOURCE_WHEEL_TILT;

    std::erase_if(m_fingerMoves, [&event](const auto& move) { return event.timeMs - move.timeMs > VELOCITY_WINDOW_MS; });

    // without the time there's no speed, and they'd never get old
    if (event.source == Input::AXIS_SOURCE_FINGER && event.timeMs != 0)
        m_fingerMoves.emplace_back(event.delta, event.timeMs);

    // the wheel doesn't add to it
    stopKinetic();

    scrollBy(event.delta * (WHEEL ? WHEEL_SCROLL_MULTIPLIER : 1.F), WHEEL);
}

void CSmoothScroll::scrollBy(double distance, bool animate) {
    if (!animate || std::holds_alternative<SNoAnimation>(m_animation) || !g_config->smoothScroll()) {
        stop();

        const double STEP = m_clampStep(distance);
        if (STEP != 0)
            m_move(STEP);

        return;
    }

    // on its way there already
    if (distance == 0)
        return;

    // clamped here already, so it eases into the end instead of running into it
    const double TARGET = m_clampStep(remaining() + distance);

    m_kinetic = false;
    animateBy(TARGET, m_animation);
}

void CSmoothScroll::startKinetic(uint32_t timeMs) {
    auto moves = std::exchange(m_fingerMoves, {});
    std::erase_if(moves, [timeMs](const auto& move) { return timeMs - move.timeMs > VELOCITY_WINDOW_MS; });

    if (!g_config->kineticScroll())
        return;

    if (moves.size() < 2 || timeMs - moves.back().timeMs > MAX_REST_MS)
        return;

    const uint32_t ELAPSED = moves.back().timeMs - moves.front().timeMs;
    if (ELAPSED == 0)
        return;

    // the first one was made before the time we're looking at
    double moved = 0;
    for (size_t i = 1; i < moves.size(); ++i) {
        moved += moves.at(i).delta;
    }

    const double VELOCITY = moved / ELAPSED;
    if (std::abs(VELOCITY) < MIN_KINETIC_VELOCITY)
        return;

    // the curve starts out at control1's slope, so this far is where it starts out as fast as the fingers were
    const double DISTANCE = VELOCITY * KINETIC_ANIMATION.duration.count() * KINETIC_ANIMATION.control1.x / KINETIC_ANIMATION.control1.y;
    if (m_clampStep(DISTANCE) == 0)
        return;

    // not clamped, it would be slower than the fingers close to the end
    m_kinetic = true;
    animateBy(DISTANCE, KINETIC_ANIMATION);
}

void CSmoothScroll::animateBy(double distance, const SAnimation& animation) {
    const auto CONFIG = g_animationManager->configFor(animation);

    if (!m_travelled) {
        g_animationManager->createAnimation(0.F, m_travelled, CONFIG);
        m_travelled->setUpdateCallback([this](auto) { onTick(); });
    }

    if (!m_travelled->isBeingAnimated()) {
        m_applied = 0;
        m_travelled->setValueAndWarp(0.F);
    }

    m_travelled->setConfig(CONFIG);
    *m_travelled = m_applied + distance;
}

void CSmoothScroll::stop() {
    if (!m_travelled || !m_travelled->isBeingAnimated())
        return;

    m_applied = m_travelled->value();
    m_travelled->setValueAndWarp(m_travelled->value());
}

void CSmoothScroll::stopKinetic() {
    if (m_kinetic)
        stop();
}

double CSmoothScroll::remaining() const {
    if (!m_travelled || !m_travelled->isBeingAnimated())
        return 0;

    return m_clampStep(m_travelled->goal() - m_applied);
}

void CSmoothScroll::onTick() {
    const double LEFT = m_travelled->value() - m_applied;
    const bool   DONE = m_travelled->value() == m_travelled->goal();

    // by whole pixels until the end. Less doesn't show, and gets lost if the owner rounds where it is
    const double WANTED = DONE ? LEFT : std::round(LEFT);
    const double STEP   = m_clampStep(WANTED);

    if (STEP != 0) {
        m_applied += STEP;
        m_move(STEP);
    }

    // ran into the end
    if (m_kinetic && STEP != WANTED)
        stop();
}
