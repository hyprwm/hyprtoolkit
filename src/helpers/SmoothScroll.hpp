#pragma once

#include <functional>

#include <hyprtoolkit/core/Animation.hpp>
#include <hyprtoolkit/core/Input.hpp>

#include "../core/AnimatedVariable.hpp"
#include "Memory.hpp"

namespace Hyprtoolkit {

    /*
        Scrolls something along one axis, smoothly when it's by the wheel.

        It only knows how far there's left to go, not where the owner is, and moves it in steps. So the
        owner can keep its position however it likes, and change it on the way, e.g. as its content does.
    */
    class CSmoothScroll {
      public:
        // clampStep returns how much of a step there's room for from where the owner is now, move moves it by that
        CSmoothScroll(std::function<double(double)>&& clampStep, std::function<void(double)>&& move);

        CSmoothScroll(const CSmoothScroll&) = delete;
        CSmoothScroll(CSmoothScroll&)       = delete;
        CSmoothScroll(CSmoothScroll&&)      = delete;

        void setAnimation(const SAnimation& animation);

        // the owner has to schedule a frame after these two, so that the animation gets to tick
        void axis(const Input::SAxisEvent& event);
        void scrollBy(double distance, bool animate);

        // stays where it is now
        void stop();

        // how far it's still going to move
        double remaining() const;

      private:
        void                          onTick();

        std::function<double(double)> m_clampStep;
        std::function<void(double)>   m_move;

        SAnimation                    m_animation = AnimationPresets::Fast;

        // since the animation started, and how much of it the owner was moved by
        PHLANIMVAR<float> m_travelled;
        double            m_applied = 0;
    };
}
