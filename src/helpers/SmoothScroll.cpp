#include "SmoothScroll.hpp"

#include <cmath>

#include "../core/AnimationManager.hpp"

using namespace Hyprtoolkit;

// a wheel click is usually 15px, which barely moves anything. Touchpads already scroll by the pixel.
constexpr float WHEEL_SCROLL_MULTIPLIER = 4.F;

CSmoothScroll::CSmoothScroll(std::function<double(double)>&& clampStep, std::function<void(double)>&& move) : m_clampStep(std::move(clampStep)), m_move(std::move(move)) {
    ;
}

void CSmoothScroll::setAnimation(const SAnimation& animation) {
    m_animation = animation;

    if (m_travelled && std::holds_alternative<SNoAnimation>(animation))
        m_travelled->warp();
}

void CSmoothScroll::axis(const Input::SAxisEvent& event) {
    const bool WHEEL = event.source == Input::AXIS_SOURCE_WHEEL || event.source == Input::AXIS_SOURCE_WHEEL_TILT;

    scrollBy(event.delta * (WHEEL ? WHEEL_SCROLL_MULTIPLIER : 1.F), WHEEL);
}

void CSmoothScroll::scrollBy(double distance, bool animate) {
    if (!animate || std::holds_alternative<SNoAnimation>(m_animation)) {
        stop();

        const double STEP = m_clampStep(distance);
        if (STEP != 0)
            m_move(STEP);

        return;
    }

    // clamped here already, so it eases into the end instead of running into it
    const double TARGET = m_clampStep(remaining() + distance);
    const auto   CONFIG = g_animationManager->configFor(m_animation);

    if (!m_travelled) {
        g_animationManager->createAnimation(0.F, m_travelled, CONFIG);
        m_travelled->setUpdateCallback([this](auto) { onTick(); });
    }

    if (!m_travelled->isBeingAnimated()) {
        m_applied = 0;
        m_travelled->setValueAndWarp(0.F);
    }

    m_travelled->setConfig(CONFIG);
    *m_travelled = m_applied + TARGET;
}

void CSmoothScroll::stop() {
    if (!m_travelled || !m_travelled->isBeingAnimated())
        return;

    m_applied = m_travelled->value();
    m_travelled->setValueAndWarp(m_travelled->value());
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
    const double STEP = m_clampStep(DONE ? LEFT : std::round(LEFT));
    if (STEP == 0)
        return;

    m_applied += STEP;
    m_move(STEP);
}
