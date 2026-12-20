# GameVisualControl

**Lightweight Universal Game Image Enhancement**

A Windows-first project for per-game image controls: contrast, brightness, saturation, and a restrained LevelPlus-style detail control.

## Project goals
- One compact control app with per-game profiles.
- Shared image-processing core and API-specific integration layers.
- Target DirectX 9, 10, 11, and 12; investigate Vulkan as a later backend.
- Keep GPU cost and added latency measurable and as low as practical.
- No permanent capture/recording pipeline and no heavy always-on overlay.

## Important engineering note
A universal, zero-cost hook does not exist. DX9/10/11 and DX12 expose different rendering models, and any in-frame shader costs some GPU time. This project will measure performance rather than promise zero FPS loss. Each API backend must be tested independently, and unsupported games must fail safely without preventing launch.

## Current status
**Foundation stage.** The repository starts with architecture and a small native C++ core. It is not yet a playable in-game filter or a finished GUI.

## Build
Requires Windows 10/11 and Visual Studio 2022 C++ tools.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

See [Architecture](docs/ARCHITECTURE.md) and [Roadmap](docs/ROADMAP.md).
