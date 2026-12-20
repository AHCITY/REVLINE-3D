# Content Manager V2 · Checkpoint 1

Resume at the High phase of [the plan](ManagerV2-Plan.md). Local branch `codex/manager-v2` starts from `backup/pre-manager-v2` at 8e11908. The local checkpoint branch is `checkpoint/manager-v2-core`. No V2 builds published.

## Decisions

- a7e2756 introduced the shared manifest and graph. Resolve a bounded active closure in stable ID order. Keep API 1 supported. API 2 adds version constraints, optional components, mutually exclusive variants, explicit overrides and typed data capabilities. See [Modding](../Modding.md).
- 171cfb9 wired the engine and both transports to the same resolved selection. Validation builds scratch state before publication. Only legacy offline preview permits partial content. Sport inherits per-car tuning for each seat. No new callbacks, code loading or downloads.
- Reuse pinned Mbed TLS for SHA-256. Hash referenced OBJ data from the parsing buffer with normalized line endings, repeated gameplay fields in order, IDs, versions and resolved values, owners and garage order. SHA-256 covers the complete shared set. Short package hints only help diagnose differences. The revised join requires matching builds. No recurring snapshot overhead. Cosmetic-only profiles retain stock identity. This is compatibility checking between cooperating clients.
- c005c3d added library staging, bounded ZIP expansion, path and media checks, journal recovery and change detection for the activation file. The read-only health check is available to code. Its UI and developer commands belong in phase 2.
- The existing renderer and fixed road envelope still limit materials and cross-road structures. No script host, custom audio decoder, GLB loader, advanced HUD widgets, elevation or banking shipped in this phase. Revisit these as engine work, with explicit schemas and resource limits.

## Evidence from Windows x64

- 13/13 CTest cases passed in 26.49 s. SnapshotTest, Refresh, PathsTest, ManifestTest, ContentTest, Rooms, LanTest, WebRTC, WebRTCMods, SDLDesktop, VerifyGame, VerifyManager and Gallery. The game smoke log reported no OpenGL errors. The audio test uses a dummy device.
- Same-machine UDP rooms accepted reordered packages and local HUD differences. Rejected missing, extra, changed, version-mismatched or differently resolved content, including the same physics fields with a reversed override graph. Tested malformed joins and 128 shared entries. SnapshotTest simulates delay and loss.
- Stock and modded WebRTC used local signaling and two peers in one process. The modded test mounted different local sets with Sprint GT and an API 2 override. Guest logged 31 Hz, 385 frames of movement and lights. This is a fixture result, not a WAN benchmark. No separate-network, Linux or cross-OS play tested in this phase.
- Manager verified ZIP, INI, folder, OBJ, gallery, activation, health, rollback, removal and interrupted installation recovery. Test-Mods.ps1 passed five examples, seven invalid packages, dependency order, rollback and seven image comparisons. The API 2 example from Modding.md also passed the game’s --validate-set with the bundled Sprint GT.
- Initial ContentTest used an earlier parser build and stopped on a malformed OBJ index. Rebuilt with strict integer parsing. ContentTest now reports failure to stderr without aborting. The first WebRTCMods fixture correctly triggered a power conflict. It now declares the required owner and override.

## Resume

Local build uses w64devkit and the complete CMake distribution in `.qa/kitware/cmake/data/bin` ahead of the incomplete system copy. Incremental build and test with `cmake --build .qa/rtc/b -j 4`, `ctest --test-dir .qa/rtc/b --output-on-failure` and `.\Test-Mods.ps1 -Executable (Resolve-Path .qa/rtc/b/Revline.exe).Path`. Logs stay out of Git under `.qa`, including `manager2-tests.log`, `manager2-legacy.log` and `rtc/b/Testing/Temporary/LastTest.log`.

Before changing presentation, capture baseline startup, idle, memory, search and browsing at small and large library sizes. Then implement browsing, command palette, themes, profiles and restore points, creator workflow and health UI. Reuse Library, the shared schema and validation, gallery cache and SDL event loop. Exercise Windows and Linux before checkpoint 2. Reserve the independent audit and release work for the later gates.

The separate [v1.8.0 notes](https://github.com/AHCITY/REVLINE-3D/releases/tag/v1.8.0) received the two supplied VirusTotal URL report links. Their IDs matched the archive download URLs. No binary safety verdict inferred. Verified the existing notes prefix, tag, release metadata and asset identities after the edit.
