# Architecture

## Native DX12 proxy
- `GameVisualControl.exe` is the control panel. It stores slider values in the user's AppData folder and publishes active settings through a small named shared-memory mapping.
- `dxgi.dll` is an x64 DXGI proxy installed beside the selected game's executable. The installer refuses to overwrite a different existing `dxgi.dll`; it only recognizes an existing copy when its bytes exactly match the packaged proxy.
- The proxy loads the operating system DXGI from the Windows System directory, intercepts DXGI factory swap-chain creation, and hooks the D3D12 swap chain's `Present` and `ResizeBuffers` methods.
- When a supported D3D12 queue and SDR swap chain are detected, it records a GPU-only color pass before Present: backbuffer copy to a private texture, Brightness/Contrast/Saturation/LevelPlus shader, then restore the backbuffer to PRESENT.
- No Windows Graphics Capture, separate overlay window, CPU frame readback, ReShade, or shader-file copying is used by this path.

## Compatibility and safety
- Initial support is limited to single-sample SDR RGBA8/BGRA8 D3D12 swap chains with a direct command queue. HDR, MSAA, unusual formats, multi-swapchain games, and alternate present paths are not yet supported.
- A local DXGI proxy only loads in games that resolve `dxgi.dll` through the normal DLL search path. Some titles use a different loading route.
- Do not install this proxy in games protected by anti-cheat or other integrity systems. No anti-cheat bypass is implemented or intended.
- The installer never overwrites an unrelated existing `dxgi.dll`. Close the game before first installation. Keep GameVisualControl open while playing so the shared settings remain available.
- If a game fails to launch or renders incorrectly, close it and remove only the GameVisualControl proxy copy from that game's folder. Never delete or replace an unrelated pre-existing DXGI file.

## Performance and validation
- The render path uses GPU copy/draw operations only; no full-frame CPU readback.
- A three-slot fence ring protects allocator and constant-buffer reuse. The proxy does not run a background polling loop.
- Build success proves compilation and the existing unit tests only. It does not prove compatibility with a specific game. Validate image changes, frame pacing, resize/minimize behavior, and clean shutdown in the target game before describing it as production-ready.
