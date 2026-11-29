#pragma once

#include "LedEngine.h"

#include <algorithm>

// Lights LEDs in proportion to a progress value. The frame only changes when
// one more LED fills, so during a download the ring costs almost nothing.
class ProgressRingAnimation : public pixelengine::Animation {
   public:
    ProgressRingAnimation(size_t ledCount, uint32_t color) : color_(color) {
        led_count_ = ledCount;
        buffer_.assign(led_count_, 0);
    }

    /// 0.0 – 1.0. Call ledRing.update() afterwards to show it.
    void setProgress(float progress) {
        progress = std::min(1.0f, std::max(0.0f, progress));
        lit_ = static_cast<size_t>(progress * static_cast<float>(led_count_) + 0.5f);
    }

    void update() override {
        for (size_t i = 0; i < led_count_; ++i) {
            buffer_[i] = i < lit_ ? color_ : dim(color_);
        }
    }

    bool settled() const override { return true; }  // changes only via setProgress()

   private:
    static uint32_t dim(uint32_t c) { return pixelengine::Color::scale(c, 0.06f); }

    uint32_t color_;
    size_t lit_ = 0;
};
