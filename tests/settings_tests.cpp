#include "core/settings.h"

#include <cassert>
#include <limits>

int main() {
    gvc::ImageSettings settings{};
    assert(settings.isNeutral());

    settings.brightness = 5.0F;
    settings.contrast = -2.0F;
    settings.saturation = std::numeric_limits<float>::quiet_NaN();
    settings.levelPlus = 4.0F;
    settings.clamp();

    assert(settings.brightness == 1.0F);
    assert(settings.contrast == 0.0F);
    assert(settings.saturation == 1.0F);
    assert(settings.levelPlus == 1.0F);
    return 0;
}
