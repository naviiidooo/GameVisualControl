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
}

bool ImageSettings::isNeutral() const noexcept {
    return brightness == 0.0F && contrast == 1.0F &&
           saturation == 1.0F && levelPlus == 0.0F;
}

} // namespace gvc
