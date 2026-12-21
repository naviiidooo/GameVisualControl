# GameVisualControl

A lightweight Windows control panel and experimental native Direct3D 12 image-adjustment proxy.

## Current Windows package

The CI artifact contains only:
- `GameVisualControl.exe`: the control panel and settings publisher.
- `dxgi.dll`: the x64 local DXGI proxy for supported D3D12 games.

## How to use

1. Close the game.
2. Run `GameVisualControl.exe` and select the game's actual executable.
3. Adjust Brightness, Contrast, Saturation and LevelPlus; enable the profile.
4. Press **Apply**. The app copies its `dxgi.dll` beside the selected game executable. It refuses to overwrite a different existing `dxgi.dll`.
5. Keep GameVisualControl open and launch/restart the game. Changes are applied in the game's D3D12 Present path.
6. To remove the proxy, close the game, select the same executable and press **Remove DLL**. Removal is allowed only when the installed DLL exactly matches the current packaged proxy.

**Safety:** Do not use the proxy with games protected by anti-cheat or integrity checks. It does not bypass anti-cheat. If a game fails to launch or renders incorrectly, close it and remove only the matching GameVisualControl proxy.

## Current compatibility limits

This is an experimental integration, not a universal injector. Initial support is limited to D3D12 swap chains created through the intercepted DXGI factory methods, single-sample SDR RGBA8/BGRA8 formats, and a direct command queue. HDR, MSAA, alternate present paths, multi-swapchain titles and games that load DXGI by an alternate route are not yet supported. Build success and unit tests do not establish compatibility with a particular game.

The render pass uses GPU copy and shader work; it does not read frames back to the CPU, create an overlay window, use Windows Graphics Capture, or depend on ReShade. Keep the control app open while playing so the shared settings channel remains available.

## Build

On Windows with Visual Studio C++ build tools and CMake:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Image controls

- Brightness: -100 to +100
- Contrast: 0% to 200% (100% is neutral)
- Saturation: 0% to 200% (100% is neutral)
- LevelPlus: 0% to 100%

Settings are stored locally in `%APPDATA%\GameVisualControl\GameVisualControl.ini`.
