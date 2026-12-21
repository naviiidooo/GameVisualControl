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
    settings.exposure = 9.0F;
    settings.gamma = 0.1F;
    settings.vibrance = -9.0F;
    settings.temperature = 9.0F;
    settings.red = -4.0F;
    settings.green = std::numeric_limits<float>::quiet_NaN();
    settings.blue = 4.0F;
    settings.clamp();

    assert(settings.brightness == 1.0F);
    assert(settings.contrast == 0.0F);
    assert(settings.saturation == 1.0F);
    assert(settings.levelPlus == 1.0F);
    assert(settings.exposure == 2.0F);
    assert(settings.gamma == 0.5F);
    assert(settings.vibrance == -1.0F);
    assert(settings.temperature == 1.0F);
    assert(settings.red == 0.0F);
    assert(settings.green == 1.0F);
    assert(settings.blue == 2.0F);
    return 0;
}
