#pragma once

namespace gvc {

struct ImageSettings {
    // Neutral defaults. UI values will be mapped to these normalized ranges.
    float brightness = 0.0F; // [-1, 1]
    float contrast = 1.0F;   // [0, 2]
    float saturation = 1.0F; // [0, 2]
    float sharpness = 0.0F;  // [0, 2]
    float exposure = 0.0F;   // [-2, 2] EV
    float gamma = 1.0F;      // [0.5, 2]
    float vibrance = 0.0F;   // [-1, 1]
    float temperature = 0.0F;// [-1, 1]
    float red = 1.0F, green = 1.0F, blue = 1.0F; // per-channel gain [0, 2]

    void clamp() noexcept;
    [[nodiscard]] bool isNeutral() const noexcept;
};

} // namespace gvc
