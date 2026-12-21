#include "core/settings.h"

#include <algorithm>
#include <cmath>

namespace gvc {

void ImageSettings::clamp() noexcept {
    const auto finiteOr = [](float value, float fallback) {
        return std::isfinite(value) ? value : fallback;
    };

    brightness = std::clamp(finiteOr(brightness, 0.0F), -1.0F, 1.0F);
    contrast = std::clamp(finiteOr(contrast, 1.0F), 0.0F, 2.0F);
    saturation = std::clamp(finiteOr(saturation, 1.0F), 0.0F, 2.0F);
    levelPlus = std::clamp(finiteOr(levelPlus, 0.0F), 0.0F, 1.0F);
    exposure = std::clamp(finiteOr(exposure, 0.0F), -2.0F, 2.0F);
    gamma = std::clamp(finiteOr(gamma, 1.0F), 0.5F, 2.0F);
    vibrance = std::clamp(finiteOr(vibrance, 0.0F), -1.0F, 1.0F);
    temperature = std::clamp(finiteOr(temperature, 0.0F), -1.0F, 1.0F);
    red = std::clamp(finiteOr(red, 1.0F), 0.0F, 2.0F);
    green = std::clamp(finiteOr(green, 1.0F), 0.0F, 2.0F);
    blue = std::clamp(finiteOr(blue, 1.0F), 0.0F, 2.0F);
}

bool ImageSettings::isNeutral() const noexcept {
    return brightness == 0.0F && contrast == 1.0F && saturation == 1.0F && levelPlus == 0.0F &&
           exposure == 0.0F && gamma == 1.0F && vibrance == 0.0F && temperature == 0.0F &&
           red == 1.0F && green == 1.0F && blue == 1.0F;
}

} // namespace gvc
