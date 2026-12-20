# Manager V2 checkpoint 2

Local branch codex/manager-v2, checkpoint/manager-v2-main. Base checkpoint/manager-v2-core. See ManagerV2-Plan.md and ../Modding.md. Preview at .qa/ManagerV2-Preview. No publication.

d658b55 adds four bundled mods, named game save slots and durable garage selection. The exact original disappearance did not reproduce. GarageReturn runs through all three solo modes, checks rotation through all models and restores a deliberately stale binding. Pillar changes postponed per user, saved locally in .qa/cockpit-later.diff and excluded from the build.

702aa21 adds the SDL/ImGui shell, clipped grid/list, cached search, favorites, Ctrl+K, themes, version-locked profiles, restore points, background validation and staging, project templates, CLI and exports. Profiles reference installed versions. Restore points restore package selections, not save files. Project changes checked on focus. External editor used for source files. Fonts restricted to trusted OS families and Barlow.

Windows Release 14/14 CTest in 33.72 s, including UDP, WebRTC loopback, game smoke, garage, Manager and hidden gallery. Checked Ctrl+K and Escape, 832x540, 1180x810 and 1420x900, theme parsing, malformed inputs, dependencies, export round trips and rollback. No Linux runtime installed here. No WAN claim.

Synthetic --bench, four and 1000 manifests, 100 hidden UI frames alternating search every ten, mean CPU-side UI construction excluding presentation. Baseline to final small 2.636 to 2.658 ms, large 7.701 to 6.026 ms. Index times 15.1 to 13.6 ms and 590 to 595 ms. Working sets 69.7 to 72.2 and 78.2 to 75.1 MiB. Final two-second idle samples recorded zero process CPU ms at OS resolution. Baseline used forced idle so CPU delta unavailable. Single runs with concurrent tests, not controlled FPS or GPU measurements.

Next gate requires independent audit agent, Windows and Linux CI coverage, review cross-platform paths, UI, performance and transaction boundaries. Defer advanced engine extensions listed in Checkpoint1. No publishing until final gate.
