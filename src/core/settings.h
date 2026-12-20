#pragma once

namespace gvc {

struct ImageSettings {
    // Neutral defaults. UI values will be mapped to these normalized ranges.
    float brightness = 0.0F; // [-1, 1]
    float contrast = 1.0F;   // [0, 2]
    float saturation = 1.0F; // [0, 2]
    float levelPlus = 0.0F;  // [0, 1]

    void clamp() noexcept;
    [[nodiscard]] bool isNeutral() const noexcept;
};

} // namespace gvc
