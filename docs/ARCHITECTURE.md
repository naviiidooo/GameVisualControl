# Architecture

## Current stage
- \`GameVisualControl.exe\`: independent Win32 control panel. Settings persist under AppData; no game files or ReShade configuration are touched.
- \`GameVisualControl-DX12Host.exe\`: standalone D3D12 test host with a real swap chain, frame allocators/fence synchronization, a source texture, and the independent color pass.
- The test host listens on \`\\\\.\\pipe\\GameVisualControl.DX12\`; the control app sends settings only when Apply is pressed.
- The DX12 test host renders a fixed-color test surface and applies brightness, contrast, saturation and LevelPlus through the D3D12 shader.

## What this proves — and what it does not
This stage validates the control protocol, named-pipe receiver, D3D12 device/queue/swap-chain lifecycle, resource barriers, frame synchronization and shader pass in a separate test application. It does **not** inject into, hook, or alter a commercial game's swap chain. A separate, game-specific and permitted integration path is still required before any game can be supported.

## Next integration
A production host needs an explicit supported integration point for a target process and must correctly handle that game's swap chain, queue, frame pacing, resize, HDR/format changes, device removal and shutdown. Do not bypass anti-cheat or modify protected game components. If host initialization fails, the original game rendering path must remain untouched.

## Performance
- No full-frame CPU readback.
- No per-frame heap allocations or synchronous file logging in the render path.
- No periodic polling in the control UI.
- Benchmark GPU time, CPU overhead, frame pacing and latency before making performance claims.
