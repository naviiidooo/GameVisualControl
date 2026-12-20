# Roadmap

## Delivered in this build
- [x] Native Windows settings UI.
- [x] Brightness, contrast, saturation and LevelPlus sliders.
- [x] Local settings persistence and game executable selection.
- [x] Single-pass ReShade FX shader.
- [x] Apply workflow: install shader, create a dedicated preset, select it in ReShade.ini.
- [x] Windows CI build, core tests and package-content verification.

## Validation work
- [ ] Verify shader compilation on current ReShade releases.
- [ ] Test DX9, DX11, DX12 and Vulkan in real games.
- [ ] Measure GPU time and frame pacing at 1440p and 4K.
- [ ] Improve ReShade detection for non-default proxy layouts.
- [ ] Validate HDR and wide-gamut behavior before claiming support.

This version uses ReShade as the compatibility bridge, not an independent injector. API coverage is inherited from the installed ReShade version and must be verified per game.
