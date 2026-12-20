# GameVisualControl

A compact Windows control app for a single-pass game color adjustment effect.

## Features
- Brightness, contrast, saturation and LevelPlus controls.
- Select a game's executable.
- Installs \`GameVisualControl.fx\` into that game's ReShade shader directory.
- Creates a dedicated \`GameVisualControl.ini\` preset and points ReShade to it.
- Saves app settings locally between launches.

## Graphics integration
This build uses **ReShade as the graphics API bridge**. ReShade supports Direct3D 9/10/11/12, OpenGL and Vulkan through its effect runtime. GameVisualControl supplies one combined pixel-shader pass; it does not install or replace ReShade itself.

ReShade must already be installed for the selected game. The app checks for \`ReShade.ini\` beside the game executable. Existing preset files are not overwritten; the app creates \`GameVisualControl.ini\` and selects it in \`ReShade.ini\`.

## Performance
The effect samples the back buffer once and performs brightness, contrast, saturation and level-range expansion in one pass. There is no CPU readback, capture window, per-frame file I/O, or multi-pass blur. GPU cost is not zero and depends on resolution, format, GPU and driver.

## LevelPlus
LevelPlus is an original, restrained black/white input-level expansion. It is not a binary copy of a third-party shader.

## Build
Requires Windows 10/11 and Visual Studio C++ build tools.

\`\`\`powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
\`\`\`

The Windows artifact contains the EXE and required \`effects/GameVisualControl.fx\` file. Keep the effects folder beside the EXE.
