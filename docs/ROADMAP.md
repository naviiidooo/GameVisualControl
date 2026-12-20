# Roadmap

## Phase 0 — Foundation
- [x] Create repository and define scope.
- [x] Define API boundaries and performance rules.
- [ ] Native settings/profile model.
- [ ] Automated build and basic tests.

## Phase 1 — Control application
- [ ] Minimal Windows UI: game list, executable picker, four controls, enable toggle.
- [ ] Per-game JSON profiles and safe defaults.
- [ ] Backend detection/status page.

## Phase 2 — First rendering backend
- [ ] Select and document a maintainable integration strategy.
- [ ] Implement a single-pass color transform.
- [ ] Verify neutral settings are visually identical to the input.
- [ ] Add frame-time and compatibility diagnostics.

## Phase 3 — DirectX coverage
- [ ] DX11 backend and test harness.
- [ ] DX9 backend.
- [ ] DX10 coverage (where independently supportable).
- [ ] DX12 backend with explicit resource-state handling.
- [ ] Compatibility matrix across real games.

## Phase 4 — Image quality and performance
- [ ] Tune LevelPlus/detail algorithm.
- [ ] Measure GPU/CPU overhead and frame pacing.
- [ ] Compare against driver filters and established post-process tools.
- [ ] Publish reproducible benchmark results.

## Phase 5 — Optional Vulkan
- [ ] Evaluate Vulkan layer support.
- [ ] Add only if stability and maintenance costs are acceptable.

Milestones are not claims of existing support. The application will advertise only backends that are implemented and tested.
