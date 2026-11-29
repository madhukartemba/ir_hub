#pragma once

#include "LedEngine.h"

#include <algorithm>
#include <cmath>

// Single pass: bright pulse travels along indices (ledCount−1) → 0, then holds black.
class ClickSweepOnceAnimation : public pixelengine::Animation {
   private:
    uint32_t color;
    float head;
    float sigma;
    float step;
    float doneHead;

   public:
    ClickSweepOnceAnimation(size_t ledCount, uint32_t packedColor)
        : color(packedColor),
          head(0.0f),
          sigma(std::max(1.2f, static_cast<float>(ledCount) * 0.12f)),
          step(0.32f),
          doneHead(0.0f) {
        led_count_ = ledCount;
        buffer_.assign(led_count_, 0);
        head = static_cast<float>(led_count_) + 4.0f + sigma;
        doneHead = -4.0f - sigma;
    }

    void update() override {
        if (led_count_ == 0 || is_static_) return;

        head -= step * speed;

        if (head <= doneHead) {
            std::fill(buffer_.begin(), buffer_.end(), pixelengine::Color::Black);
            is_static_ = true;  // settled: the engine stops redrawing
            return;
        }

        const float twoSigmaSq = 2.0f * sigma * sigma;
        for (size_t i = 0; i < led_count_; ++i) {
            const float d = fabsf(static_cast<float>(i) - head);
            const float intensity = expf(-(d * d) / twoSigmaSq);
            buffer_[i] = pixelengine::Color::scale(color, intensity);
        }
    }
};
