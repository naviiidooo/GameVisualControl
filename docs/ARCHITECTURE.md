# Architecture

## Current stage

- \`GameVisualControl.exe\`: independent Win32 control panel.
- Settings persist under the current user's AppData directory; no game files or ReShade configuration are touched.
- The UI sends a fixed-size, versioned \`ControlMessage\` over \`\\\\.\\pipe\\GameVisualControl.DX12\` only on explicit Apply. There is no periodic polling.
- \`gvc_dx12_backend\`: native D3D12 color pass for brightness, contrast, saturation and LevelPlus.

## Required next integration

A DX12 host must own a supported integration point for the target process and provide the swap chain, device, command queue, frame index/fence, source and destination resources. It must validate the pipe message, maintain a thread-safe settings snapshot, insert the color pass with correct barriers, and restore the game's expected resource states. It must handle resize, device removal, HDR/format changes and shutdown. This host is not part of the current build.

## Performance and safety

- No full-frame CPU readback.
- No per-frame heap allocations or synchronous file logging in the render path.
- No background status polling in the UI.
- No modification of game executables or anti-cheat components; no anti-cheat bypass.
- If host initialization fails, the original game rendering path must remain untouched.
- Benchmark GPU time, CPU overhead, frame pacing and latency before claiming performance characteristics.