# Manager V2 milestones

Start at backup/pre-manager-v2 (8e11908). Branch codex/manager-v2. This checkout builds both platforms from the same C++17 sources. No changes to the RC or 1.8 binaries.

## 1 · Contract, safety and deterministic multiplayer

Source review of v1.8.0 and 8e11908 found the same API 1 constraints. One flat manifest of 64 KiB, OBJ files of 2 MiB, 16,000 triangles per mesh, 40,000 per package, 2,500 per traffic car. Fixed road geometry and width, 128 roadside prop instances / 50,000 triangles, 24 text widgets. The old loader ignores OBJ UV and normal records. The graphics path uses display lists, per-face lighting and immediate mode. Simulation uses one global Sport tune. The Manager separately parses manifests, caps activation at 32 and treats many unrelated effects as scalar collisions. Preview rendering starts an isolated game. Active games receive a path to enabled.txt. Stock launches must remain isolated.

- Share the API 1 / 2 grammar, capability policy, version rules and dependency graph between Manager and engine. Disallow ambiguous conflicts, type-check actual game content and allow explicit scoped replacements. Use per-car Sport overrides with the same model in local and network play. Keep all mod work outside the audio callback.
- Separate validation from mounted state. Bound expansion, geometry, active assets and graph traversal. Stage updates, journal the affected paths and recover interrupted changes before indexing. Test unsafe paths, malformed packages, rollback and old installs.
- Replace the order-sensitive FNV join check with versioned, bounded SHA-256 comparison. Derive sync policy from the engine keys. Compare stable IDs, versions, assets and resolved gameplay state. Exclude local HUD and performance differences. Keep deterministic vehicle indices. Explain failures before joining. Test actual UDP rooms, WebRTC loopback and malformed inputs.
- Run native tests with legacy and new packages. Record test evidence, decisions and deferred work before pausing. Handle the 1.8 URL report notes independently.

## 2 · High

Measure the current library before layout work. Retain SDL3/ImGui and reuse virtual lists, async gallery, event waits and the renderer for previews. Use the supplied references for hierarchy, not artwork. Build browsing, command palette, profiles, restore points, safe declarative appearance settings and creator tooling above the shared loader. Benchmark cold/warm, small and large catalogs, CPU, memory, idle, resolution and DPI behavior. Exercise Windows and Linux, modded crossplay and package portability. Classify every extension as implemented, engine-backed, prepared or deferred.

## 3 · Extra High

Independent audit of security, API and legacy behavior, profiles, performance, networking, failure recovery and cross-platform regression evidence. Fix defects and replay tests. Save checkpoint.

## 4 · Medium

Polish, finish creator and player documentation, package both builds, verify the extracted contents and prepare release notes. No unsupported capabilities in the UI.

## Decisions from research

- [Modrinth](https://docs.modrinth.com/api/operations/versionfromhash/) distinguishes dependency kinds and runtime sides. Use separate required, optional and incompatible edges. A local-only claim cannot hide a physics change.
- [Nexus load orders](https://github.com/Nexus-Mods/NexusMods.App/blob/main/docs/developers/concepts/0003-load-order-management.md) and [Godot pack replacement](https://docs.godotengine.org/en/stable/classes/class_projectsettings.html#class-projectsettings-method-load-resource-pack) show why winners must be explicit and unrelated order should be immaterial.
- [OpenIV](https://openiv.com/?p=1132) supports keeping original files separate. Reuse isolated roots and non-destructive staging. [SDL3 filesystem](https://wiki.libsdl.org/SDL3/CategoryFilesystem) and existing XDG logic keep user data apart from executables.
- [Content Manager](https://acstuff.club/app/) links presets, validation and quick launch. [Openplanet's manager](https://github.com/openplanet-nl/plugin-manager) distinguishes catalog management from running code. Expose declarative components first. No silent installs or plugin execution.
- [glTF](https://github.com/KhronosGroup/glTF) is a useful future interchange for materials, animation and texture coordinates. Current display lists lack those semantics. Budget decoded assets now and keep OBJ compatibility. [Luau sandboxing](https://luau.org/sandbox/) requires resource, memory and host-binding isolation, plus replay/network determinism here. No script permissions in the current API.
