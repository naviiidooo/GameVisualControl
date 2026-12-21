# GameVisualControl

A lightweight Windows control application and an independent Direct3D 12 color-pass foundation.

## Current build

The Windows CI package contains:
- \`GameVisualControl.exe\`: standalone control panel; it stores settings under the user's AppData folder and does not install or modify files in a game directory.
- \`gvc_dx12_backend.lib\`: the native D3D12 color-pass library.

The control panel sends a versioned settings message over the named pipe \`\\\\.\\pipe\\GameVisualControl.DX12\` only when **Apply** is pressed. It does not poll in the background. The named-pipe contract is defined in \`src/app/control_protocol.hpp\`.

## Important integration status

**This is not yet an in-game color filter.** The standalone UI and the D3D12 rendering component are built, but the DX12 game host that owns a game's swap chain, command queue, resource barriers and frame synchronization is not implemented yet. Until that host exists and is connected, Apply will report that no compatible host is connected. No game injection, proxy DLL, anti-cheat bypass, or ReShade dependency is included in this stage.

## Build

On Windows with Visual Studio C++ build tools and CMake:

\`\`\`powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
\`\`\`

## Image controls

- Brightness: -100 to +100
- Contrast: 0% to 200% (100% is neutral)
- Saturation: 0% to 200% (100% is neutral)
- LevelPlus: 0% to 100%

Settings are stored locally in \`%APPDATA%\\GameVisualControl\\GameVisualControl.ini\`.
