# Revline quality upgrade

Rollback starts at `checkpoint/before-quality-2.0`. Each phase uses a separate branch tip after its checks.

1. Reproduce missing garage selections, unify the active vehicle list, protect saved data and record failures.
2. Improve traffic, host settings and vehicle configuration. Keep physics and collision dimensions shared across simulation, snapshots and rendering.
3. Fill custom city districts, change the rain pass and rebuild cabin framing. Inspect real captures at supported FOV extremes.
4. Add a capability-gated Ultra tier. Compare the same wet night run with the previous presets.
5. Verify integration and document coverage. Keep the public gallery separate from in-game resources.

## Garage and recovery

The enabled package selection and the installed library are different sets. The Manager checks the active selection and writes a content-addressed list at launch. This freezes the IDs while the game starts, without copying model files or quietly enabling disabled mods. A removed or broken asset can still fail validation. See `mods.log` and Health. The runtime uses one ordered Crew roster for solo, local and online selection. A replacement (`player=`) occupies the base slot. An addition (`car=`) has its own slot. The Garage shows the position and add-on ID. The renderer verifies the actual mesh binding.

The original fixed-cursor regression failed at x=327 through other positions in the five-car set. A label-dependent click midpoint could reverse navigation on the next car. The regression sweeps the selector across different labels, drives clicks in both directions and exercises three modes plus network round setup and teardown. These transitions are separate from transport tests.

Player data includes a last valid profile copy (`.bak`). A damaged primary is preserved as `.damaged` before restoring a backup or defaults. If preserving the file fails, saving is disabled for the session. The main thread records timestamp, event and detail in a bounded `events.log`. Unhandled C++ exceptions can be reported. This is not a native crash dump.

## Design references

- [No Hesi traffic update](https://nohesi.gg/garage/huge-traffic-2-0-update-1-v3vx3gh) informed approach-speed checks and varied gaps.
- [CSP Rain FX configuration](https://github.com/ac-custom-shaders-patch/acc-extension-config/blob/master/config/rain_fx.ini) separates airborne water, glass and road response.
- [Toyota GR86 photos](https://media.toyota.co.uk/images/model/gr86-archive-2021/) provide references for the cowl, pillars and header.
- [GTA V map LOD workflow](https://docs.fivem.net/docs/assets-manual/beginner-series/part-6/) and [add-on vehicle packaging](https://www.gta5-mods.com/misc/modding-dlc-pack-v) informed geometry reuse and separation between replacements and additions.

## Traffic and vehicle configuration

Host rule bits 4 and 5 carry Light, Medium or Dense. Revision 3 rejects mixed builds before play. Guests receive the selected rule and reset readiness on changes. Traffic stays within the existing 44-car per-seat budget. Cosmetic variants derive from the replicated vehicle ID, leaving snapshot size unchanged. See [vehicle finishes](../Modding.md#vehicle-finishes-and-contact-margins).

Windows passed 14/14 CTest cases including LAN, WebRTC loopback, Manager vehicle project creation, profile compatibility, density changes and four-player split screen. The previous LAN test truncated the current profile to emulate legacy options. Its replacement uses literal old-format data. The three generated traffic captures and four-driver lobby were inspected.

## 2.1 rendering and verification

Night Wharf lost its ground-level buildings and second skyline because the sector compiler limited them to the stock map. Harbor city sectors now reuse frontage with clearance for custom landmarks. Rain uses a depth-tested volume, road light streaks and tire spray. The solid cabin draws after the windshield and rain. Wipers are automatic. Roof masks cover the procedural gallery and bridges, not arbitrary OBJ scenery.

Windows hidden-window render times in milliseconds, 960 frames per 43-car wet night preset, with GPU completion and without presentation. Earlier runs included the full game checks before profiling. Background load varied. These are comparisons of render cost, not player FPS.

| Resolution | Preset | Previous mean | New mean | New p99 | CPU submission | Working set MiB |
|---|---|---:|---:|---:|---:|---:|
|720p|Low|0.84|0.87|1.44|0.26|98|
|720p|Standard|1.12|1.02|1.64|0.30|102|
|720p|High|1.17|1.18|2.03|0.34|105|
|1080p|Standard|1.57|1.40|1.99|0.30|109|
|1080p|High|1.65|1.46|2.09|0.33|109|
|1080p|Ultra|—|1.58|2.37|0.36|110|

Ultra uses legacy OpenGL, extended detail, anisotropy where supported, layered contact shading and reflected light approximations. Hardware MSAA is requested at startup only with Ultra selected. It was excluded from these measurements. GPU utilization and VRAM were not isolated. No ray tracing, global illumination engine, arbitrary executable plugins or new texture-file pipeline was added.
