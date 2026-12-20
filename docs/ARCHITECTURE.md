# Architecture

## Design

```
GameVisualControl (Win32 control app)
  ├─ Game/profile manager
  ├─ Settings store
  └─ Backend status and diagnostics
             │
             ▼
      Shared color/detail math
             │
     API-specific integration
       ├─ D3D9
       ├─ D3D10/11
       ├─ D3D12
       └─ Vulkan (later)
```

The control app owns profiles and configuration. The render integration reads a compact immutable settings snapshot; it must not perform disk I/O, allocate memory, or log synchronously on the frame path.

## Image controls
- Brightness: offset in linear-light space where possible.
- Contrast: pivoted contrast around a defined mid-grey.
- Saturation: luminance-preserving chroma scale.
- LevelPlus: optional restrained detail enhancement. This is not assumed to be identical to ReShade's Levels or sharpening effects; its exact math and UI name will be finalized after image-quality testing.

All controls need documented ranges, neutral defaults, clamping, and deterministic behavior.

## API strategy
There is no single native interception path shared by all DirectX versions. DX9/10/11 use different device/swap-chain interfaces from DX12's explicit command queues and resource barriers. Each backend will be isolated and versioned. Vulkan is a separate loader/layer problem and is not part of the first milestone.

We will prefer a supported plugin/extension interface where it provides reliable compatibility, rather than shipping fragile proxy DLLs. Backend selection must be explicit and diagnostics must identify the active API.

## Performance rules
- One combined color pass rather than multiple independent passes.
- No full-frame CPU readback.
- No per-frame heap allocations or synchronous file logging.
- Avoid extra copies where the API permits safe in-place or direct output processing.
- Benchmark GPU time, CPU overhead, frame pacing, and latency with effects disabled and enabled.
- Never claim zero FPS impact; report measured deltas and test conditions.

## Safety and compatibility
- Do not modify game executables or anti-cheat components.
- Do not inject into protected/anti-cheat games.
- If initialization fails, leave the game's original rendering path untouched.
- Provide a global disable switch and a per-game opt-out.
